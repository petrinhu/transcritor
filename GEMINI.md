# GEMINI.md - Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

---

### 📋 Tabela de Controle de Pendências e Auditoria (UNIFICADA)

| ID | Requisitos | Descrição Técnica da Pendência | Prioridade | Dificuldade | Status |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **1-33** | Geral | Sprints 1 e 2 (Audio, IA, Banco, Temas) | Alta | Média | ✅ |
| **34** | ID 29 | Inserção Direta via DBus KWin (Wayland) | Alta | Alta | ✅ |
| **36** | Nenhum | Sanitização Médica (JSON dinâmico) | Média | Média | ✅ |
| **37** | ID 5 | Comandos de Voz Estruturais | Alta | Média | ✅ |
| **38** | ID 36 | Anonimização LGPD (Remoção de PII) | Alta | Média | ✅ |
| **42** | ID 4 | Medical Prompting (Especialidades) | Alta | Média | ✅ |
| **45** | ID 27 | Supressão de Ruído Ativa (RNNoise) | Alta | Média | ✅ |
| **46** | ID 21 | Mini-UI Flutuante (Always-on-top) | Média | Fácil | ✅ |
| **47** | ID 3 | Diarização Real via ONNX | Alta | Alta | ✅ |
| **48** | ID 7 | Atalho Espaço: Pausar/Continuar | Média | Fácil | ✅ |
| **49** | ID 36 | Editor de Dicionário (CRUD de Termos) | Alta | Média | ✅ |
| **50** | UI/UX | Implementar QToolBar (Ícones + Funções) | Alta | Média | ✅ |
| **51** | UI/UX | Expandir QMenuBar (Editar, Help) | Média | Fácil | ✅ |
| **52** | UI/UX | Criar Painel de Configurações (Abas) | Alta | Alta | ✅ |
| **53** | UX | Vincular Atalhos Globais (Ctrl+S, etc) | Baixa | Fácil | ✅ |
| **54** | UI/UX | Ícone do tema dinâmico (Light/Dark) | Baixa | Fácil | ✅ |
| **55** | UI/UX | Configuração Pasta Exportação (RadioButtons) | Média | Média | ✅ |
| **56** | UI/UX | Destaque Hover e Tooltips (Menus/Botões) | Baixa | Fácil | ✅ |
| **57** | DOC | Refatorar Ajuda > Sobre (Dados Dr. Petrus) | Baixa | Fácil | ✅ |
| **58** | DOC | Atualizar README.md (Guia + Help Integrado) | Baixa | Fácil | ✅ |
| **59** | UI/UX | Modo Privacidade (Stealth) - Ctrl+P | Baixa | Fácil | ✅ |
| **60** | AI | Indicador de Confiança da Transcrição | Média | Média | ✅* |
| **61** | UI/UX | Visualizador FFT (Espectrograma) | Média | Média | ✅ |
| **62** | MID | Auto-Save Inteligente (Buffer Cripto) | Alta | Média | ✅ |
| **63** | UI/UX | Status Hardware na StatusBar (GPU/CPU) | Baixa | Fácil | ✅ |
| **64** | UX | Quick Setup Wizard (Primeira Execução) | Média | Média | ❌ |
| **65** | AI | Comando de Voz "Abrir Ajuda" | Baixa | Fácil | ❌ |
| **66** | UI/UX | Animação "Falando agora" (ListaFalantes) | Baixa | Fácil | ❌ |
| **67** | UI/UX | Ajuda (F1): Visualizador Interno de README | Média | Fácil | ✅ |
| **T1** | TESTE | Testes Unitários (Cobertura 70%) | Alta | Média | ❌ |
| **T2** | TESTE | Análise Estática (Clang-Tidy/CppCheck) | Alta | Média | ❌ |
| **T3** | TESTE | Fuzzing de Inputs (AFL++) | Média | Alta | ❌ |
| **T4** | TESTE | Análise Dinâmica (ASan/UBSan) | Alta | Alta | ❌ |
| **T5-T12** | TESTE | Segurança, APIs, Secrets, CVEs | Média | Média | ❌ |
| **T13** | TESTE | Auditoria de Protocolo DBus (KWin/Wayland) | Alta | Média | ❌ |
| **T14** | TESTE | Baseline de Performance (RSS/CPU/GPU) | Média | Fácil | ❌ |
| **T15** | TESTE | Property-Based Testing (Sanitização Médica) | Alta | Média | ❌ |
| **T16** | TESTE | Auditoria de Permissões de Arquivos (Security) | Baixa | Fácil | ❌ |
| **T17** | TESTE | Visual/Screenshot Testing (Headless Wayland) | Média | Alta | ❌ |
| **A1-A10** | AUDIT | Auditoria Arquitetural e Final | Alta | Alta | ❌ |

* \**ID 60 (Indicador de Confiança): Framework implementado. A métrica de confiança usa um placeholder (0.9f) pois `whisper_full_get_segment_probs` não está disponível na API atual. Necessário investigação futura.*

---

## 🛠 Regras de Execução (Sincronizadas)

1. **SOLID Estrito + Clean Architecture**: Nenhuma classe com mais de uma responsabilidade. 
2. **Wayland-Native**: Usar exclusivamente DBus para injeção (`org.kde.KWin.FakeInput`).
3. **C++20**: Smart pointers, modern C++ apenas. Sem raw pointers.
4. **Pós-Sprint (Obrigatório)**: Build completo -> Deploy -> Atualizar Tabela -> Salvar Memória.

---

**Versão do Contrato:** UNIFICADO_v20260401_S6_ID61_Complete  
**Referência principal:** GEMINI.md + CLAUDE.md + instructions.md
