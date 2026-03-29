# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade para o projeto. Qualquer alteração no código deve respeitar as regras definidas em `CONTRACT.md`.

---

### 📋 Tabela de Controle de Pendências e Auditoria

| ID | Pré-requisito | Descrição da Pendência | Prioridade | Dificuldade | Status |
|:---:|:---|:---|:---:|:---:|:---:|
| 1 | Nenhum | Validar integração `FetchContent` whisper.cpp no CMake | Alta | Média | ✅ |
| --- | --- | --- | --- | --- | --- |
| 2 | ID 1 | Implementar `DetectorGPU` (CUDA/Vulkan) com aviso CPU | Alta | Alta | ✅ |
| --- | --- | --- | --- | --- | --- |
| 3 | Qt6Multimedia | Implementar `CapturadorAudio` (Qt6/PipeWire) | Alta | Média | ✅ |
| --- | --- | --- | --- | --- | --- |
| 4 | ID 1 | **Criar Wrapper `MotorWhisper` (Inference engine)** | Alta | Alta | ✅ |
| --- | --- | --- | --- | --- | --- |
| 21 | Nenhum | **Design UI: Medical Minimalist + KDE Breeze (Light/Dark/Auto)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 22 | ID 21 | Implementar ThemeManager (Lógica de troca dinâmica de ícones/QSS) | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 5 | ID 3 | Implementar `ProcessadorVAD` (Voz vs Silêncio) | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 6 | ID 4 | Implementar Extração de Embeddings e Clustering (Diarização) | Alta | Alta | ❌ |
| --- | --- | --- | --- | --- | --- |
| 7 | ID 3, 5, 21 | Criar `JanelaPrincipal` e `PreviewAudio` (Waveform) | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 8 | ID 1, 4 | Implementar `FormatadorMarkdown` e Gerenciador de Modelos | Baixa | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| 9 | ID 1-8 | Configurar GTest/QtTest para módulos core | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 10 | ID 1-9 | Validar `build-fedora.sh` em ambiente limpo | Média | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| 11 | ID 4 | `SecureBuffer` (Limpeza de RAM pós-transcrição - LGPD) | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 12 | ID 4 | `HotSwapModel` (Troca de modelos em runtime) | Média | Alta | ❌ |
| --- | --- | --- | --- | --- | --- |
| 13 | ID 6 | `DoctorLock` (Calibração e âncora de voz do médico) | Alta | Alta | ❌ |
| --- | --- | --- | --- | --- | --- |
| 14 | Nenhum | `AsyncSanitizedLogger` (Logs sem dados sensíveis) | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 15 | ID 8 | `ModelChecksum` (Validação SHA-256 dos modelos) | Alta | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| 16 | ID 3 | `AudioRAII` (Gestão estrita de buffers e drivers) | Alta | Média | ✅ |
| --- | --- | --- | --- | --- | --- |
| 17 | ID 4 | Dicionário Médico (Lexicon Custom) | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 18 | ID 8 | Compressão de Áudio (Opus/OGG) para arquivamento | Baixa | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| 19 | ID 7 | Interface de Correção Rápida (Fine-tuning UI) | Média | Alta | ❌ |
| --- | --- | --- | --- | --- | --- |
| 20 | ID 8 | Limpar Gravações (com Warning de confirmação) | Alta | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T1** | Core | **[TESTE] Testes Unitários (QtTest/GTest)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T2** | Core | **[TESTE] Análise Estática (cppcheck/clang-tidy)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T3** | ID 3, 4 | **[TESTE] Fuzzing de Inputs (AFL++/libFuzzer)** | Média | Alta | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T4** | Core | **[TESTE] Análise Dinâmica de Memória (ASan/Valgrind)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T5** | Infra | **[TESTE] Scanning de Dependências (trivy)** | Alta | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T8** | Git | **[TESTE] Verificação de Secrets (gitleaks)** | Alta | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| **T12** | Infra | **[TESTE] Busca de CVEs nas Dependências** | Alta | Fácil | ❌ |
| --- | --- | --- | --- | --- | --- |
| **A2** | Core | **[AUDITORIA] Arquitetura e Camadas (violações)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **A3** | UI | **[AUDITORIA] UI/UX e Acessibilidade (WCAG AA)** | Média | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **A6** | Core | **[AUDITORIA] Cobertura de Testes (LCOV >= 70%)** | Alta | Média | ❌ |
| --- | --- | --- | --- | --- | --- |
| **A10** | Geral | **[AUDITORIA] Relatório Final e Patches** | Alta | Fácil | ❌ |

---

## 🛠 Regras de Execução

1. **SOLID Estrito**: Nenhuma classe deve ter mais de uma responsabilidade.
2. **Camadas**: Backend nunca importa Frontend. Middleware nunca importa Frontend.
3. **C++20**: Usar `std::optional`, `std::expected` (se disponível) e smart pointers.
4. **Testes**: Todo bug fix deve vir acompanhado de um teste unitário que reproduza o erro.
5. **Auditoria**: O deploy final exige que todos os itens [AUDITORIA] estejam ✅.
