"""Contrato JSON v1 C++ <-> sidecar (params + saida + erro).

Stdlib only -- nao importa whisperx/torch/pyannote. Ver schema completo em
docs/superpowers/plans/2026-07-16-migracao-hibrida.md secao 0.

Papel de cada peca:
- ``validar(dict) -> Params``: unico ponto de entrada de params vindos do C++
  (stdin). Levanta ``ErroContrato`` tipado, nunca deixa passar dict cru.
- ``montar_erro`` / ``montar_saida_diarize`` / ``montar_saida_enroll``: unicos
  pontos de SAIDA -- garantem que o JSON escrito no stdout sempre bate com o
  contrato (versao, campos obrigatorios).
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Any

VERSAO_CONTRATO = 1

CODIGOS_ERRO = frozenset(
    {
        "PARAMS_INVALIDOS",
        "WAV_AUSENTE",
        "WAV_INVALIDO",
        "MODELO_AUSENTE",
        "SEM_GPU",
        "FALHA_INFERENCIA",
        "VERSAO_CONTRATO",
    }
)

_MODOS_VALIDOS = frozenset({"diarize", "enroll"})
_DEVICES_VALIDOS = frozenset({"cuda", "cpu", "auto"})

# compute_type do CTranslate2 (faster-whisper por baixo do whisperX). O lado
# C++ (DetectorGPU) escolhe por VRAM e passa aqui; o sidecar OBEDECE. Enum
# fechado -- qualquer outro valor e PARAMS_INVALIDOS (nunca repassado cru pro
# CTranslate2, que abortaria com erro opaco de runtime). Ausente = None: o
# pipeline aplica um fallback seguro pro alvo 4GB (int8), nunca float16.
_COMPUTE_TYPES_VALIDOS = frozenset({"int8", "float16", "int8_float16", "float32"})

# Campos de "modelos" obrigatorios por modo (plano secao 0.2: enroll so exige
# pyannote_dir; diarize precisa dos tres, pois usa ASR+align+diarizacao).
# Publico (sem underscore): __main__.py reusa para a checagem barata de
# existencia em disco, sem duplicar o conhecimento de quais campos importam.
MODELOS_OBRIGATORIOS_POR_MODO = {
    "diarize": ("whisper_dir", "align_dir", "pyannote_dir"),
    "enroll": ("pyannote_dir",),
}


class ErroContrato(Exception):
    """Erro de validacao/protocolo -- carrega o erro tipado do contrato."""

    def __init__(self, codigo: str, mensagem: str, fase: str = "parsing") -> None:
        assert codigo in CODIGOS_ERRO, f"codigo de erro fora do enum: {codigo}"
        self.codigo = codigo
        self.mensagem = mensagem
        self.fase = fase
        super().__init__(f"{codigo}: {mensagem}")


@dataclass(frozen=True)
class Modelos:
    whisper_dir: str = ""
    align_dir: str = ""
    pyannote_dir: str = ""


@dataclass(frozen=True)
class Params:
    versao_contrato: int
    modo: str
    wav: str
    device: str
    modelos: Modelos
    idioma: str = "pt"
    min_speakers: int | None = None
    max_speakers: int | None = None
    embedding_medico: list[float] | None = None
    embedding_medico_dim: int = 0
    batch_size: int = 8
    compute_type: str | None = None
    timeout_interno_s: int = 600


def _exigir(bruto: dict[str, Any], campo: str) -> Any:
    if campo not in bruto or bruto[campo] in (None, ""):
        raise ErroContrato("PARAMS_INVALIDOS", f"campo obrigatorio ausente: {campo}")
    return bruto[campo]


def validar(bruto: dict[str, Any]) -> Params:
    """Valida o dict cru (json.loads do stdin) e devolve um ``Params`` tipado.

    Levanta ``ErroContrato`` no primeiro problema encontrado -- a ordem dos
    checks importa (versao antes de tudo, senao um payload de outra versao
    do contrato pode ter chaves que nem existem mais aqui).
    """
    if not isinstance(bruto, dict):
        raise ErroContrato("PARAMS_INVALIDOS", "payload nao e um objeto JSON")

    versao = bruto.get("versao_contrato")
    if versao != VERSAO_CONTRATO:
        raise ErroContrato(
            "VERSAO_CONTRATO",
            f"versao_contrato={versao!r} nao suportada (esperado {VERSAO_CONTRATO})",
        )

    modo = _exigir(bruto, "modo")
    if modo not in _MODOS_VALIDOS:
        raise ErroContrato(
            "PARAMS_INVALIDOS", f"modo desconhecido: {modo!r} (esperado diarize|enroll)"
        )

    wav = _exigir(bruto, "wav")
    device = bruto.get("device", "auto")
    if device not in _DEVICES_VALIDOS:
        raise ErroContrato(
            "PARAMS_INVALIDOS", f"device invalido: {device!r} (esperado cuda|cpu|auto)"
        )

    modelos_bruto = _exigir(bruto, "modelos")
    if not isinstance(modelos_bruto, dict):
        raise ErroContrato("PARAMS_INVALIDOS", "campo 'modelos' deve ser um objeto")
    for campo in MODELOS_OBRIGATORIOS_POR_MODO[modo]:
        if not modelos_bruto.get(campo):
            raise ErroContrato(
                "PARAMS_INVALIDOS", f"campo obrigatorio ausente: modelos.{campo}"
            )
    modelos = Modelos(
        whisper_dir=modelos_bruto.get("whisper_dir", ""),
        align_dir=modelos_bruto.get("align_dir", ""),
        pyannote_dir=modelos_bruto.get("pyannote_dir", ""),
    )

    min_speakers = bruto.get("min_speakers")
    max_speakers = bruto.get("max_speakers")
    if min_speakers is not None and max_speakers is not None and min_speakers > max_speakers:
        raise ErroContrato(
            "PARAMS_INVALIDOS",
            f"min_speakers ({min_speakers}) > max_speakers ({max_speakers})",
        )

    embedding_medico = bruto.get("embedding_medico")
    embedding_medico_dim = bruto.get("embedding_medico_dim", 0) or 0
    if embedding_medico is not None and len(embedding_medico) != embedding_medico_dim:
        raise ErroContrato(
            "PARAMS_INVALIDOS",
            f"embedding_medico dim inconsistente: len={len(embedding_medico)} "
            f"mas embedding_medico_dim={embedding_medico_dim}",
        )

    compute_type = bruto.get("compute_type")
    if compute_type is not None and compute_type not in _COMPUTE_TYPES_VALIDOS:
        raise ErroContrato(
            "PARAMS_INVALIDOS",
            f"compute_type invalido: {compute_type!r} "
            f"(esperado int8|float16|int8_float16|float32)",
        )

    return Params(
        versao_contrato=versao,
        modo=modo,
        wav=wav,
        device=device,
        modelos=modelos,
        idioma=bruto.get("idioma", "pt"),
        min_speakers=min_speakers,
        max_speakers=max_speakers,
        embedding_medico=embedding_medico,
        embedding_medico_dim=embedding_medico_dim,
        batch_size=bruto.get("batch_size", 8),
        compute_type=compute_type,
        timeout_interno_s=bruto.get("timeout_interno_s", 600),
    )


def montar_erro(codigo: str, mensagem: str, fase: str, modo: str | None = None) -> dict[str, Any]:
    assert codigo in CODIGOS_ERRO, f"codigo de erro fora do enum: {codigo}"
    return {
        "versao_contrato": VERSAO_CONTRATO,
        "ok": False,
        "modo": modo,
        "erro": {"codigo": codigo, "mensagem": mensagem, "fase": fase},
    }


def montar_saida_diarize(
    *,
    duracao_audio_ms: int,
    palavras: list[dict[str, Any]],
    segmentos: list[dict[str, Any]],
    turnos_overlap: list[dict[str, Any]],
    mapa_falantes: dict[str, dict[str, Any]],
    metricas: dict[str, Any],
) -> dict[str, Any]:
    return {
        "versao_contrato": VERSAO_CONTRATO,
        "ok": True,
        "modo": "diarize",
        "duracao_audio_ms": duracao_audio_ms,
        "palavras": palavras,
        "segmentos": segmentos,
        "turnos_overlap": turnos_overlap,
        "mapa_falantes": mapa_falantes,
        "metricas": metricas,
    }


def montar_saida_enroll(
    *, embedding: list[float], dim: int, modelo_embedding: str
) -> dict[str, Any]:
    return {
        "versao_contrato": VERSAO_CONTRATO,
        "ok": True,
        "modo": "enroll",
        "embedding": embedding,
        "dim": dim,
        "modelo_embedding": modelo_embedding,
    }
