# Motores STT (transcrição) e diarização

> **Tipo:** Referência · **Público:** desenvolvedores e integradores

Catálogo dos motores de reconhecimento de fala (STT) suportados, como o app os
descobre via `engines.json`, a diferença entre engine instalado e em modo *stub*, e o
modelo de diarização.

[← Voltar ao Home](Home)

---

## Engines suportados

Todos os engines rodam **100% offline**. Apenas o whisper.cpp é compilado por padrão;
os demais exigem uma flag de CMake (ver [Instalação](Instalacao)).

| Engine (`id`) | Nome | Padrão? | Flag de build | Idiomas | VRAM mín. | Observações |
|---|---|---|---|---|---|---|
| `whisper` | Whisper.cpp | Sim (sempre compilado) | - (sempre) | pt, pt-BR, * | 0 | Engine padrão; suporte GPU (Vulkan) / CPU. |
| `faster-whisper` | Faster-Whisper (CTranslate2) | Não | `-DWITH_FASTER_WHISPER=ON` | pt, pt-BR, * | 0 | Até ~4× mais rápido; CPU-only INT8 (CTranslate2 v4.7.2). |
| `vosk` | Vosk (Kaldi) | Não | `-DWITH_VOSK=ON` | pt-BR | 0 (RAM ~500 MB) | Extremamente leve; pt-BR oficial. Requer `libvosk`. |
| `parakeet` | Parakeet-TDT (ONNX) | Não | `-DWITH_PARAKEET=ON` | en, pt | 2048 MB | Recomendado só para idioma ≠ pt-BR. |
| `qwen3-asr` | Qwen3-ASR 1.7B (ONNX) | Não | `-DWITH_QWEN3=ON` | * (52 idiomas) | 4096 MB | Multilíngue (inclui pt-BR); modelo 1.7B pede VRAM ≥ 4 GB. |

Os campos da tabela vêm do catálogo
[`config/engines.json`](../src/branch/main/config/engines.json) e das opções do
[`CMakeLists.txt`](../src/branch/main/CMakeLists.txt).

---

## O catálogo `engines.json`

O arquivo `config/engines.json` é lido em **runtime** (copiado para `build/config/`
no build e instalado em `share/transcritor/config/`). Estrutura resumida:

```json
{
  "schemaVersion": 1,
  "engines": [
    {
      "id": "whisper",
      "displayName": "Whisper.cpp",
      "installed": true,
      "idiomas": ["pt", "pt-BR", "*"],
      "vramMinMB": 0,
      "descricao": "OpenAI Whisper via whisper.cpp - engine padrão, suporte GPU/CPU",
      "models": [
        {
          "id": "base",
          "url": "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.bin",
          "sha256": "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe",
          "sizeMB": 142,
          "wer": "medium-high"
        }
      ]
    }
  ]
}
```

Campos por engine: `id`, `displayName`, `installed`, `idiomas`, `vramMinMB`
(e `ramMinMB` quando aplicável), `descricao` e a lista `models`. Cada modelo traz
`id`, `url`, `sha256`, `sizeMB` e `wer` (qualidade relativa - *word error rate*).

### Modelos do Whisper (catálogo atual)

| Modelo | Tamanho | WER |
|---|---|---|
| `tiny` | 75 MB | alto |
| `base` | 142 MB | médio-alto |
| `small` | 466 MB | médio |
| `medium` | 1528 MB | baixo |
| `large-v3` | 3094 MB | mais baixo |

Os modelos são **baixados pelo SetupWizard**, com verificação de **SHA-256** quando o
catálogo informa o hash. Ver [Configuração](Configuracao).

---

## Instalado vs. não instalado (modo *stub*)

O campo `"installed"` no `engines.json` indica se o engine está disponível. No catálogo
atual: `whisper` e `faster-whisper` marcados `true`; `vosk`, `parakeet` e `qwen3-asr`
marcados `false`.

Quando um engine **não** é habilitado por flag de build, o motor correspondente
compila em **modo stub**:

- `carregarModelo()` retorna `false`;
- `transcrever()` retorna vazio (`nullopt`);
- **o app não bloqueia** - apenas aquele engine fica indisponível.

Assim, o binário sempre compila e roda, independentemente de quais engines opcionais
foram habilitados. Para usar um engine não padrão, habilite a flag e recompile (ver
[Instalação](Instalacao)).

> Para Vosk, além de `-DWITH_VOSK=ON`, é preciso ter a `libvosk` no sistema (ou
> apontar `-DVOSK_ROOT=...`). Sem a lib, o CMake avisa e compila o `MotorVosk` em
> modo stub mesmo com a flag ligada.

---

## Diarização: pyannote + ECAPA-TDNN (C++ puro)

A diarização (distinguir o médico do paciente) roda em **C++ puro via ONNX Runtime,
zero Python**:

- **ECAPA-TDNN** (ONNX) extrai o *embedding* biométrico de voz; o do médico é o
  perfil de referência (DoctorLock).
- **pyannote** (segmentação) compõe o orquestrador opcional.

O motor é selecionável em runtime pela chave `diarizacao/motor`:

| Valor | Comportamento |
|---|---|
| `pyannote` | Orquestrador pyannote + ECAPA (`SegmentadorPyannote` + `GerenciadorEmbeddings`). |
| `ecapa` (default) | Modo legado: somente ECAPA via `GerenciadorEmbeddings`. |

O *embedding* da voz do médico é **dado biométrico sensível** sob a LGPD, com regras
próprias de retenção e revogação - ver [Segurança e LGPD](Seguranca-e-LGPD).

> A escolha de thresholds de comparação é uma decisão clínica documentada (limiar mais
> alto para o médico evita falso-positivo; mais baixo para pacientes novos favorece o
> *recall*). Detalhe nos aprendizados técnicos do projeto (CLAUDE.md, ID-10).

---

[← Voltar ao Home](Home) · Próximo: [Solução de problemas](Solucao-de-Problemas)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `config/engines.json`, `CMakeLists.txt` e `settings_keys.hpp`.*
