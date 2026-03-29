# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade para o projeto. Qualquer alteração no código deve respeitar as regras definidas em `CONTRACT.md`.

### Status de Pendências

| # | Pendência | Prioridade | Dificuldade | Status |
|:---:|:---|:---:|:---:|:---:|
| 1 | Validar integração `FetchContent` whisper.cpp no CMake | Alta | Média | [✔] |
| 2 | Implementar `DetectorGPU` (CUDA/Vulkan) | Alta | Alta | [✔] |
| 3 | Implementar `CapturadorAudio` (QtMultimedia/PipeWire) | Alta | Média | [x] |

| 4 | Criar Wrapper `MotorWhisper` (Inference) | Alta | Alta | [x] |
| 5 | Implementar `ProcessadorVAD` (Voz vs Silêncio) | Média | Média | [x] |
| 6 | Implementar Extração de Embeddings e Clustering (Diarização) | Alta | Alta | [x] |
| 7 | Criar `JanelaPrincipal` e `PreviewAudio` (Waveform) | Média | Média | [x] |
| 8 | Implementar `FormatadorMarkdown` e Gerenciador de Modelos | Baixa | Fácil | [x] |
| 9 | Configurar GTest/QtTest para módulos core | Alta | Média | [x] |
| 10 | Validar `build-fedora.sh` em ambiente limpo | Média | Fácil | [x] |
| 11 | `SecureBuffer` (Limpeza de RAM pós-transcrição - LGPD) | Alta | Média | [x] |
| 12 | `HotSwapModel` (Troca de modelos em runtime) | Média | Alta | [x] |
| 13 | `DoctorLock` (Calibração e âncora de voz do médico) | Alta | Alta | [x] |
| 14 | `AsyncSanitizedLogger` (Logs sem dados sensíveis) | Média | Média | [x] |
| 15 | `ModelChecksum` (Validação SHA-256 dos modelos) | Alta | Fácil | [x] |
| 16 | `AudioRAII` (Gestão estrita de buffers e drivers) | Alta | Média | [x] |

---

## Regras de Execução

1. **SOLID Estrito**: Nenhuma classe deve ter mais de uma responsabilidade.
2. **Camadas**: Backend nunca importa Frontend. Middleware nunca importa Frontend.
3. **C++20**: Usar `std::optional`, `std::expected` (se disponível) e smart pointers.
4. **Testes**: Todo bug fix deve vir acompanhado de um teste unitário que reproduza o erro.
