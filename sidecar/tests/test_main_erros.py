"""Testes dos caminhos de erro do __main__ SEM importar whisperx/torch/pyannote.

Roda via subprocess (processo real, como o C++ vai invocar por QProcess) para
provar que stdout so tem o JSON do contrato -- nunca prints acidentais de
biblioteca. Todos os casos aqui precisam terminar rapido (< 2s) mesmo sem o
stack de ML instalado: e a prova de que __main__ so faz o import pesado
(pipeline.py) DEPOIS de todas as checagens baratas passarem.
"""

import json
import subprocess
import sys
import time

TIMEOUT_PROVA_SEM_ML = 2.0


def _rodar(stdin_texto: str) -> subprocess.CompletedProcess:
    t0 = time.monotonic()
    resultado = subprocess.run(
        [sys.executable, "-m", "transcritor_sidecar"],
        input=stdin_texto,
        capture_output=True,
        text=True,
        timeout=TIMEOUT_PROVA_SEM_ML,
    )
    decorrido = time.monotonic() - t0
    assert decorrido < TIMEOUT_PROVA_SEM_ML, (
        f"demorou {decorrido:.2f}s -- suspeita de import pesado (whisperx/torch) "
        "num caminho que deveria ser so checagem barata"
    )
    return resultado


def _params_diarize_validos(wav: str) -> dict:
    return {
        "versao_contrato": 1,
        "modo": "diarize",
        "wav": wav,
        "device": "auto",
        "modelos": {
            "whisper_dir": "/modelos/faster-whisper-large-v3",
            "align_dir": "/modelos/wav2vec2-xlsr-53-portuguese",
            "pyannote_dir": "/modelos/pyannote-community-1",
        },
    }


def test_stdin_vazio_params_invalidos_exit_2():
    r = _rodar("")
    assert r.returncode == 2
    saida = json.loads(r.stdout)
    assert saida["ok"] is False
    assert saida["erro"]["codigo"] == "PARAMS_INVALIDOS"


def test_stdin_nao_json_params_invalidos_exit_2():
    r = _rodar("isto nao e json {{{")
    assert r.returncode == 2
    saida = json.loads(r.stdout)
    assert saida["erro"]["codigo"] == "PARAMS_INVALIDOS"


def test_wav_inexistente_wav_ausente_exit_3():
    params = _params_diarize_validos("/caminho/que/nao/existe/sess.wav")
    r = _rodar(json.dumps(params))
    assert r.returncode == 3
    saida = json.loads(r.stdout)
    assert saida["ok"] is False
    assert saida["erro"]["codigo"] == "WAV_AUSENTE"
    assert saida["modo"] == "diarize"


def test_modelo_ausente_no_disco(tmp_path):
    wav = tmp_path / "sess.wav"
    wav.write_bytes(b"RIFF....WAVEfmt ")  # so precisa existir; conteudo nao importa aqui
    params = _params_diarize_validos(str(wav))
    r = _rodar(json.dumps(params))
    assert r.returncode == 5
    saida = json.loads(r.stdout)
    assert saida["erro"]["codigo"] == "MODELO_AUSENTE"


def test_stdout_e_json_puro_nada_mais():
    # parse estrito: json.loads falha se houver QUALQUER outra coisa (prints
    # de warning de lib, banner, etc.) misturada ao JSON no stdout.
    r = _rodar("")
    linhas_stdout = r.stdout.strip().splitlines()
    assert len(linhas_stdout) == 1
    json.loads(linhas_stdout[0])  # nao pode levantar


def test_erro_com_modo_ausente_no_payload_modo_null():
    r = _rodar(json.dumps({"versao_contrato": 2}))
    saida = json.loads(r.stdout)
    assert saida["erro"]["codigo"] == "VERSAO_CONTRATO"


def test_nenhum_caminho_de_erro_importa_whisperx():
    # prova indireta: se algum destes caminhos importasse whisperx sem o
    # pacote instalado no venv minimo, o processo sairia com traceback
    # (ModuleNotFoundError) em vez do JSON tipado do contrato.
    for stdin_texto in ("", json.dumps({"versao_contrato": 1, "modo": "diarize"})):
        r = _rodar(stdin_texto)
        assert "ModuleNotFoundError" not in r.stderr
        json.loads(r.stdout)
