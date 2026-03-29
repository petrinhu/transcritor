# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade para o projeto. Qualquer alteração no código deve respeitar as regras definidas em `CONTRACT.md`.

---

### 📋 Tabela de Controle de Pendências e Auditoria

| ID | Requisitos | Descrição Técnica da Pendência | Prioridade | Dificuldade | Status |
| :---: | :--- | :--- | :---: | :---: | :---: |
| **1** | Nenhum | Validar integração `FetchContent` whisper.cpp no CMake | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **2** | ID 1 | Implementar `DetectorGPU` (CUDA/Vulkan) com aviso CPU | Alta | Alta | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **3** | Qt6Multi | Implementar `CapturadorAudio` (Qt6/PipeWire) | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **4** | ID 1 | **Criar Wrapper `MotorWhisper` (Inference engine)** | Alta | Alta | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **5** | ID 3 | Implementar `ProcessadorVAD` (Voz vs Silêncio) | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **27** | ID 3 | **Normalizador de Áudio (Ganho automático e RMS)** | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **31** | Nenhum | **Checkbox "Salvar Áudio" com Persistência** | Média | Fácil | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **28** | ID 4, 27 | **Botão Importar: Suporte a 10 formatos + Transcrição** | Alta | Média | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **21** | Nenhum | **Design UI: Medical Minimalist + KDE Breeze (L/D/Auto)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **22** | ID 21 | Implementar ThemeManager (Troca de ícones/QSS) | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **23** | ID 4 | **Módulos de Formatação (SRT, TXT, JSON, MD, PDF)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **24** | ID 23 | Botão Exportar (Dropdown) com memória de formato | Média | Fácil | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **25** | ID 23 | Botão Copiar para Clipboard + RadioButtons | Média | Fácil | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **6** | ID 4 | Implementar Extração de Embeddings (Diarização) | Alta | Alta | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **7** | Itens 3,5,21 | Criar `JanelaPrincipal` e `PreviewAudio` (Waveform) | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **11** | ID 4 | `SecureBuffer` (Limpeza de RAM - LGPD) | Alta | Média | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **13** | ID 6 | `DoctorLock` (Calibração/Âncora de voz do médico) | Alta | Alta | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **16** | ID 3 | **`AudioRAII` (Gestão estrita de hardware)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **20** | ID 8 | Limpar Gravações (com Warning de confirmação) | Alta | Fácil | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **26** | Nenhum | Configuração de Formato Default e Persistência | Baixa | Fácil | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **TESTES** | Geral | **Suíte de Auditoria Final (T1-A10)** | Alta | Alta | ❌ |

---

## 🛠 Regras de Execução

1. **SOLID Estrito**: Nenhuma classe deve ter mais de uma responsabilidade.
2. **Camadas**: Backend nunca importa Frontend. Middleware nunca importa Frontend.
3. **C++20**: Usar smart pointers, optional e evitar ponteiros brutos.
4. **Auditoria**: O deploy final exige que todos os itens de auditoria estejam ✅.
