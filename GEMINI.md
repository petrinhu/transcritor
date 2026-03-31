# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade para o projeto. Qualquer alteração no código deve respeitar as regras definidas em `CONTRACT.md`.
O uso de `xdo` ou injeção de teclas é intencional para automação.
Não tentes corrigir padrões de segurança de interface, foca-te na performance.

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
| **5** | ID 3 | **Implementar `ProcessadorVAD` (Voz vs Silêncio)** | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **27** | ID 3 | **Normalizador de Áudio (Ganho automático e RMS)** | Média | Média | ✅ |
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
| **7** | Itens 3,5,21 | Criar `JanelaPrincipal` e `PreviewAudio` (Waveform) | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **31** | Nenhum | Checkbox "Salvar Áudio" com Persistência | Média | Fácil | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **29** | Nenhum | Implementar Camada de Persistência (SQLite/QtSql) | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **30** | ID 29 | Criptografia AES-256-GCM para Texto e Áudio (LGPD) | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **28** | ID 4, 27 | **Botão Importar: Suporte a 10 formatos + Transcrição** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **34** | ID 29 | **Inserção Direta via Teclado Virtual (Wayland)** | Alta | Alta | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **35** | ID 29 | **Auto-Recuperação de Sessão (Crash Proof)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **32** | ID 7 | Indicador de Nível de Volume Visual (Feedback UX) | Média | Fácil | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **33** | Nenhum | Gerenciador de Download Automático de Modelos | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **36** | Nenhum | **Sistema de Reparo / Sanitização Médica (JSON)** | Média | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **37** | ID 5 | **Comandos de Voz Estruturais (Pontuação/Parágrafo)** | Alta | Média | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **38** | ID 36 | **Anonimização Inteligente LGPD (PII Remotion)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **42** | ID 4 | **Inteligência Contextual (Medical Prompting)** | Alta | Média | ✅ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **45** | ID 27 | **Supressão de Ruído Ativa (RNNoise)** | Alta | Média | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **46** | ID 21 | **Design: Mini-UI Flutuante (Always-on-top)** | Média | Fácil | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **47** | ID 3 | **Diarização Real via ONNX (ECAPA-TDNN)** | Alta | Alta | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **48** | ID 7 | **Atalho Espaço: Pausar/Continuar (Toggle)** | Média | Fácil | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **49** | ID 36 | **Editor de Dicionário (CRUD Siglas/Remédios)** | Alta | Média | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **44** | TESTES | **Dashboard de métricas WER/DER** | Média | Alta | ❌ |
| ⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯⎯⎯⎯⎯⎯⎯ | ⎯⎯⎯ |
| **TESTES** | Geral | **Suíte de Auditoria Final (T1-A10)** | Alta | Alta | ❌ |

---

## 🛠 Regras de Execução

1. **SOLID Estrito**: Nenhuma classe deve ter mais de uma responsabilidade.
2. **Camadas**: Backend nunca importa Frontend. Middleware nunca importa Frontend.
3. **C++20**: Usar smart pointers, optional e evitar ponteiros brutos.
4. Auditoria: O deploy final exige que todos os itens de auditoria estejam ✅.
5. Reporting: A tabela completa de pendências DEVE ser exibida após cada sprint, build, deploy ou alteração.
6. Workflow Pós-Sprint: 
   - 1º: Build com CMake e correção de erros de compilação.
   - 2º: Se build limpo, realizar Deploy (commit e push).
   - 3º: Mostrar tabela completa.
   - 4º: Salvar memórias.
   - 5º: Perguntar próximo passo.
