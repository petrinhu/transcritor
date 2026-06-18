# Motores STT (transcrição) e diarização

> **Tipo:** Referência · **Público:** desenvolvedores e integradores

Catálogo dos motores de reconhecimento de fala (STT) suportados, como o app os
descobre via `engines.json`, a diferença entre engine instalado e em modo *stub*, e o
modelo de diarização.

> **Stack atual (2026-06-18):** STT e diarização rodam via **sherpa-onnx v1.13.3**.
> Engines anteriores (whisper.cpp, Vosk, Parakeet, Qwen3-ASR) foram superados ou
> descontinuados nesta stack. A tabela abaixo reflete o estado atual do `engines.json`.

[← Voltar ao Home](Home)

---

## Engines suportados

Todos os engines rodam **100% offline** via **sherpa-onnx v1.13.3** (C++ puro, zero
Python). A inferência STT usa onnxruntime com backend CUDA (GPU) quando disponível,
com fallback automático para CPU.

| Engine (`id`) | Nome | Padrão? | Idiomas | VRAM mín. | Observações |
|---|---|---|---|---|---|
| `sherpa-whisper` | Whisper large-v3 ONNX (sherpa-onnx) | Sim | pt, pt-BR, * | ~3 GB | Engine atual. GPU/CUDA via onnxruntime. Chunking VAD-driven ~10s. Decode intermediário ao vivo. |

> Engines anteriores (`whisper.cpp`, `faster-whisper`, `vosk`, `parakeet`,
> `qwen3-asr`) foram removidos da stack atual. Ver ADR-0005 em
> [`docs/adr/`](../src/branch/main/docs/adr) para a decisão de migração para
> sherpa-onnx (motivação: distribuição rpm/deb/aur sem bundle cuBLAS/EULA NVIDIA).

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
      "id": "sherpa-whisper",
      "displayName": "Whisper large-v3 ONNX (sherpa-onnx)",
      "installed": true,
      "idiomas": ["pt", "pt-BR", "*"],
      "vramMinMB": 3072,
      "descricao": "OpenAI Whisper large-v3 via sherpa-onnx - engine padrão, GPU/CUDA",
      "models": [
        {
          "id": "large-v3",
          "sizeMB": 3094,
          "wer": "baixo"
        }
      ]
    }
  ]
}
```

Campos por engine: `id`, `displayName`, `installed`, `idiomas`, `vramMinMB`,
`descricao` e a lista `models`. Cada modelo traz `id`, `sizeMB` e `wer` (qualidade
relativa - *word error rate*).

### Modelo STT atual

| Modelo | Tamanho | WER (pt-BR médico) |
|---|---|---|
| `large-v3` (ONNX) | ~3 GB | baixo |

O modelo é **baixado pelo SetupWizard**, com verificação de **SHA-256**. Ver
[Configuração](Configuracao).

---

## Instalado vs. não instalado (modo *stub*)

O campo `"installed"` no `engines.json` indica se o engine está disponível. No
catálogo atual: apenas `sherpa-whisper` marcado `true`.

Quando o modelo ONNX não está presente no caminho esperado, o motor compila em
**modo stub**:

- `carregarModelo()` retorna `false`;
- `transcrever()` retorna vazio (`nullopt`);
- **o app não bloqueia** -- avisa e aguarda o download pelo SetupWizard.

Assim, o binário sempre compila e roda. Ver [Configuração](Configuracao) para o
SetupWizard de download.

---

## Diarização: sherpa-onnx OfflineSpeakerDiarization

A diarização roda via **sherpa-onnx `OfflineSpeakerDiarization`**, em **C++ puro,
zero Python**, após o stop da gravação (processamento em lote, CPU multi-thread):

- **pyannote-segmentation-3.0** (ONNX) -- detecta segmentos de fala e fronteiras de
  falante.
- **CAM++ advanced** (ONNX, Apache-2.0, EER 0.50%) -- extrai embedding de voz por
  segmento.
- **FastClustering** -- agrupa os embeddings em falantes `pessoa_0`, `pessoa_1`, etc.

Os rótulos são **genéricos e por ordem de aparição**. O app nunca assume
automaticamente quem é o médico; o renomeio é manual via ListaFalantes na UI.

A diarização roda de forma assíncrona e não trava o app. O status é exibido na barra
de status (`statusAlterado`).

> **Motivo da migração (ECAPA-TDNN → CAM++):** ver ADR-0005 e a memória de projeto
> `project_diarizacao_real.md`. CAM++ advanced tem EER 0.50% e licença Apache; o
> modelo foi ratificado após validação F0-F5.

Os embeddings de voz são **dados biométricos sensíveis** sob a LGPD. Ver
[Segurança e LGPD](Seguranca-e-LGPD).

---

[← Voltar ao Home](Home) · Próximo: [Solução de problemas](Solucao-de-Problemas)

---

*Revisão: 2026-06-18 · Owner: technical-writer · Deriva de `config/engines.json`, `CMakeLists.txt`, `settings_keys.hpp` e ADR-0005.*
