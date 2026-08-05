"""Pipeline pesado: whisperX (ASR + align) + pyannote community-1 (diarizacao).

ATENCAO: este modulo importa torch/whisperx/pyannote.audio no TOPO. Isso e
proposital -- o boundary "lazy" do contrato (docs/superpowers/plans/
2026-07-16-migracao-hibrida.md secao 3, passo 7) e imposto por __main__.py,
que so faz ``from .pipeline import executar`` DEPOIS de todas as checagens
baratas passarem. Uma vez que este modulo e importado, ele PRECISA do stack
completo -- por isso nunca e importado pelos testes rapidos
(test_contrato.py/test_normalizacao.py/test_main_erros.py), so por
test_pipeline_pesado.py (marcado ``@pytest.mark.pesado``, container/CI).

Porte de /var/tmp/transcritor-spike/spike.py (whisperX) e diar_only.py
(diarizacao pyannote), adaptado ao contrato v1 (paths de modelo LOCAIS,
saida normalizada via normalizacao.py, erros tipados via ErroContrato).
"""

from __future__ import annotations

import gc
import logging
import sys
from importlib.metadata import PackageNotFoundError, version as versao_pacote

import numpy as np
import pandas as pd
import torch
import whisperx
from pyannote.audio import Pipeline

from . import __version__, contrato, normalizacao
from .contrato import ErroContrato, Params

# Cada linha de progresso vai pro stderr (nunca stdout -- stdout e so o JSON
# final). Formato fixo "PROGRESSO <fase> <pct>", parseavel pelo lado C++.
_FASES = {
    "carga_asr": 0,
    "transcricao": 20,
    "alinhamento": 40,
    "diarizacao": 60,
    "atribuicao_falantes": 80,
    "concluido": 100,
}


def _progresso(fase: str) -> None:
    pct = _FASES.get(fase, 0)
    print(f"PROGRESSO {fase} {pct}", file=sys.stderr, flush=True)


# Loggers que as libs de ML usam para despejar mensagem/warning. Se qualquer
# um deles tiver handler apontando pro STDOUT, o log vaza no mesmo stdout do
# JSON do contrato e quebra o ``json.loads`` do lado C++.
_LOGGERS_DE_LIBS = (
    "",  # root
    "whisperx",
    "pyannote",
    "pyannote.audio",
    "pytorch_lightning",
    "lightning",
    "lightning.pytorch",
    "lightning_fabric",
    "transformers",
    "torch",
    "speechbrain",
    "faster_whisper",
    "ctranslate2",
    "torchaudio",
)


def _rotear_logs_para_stderr() -> None:
    """Garante que TODO log das libs de ML saia no stderr, nunca no stdout.

    ``StreamHandler`` captura o objeto de stream na CRIACAO -- um handler
    criado com ``sys.stdout`` no import da lib continua escrevendo no stdout
    real mesmo sob ``redirect_stdout`` (que so reata o nome ``sys.stdout``).
    Por isso o redirect de ``__main__`` (que pega os ``print()`` diretos) NAO
    basta: aqui removemos os handlers proprios desses loggers e forcamos a
    propagacao pro root, cujo unico handler escreve no stderr.
    """
    logging.basicConfig(stream=sys.stderr, force=True)
    for nome in _LOGGERS_DE_LIBS:
        logger = logging.getLogger(nome)
        for handler in list(logger.handlers):
            logger.removeHandler(handler)
        if nome:  # root ja recebeu o handler-de-stderr via basicConfig
            logger.propagate = True


def _liberar_memoria() -> None:
    gc.collect()
    if torch.cuda.is_available():
        torch.cuda.empty_cache()


def _versao_ou_desconhecida(nome_pacote: str) -> str:
    try:
        return versao_pacote(nome_pacote)
    except PackageNotFoundError:
        return "desconhecida"


def _resolver_device(device: str) -> str:
    """``auto`` -> cuda se disponivel, senao cpu. ``cuda`` explicito sem
    CUDA disponivel -> SEM_GPU (nunca degrada silenciosamente pra CPU
    quando o chamador pediu GPU explicitamente -- ele decidiu por causa do
    RTF; degradar sem avisar produziria um timeout inexplicavel la no C++).
    """
    if device == "auto":
        return "cuda" if torch.cuda.is_available() else "cpu"
    if device == "cuda" and not torch.cuda.is_available():
        raise ErroContrato("SEM_GPU", "device=cuda pedido mas CUDA indisponivel", "carga")
    return device


def _turnos_de(anotacao) -> list[tuple[float, float, str]]:
    """Extrai ``(inicio, fim, rotulo_cru)`` de uma ``pyannote.core.Annotation``.

    Usa ``itertracks(yield_label=True)`` -- API publica e estavel do
    pyannote.core, confirmada no pipeline ``SpeakerDiarization`` vendorizado
    em ``exemplo/pyannote-audio-main/.../pipelines/speaker_diarization.py``
    (metodo ``serialize()``). Preferida ao atalho ``for turno, rotulo in
    anotacao`` usado no spike descartavel (que pode depender de um
    ``__iter__`` de conveniencia nem sempre presente entre versoes do
    pyannote.core) -- aqui a robustez entre versoes importa mais que o
    atalho de 3 caracteres.
    """
    return [
        (turno.start, turno.end, rotulo)
        for turno, _trilha, rotulo in anotacao.itertracks(yield_label=True)
    ]


def _turnos_overlap(
    turnos_com_overlap: list[tuple[float, float, str]], mapa_rotulos: dict[str, str]
) -> list[dict[str, object]]:
    """Turnos de sobreposicao: pares de turnos de FALANTES DIFERENTES cuja
    janela de tempo se cruza. Mesma logica de deteccao usada no spike
    ``diar_only.py`` (soma de duracao de overlap), aqui materializada como
    lista de eventos ``{inicio_ms, fim_ms, falantes}`` com rotulos ja
    normalizados (``pessoa_N``).
    """
    eventos: list[dict[str, object]] = []
    for i in range(len(turnos_com_overlap)):
        ini_a, fim_a, rotulo_a = turnos_com_overlap[i]
        for j in range(i + 1, len(turnos_com_overlap)):
            ini_b, fim_b, rotulo_b = turnos_com_overlap[j]
            if rotulo_a == rotulo_b:
                continue
            lo, hi = max(ini_a, ini_b), min(fim_a, fim_b)
            if hi > lo:
                eventos.append(
                    {
                        "inicio_ms": round(lo * 1000),
                        "fim_ms": round(hi * 1000),
                        "falantes": sorted(
                            {mapa_rotulos.get(rotulo_a, rotulo_a), mapa_rotulos.get(rotulo_b, rotulo_b)}
                        ),
                    }
                )
    return eventos


def _extrair_palavras_e_segmentos(
    resultado: dict, mapa_rotulos: dict[str, str]
) -> tuple[list[dict[str, object]], list[dict[str, object]]]:
    """Converte o ``result`` do whisperX (pos ``assign_word_speakers``) nas
    listas ``palavras``/``segmentos`` do contrato. O campo ``overlap`` sai
    ``False`` aqui (placeholder) -- e preenchido de verdade por
    ``normalizacao.marcar_overlap`` depois que os turnos de overlap
    normalizados existem.
    """
    palavras: list[dict[str, object]] = []
    segmentos: list[dict[str, object]] = []

    for seg in resultado["segments"]:
        rotulo_seg_cru = seg.get("speaker")
        falante_seg = mapa_rotulos.get(rotulo_seg_cru, "pessoa_0")
        segmentos.append(
            {
                "inicio_ms": round(seg["start"] * 1000),
                "fim_ms": round(seg["end"] * 1000),
                "texto": (seg.get("text") or "").strip(),
                "falante": falante_seg,
                "overlap": False,
            }
        )
        for palavra in seg.get("words", []):
            inicio = palavra.get("start")
            fim = palavra.get("end")
            if inicio is None or fim is None:
                # Palavra sem timestamp propria (comum em pontuacao solta no
                # whisperX) -- cai na janela do segmento inteiro; melhor um
                # timing aproximado que descartar a palavra.
                inicio, fim = seg["start"], seg["end"]
            rotulo_palavra_cru = palavra.get("speaker", rotulo_seg_cru)
            palavras.append(
                {
                    "inicio_ms": round(inicio * 1000),
                    "fim_ms": round(fim * 1000),
                    "texto": (palavra.get("word") or "").strip(),
                    "falante": mapa_rotulos.get(rotulo_palavra_cru, falante_seg),
                    "score": palavra.get("score", 0.0),
                    "overlap": False,
                }
            )

    return palavras, segmentos


def _similaridade_cosseno(a, b) -> float:
    vetor_a = np.asarray(a, dtype=np.float32)
    vetor_b = np.asarray(b, dtype=np.float32)
    denominador = float(np.linalg.norm(vetor_a) * np.linalg.norm(vetor_b))
    if denominador == 0.0:
        return 0.0
    return float(np.dot(vetor_a, vetor_b) / denominador)


def _montar_mapa_falantes(
    mapa_rotulos: dict[str, str], saida_diarizacao, embedding_medico: list[float] | None
) -> dict[str, dict[str, object]]:
    pessoas = sorted(set(mapa_rotulos.values()))

    if not embedding_medico:
        # Invariante clinica (contrato secao 0.3): sem embedding_medico nos
        # params, NENHUM cluster pode virar MEDICO -- so pessoa_N.
        return {pessoa: {"rotulo_sugerido": pessoa} for pessoa in pessoas}

    # output.speaker_embeddings esta alinhado, na mesma ordem, com
    # output.speaker_diarization.labels() (contrato do proprio pyannote --
    # ver DiarizeOutput em exemplo/pyannote-audio-main/.../
    # speaker_diarization.py:63-75: "sorted in speaker_diarization.labels()
    # order").
    rotulos_crus_em_ordem = saida_diarizacao.speaker_diarization.labels()
    embeddings_por_rotulo_cru = dict(
        zip(rotulos_crus_em_ordem, saida_diarizacao.speaker_embeddings)
    )

    similaridades_por_pessoa: dict[str, float] = {}
    for rotulo_cru, pessoa in mapa_rotulos.items():
        embedding_cluster = embeddings_por_rotulo_cru.get(rotulo_cru)
        if embedding_cluster is None:
            continue
        similaridades_por_pessoa[pessoa] = _similaridade_cosseno(
            embedding_cluster, embedding_medico
        )

    mapa = normalizacao.sugerir_medico(similaridades_por_pessoa, normalizacao.LIMIAR_MEDICO_PADRAO)
    # Garante que TODA pessoa aparece no mapa mesmo se o cluster dela nao
    # tinha embedding calculavel (ex.: turno curto demais para o modelo).
    for pessoa in pessoas:
        mapa.setdefault(pessoa, {"rotulo_sugerido": pessoa})
    return mapa


def _extrair_embedding_wespeaker(pipe: Pipeline, wav_path: str, device: str) -> tuple[list[float], int]:
    """Embedding WeSpeaker do WAV inteiro, pelo MESMO sub-modelo usado
    internamente pela diarizacao (contrato secao 0.4: "modo enroll: embedding
    WeSpeaker do WAV pelo mesmo modelo do pipeline").

    ATENCAO -- ponto mais incerto deste porte: ``pipe._embedding`` e um
    atributo PRIVADO (underscore) do pyannote.audio.pipelines.
    speaker_diarization.SpeakerDiarization (confirmado em
    exemplo/pyannote-audio-main/.../speaker_diarization.py:261-264: e uma
    instancia de ``PretrainedSpeakerEmbedding``, callable com um tensor
    ``(lote, canais, amostras)`` -> ``np.ndarray (lote, dimensao)``). O
    community-1 usa os mesmos nomes de campo de saida
    (speaker_diarization/exclusive_speaker_diarization) desse pipeline, o
    que sugere fortemente que herda ou reimplementa a mesma estrutura --
    mas isso so fica PROVADO pelo teste pesado (passo 9) rodando contra o
    modelo real. Falha aqui e MODELO_AUSENTE tipado, nunca AttributeError cru.
    """
    if not hasattr(pipe, "_embedding"):
        raise ErroContrato(
            "MODELO_AUSENTE",
            "pipeline nao expoe o sub-modelo de embedding (_embedding); "
            "API interna do pyannote pode ter mudado -- confirmar no teste pesado",
            "carga",
        )

    # Carrega pelo MESMO mecanismo do diarize (whisperx.load_audio -> ffmpeg
    # -> np.float32 mono 16000 Hz). NAO usar torchaudio.load: no app
    # distribuivel offline o torchaudio (torch 2.9) pode nao ter backend de
    # decode (soundfile/sox) instalado e falha com "Couldn't find appropriate
    # backend to handle uri ...". O ffmpeg do whisperx e o loader robusto ja
    # provado no caminho de diarizacao; a taxa ja sai 16000 Hz mono.
    audio = whisperx.load_audio(wav_path)
    taxa_amostragem = 16000
    forma_onda = torch.from_numpy(audio).unsqueeze(0)  # (1, amostras)

    taxa_alvo = pipe._embedding.sample_rate
    if taxa_amostragem != taxa_alvo:
        # resample e matematica pura de tensor -- NAO precisa de backend de
        # arquivo, entao o import aqui e seguro mesmo sem soundfile/sox.
        import torchaudio.functional as F_audio

        forma_onda = F_audio.resample(forma_onda, taxa_amostragem, taxa_alvo)

    lote = forma_onda.unsqueeze(0)  # (1, 1, amostras)
    embedding = pipe._embedding(lote)[0]
    return embedding.tolist(), int(embedding.shape[0])


def _compute_type_efetivo(params: Params, device: str) -> str:
    """compute_type a passar pro CTranslate2. O lado C++ (DetectorGPU) decide
    por VRAM e manda em ``params.compute_type`` -- quando presente, OBEDECE.

    Ausente (chamada legada / sem detector) -> fallback SEGURO pro alvo 4GB
    (RTX 3050): ``int8`` mesmo em cuda. NUNCA ``float16`` por default -- o
    large-v3 em float16 (~3GB) estoura os 4GB. Quem quer float16 pede
    explicitamente (GPU maior), o default nunca arrisca OOM.
    """
    if params.compute_type is not None:
        return params.compute_type
    return "int8"


def _executar_diarize(params: Params) -> dict[str, object]:
    device = _resolver_device(params.device)
    compute_type = _compute_type_efetivo(params, device)

    _progresso("carga_asr")
    modelo_asr = whisperx.load_model(
        params.modelos.whisper_dir, device, compute_type=compute_type, language=params.idioma
    )
    audio = whisperx.load_audio(params.wav)
    duracao_audio_ms = round(len(audio) / 16000 * 1000)

    _progresso("transcricao")
    resultado = modelo_asr.transcribe(audio, batch_size=params.batch_size, language=params.idioma)
    del modelo_asr
    _liberar_memoria()

    _progresso("alinhamento")
    # O app e distribuivel com modelos como dirs PLANOS (config.json +
    # pytorch_model.bin + vocab.json + preprocessor_config.json lado a lado),
    # NAO como cache HF (layout ``models--org--nome/snapshots/...``). O
    # parametro ``model_dir`` do whisperX e cache_dir do HF -- passar o dir
    # plano ali faz ``from_pretrained`` procurar o layout de cache e falhar
    # offline ("could not be found in huggingface"). A via correta e passar o
    # path local como ``model_name``: ``from_pretrained(<path>)`` do
    # transformers carrega direto do dir plano. ``model_cache_only=True``
    # (=local_files_only) reforca o offline puro alem do HF_HUB_OFFLINE global.
    modelo_align, meta_align = whisperx.load_align_model(
        language_code=params.idioma,
        device=device,
        model_name=params.modelos.align_dir,
        model_cache_only=True,
    )
    resultado = whisperx.align(
        resultado["segments"], modelo_align, meta_align, audio, device, return_char_alignments=False
    )
    del modelo_align
    _liberar_memoria()

    _progresso("diarizacao")
    pipe = Pipeline.from_pretrained(params.modelos.pyannote_dir)
    pipe.to(torch.device(device))

    kwargs_falantes: dict[str, int] = {}
    if params.min_speakers is not None:
        kwargs_falantes["min_speakers"] = params.min_speakers
    if params.max_speakers is not None:
        kwargs_falantes["max_speakers"] = params.max_speakers
    saida_diarizacao = pipe(params.wav, **kwargs_falantes)

    turnos_exclusivos = _turnos_de(saida_diarizacao.exclusive_speaker_diarization)
    turnos_com_overlap = _turnos_de(saida_diarizacao.speaker_diarization)
    mapa_rotulos = normalizacao.normalizar_rotulos(turnos_exclusivos)

    _progresso("atribuicao_falantes")
    diarize_df = pd.DataFrame(turnos_exclusivos, columns=["start", "end", "speaker"])
    resultado = whisperx.assign_word_speakers(diarize_df, resultado)

    palavras, segmentos = _extrair_palavras_e_segmentos(resultado, mapa_rotulos)
    turnos_overlap_saida = _turnos_overlap(turnos_com_overlap, mapa_rotulos)
    palavras = normalizacao.marcar_overlap(palavras, turnos_overlap_saida)
    segmentos = normalizacao.marcar_overlap(segmentos, turnos_overlap_saida)

    mapa_falantes = _montar_mapa_falantes(mapa_rotulos, saida_diarizacao, params.embedding_medico)

    _progresso("concluido")
    metricas = {
        "device": device,
        "num_falantes_detectados": len(mapa_rotulos),
        "versoes": {
            "whisperx": _versao_ou_desconhecida("whisperx"),
            "pyannote": _versao_ou_desconhecida("pyannote.audio"),
            "sidecar": __version__,
        },
    }

    return contrato.montar_saida_diarize(
        duracao_audio_ms=duracao_audio_ms,
        palavras=palavras,
        segmentos=segmentos,
        turnos_overlap=turnos_overlap_saida,
        mapa_falantes=mapa_falantes,
        metricas=metricas,
    )


def _executar_enroll(params: Params) -> dict[str, object]:
    device = _resolver_device(params.device)
    pipe = Pipeline.from_pretrained(params.modelos.pyannote_dir)
    pipe.to(torch.device(device))

    embedding, dim = _extrair_embedding_wespeaker(pipe, params.wav, device)
    return contrato.montar_saida_enroll(
        embedding=embedding, dim=dim, modelo_embedding="wespeaker (pyannote community-1)"
    )


def executar(params: Params) -> dict[str, object]:
    """Ponto de entrada unico chamado por ``__main__.py`` (import lazy)."""
    _rotear_logs_para_stderr()
    if params.modo == "enroll":
        return _executar_enroll(params)
    return _executar_diarize(params)
