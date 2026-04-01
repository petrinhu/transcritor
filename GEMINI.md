# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade.
Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

---

### 📋 Tabela de Controle de Pendências e Auditoria (Exaustiva)

| ID | Requisitos | Descrição Técnica da Pendência | Prioridade | Dificuldade | Status |
| :---: | :--- | :--- | :---: | :---: | :---: |
| **1-33** | Geral | Sprints 1 e 2 (Audio, IA, Banco, Temas) | Alta | Média | ✅ |
| **34** | ID 29 | Inserção Direta via DBus KWin (Wayland) | Alta | Alta | ✅ |
| **36** | Nenhum | Sanitização Médica (JSON dinâmico) | Média | Média | ✅ |
| **38** | ID 36 | Anonimização LGPD (Remoção de PII) | Alta | Média | ✅ |
| **42** | ID 4 | Medical Prompting (Especialidades) | Alta | Média | ✅ |
| **45** | ID 27 | Supressão de Ruído Ativa (RNNoise) | Alta | Média | ✅ |
| **46** | ID 21 | Mini-UI Flutuante (Always-on-top) | Média | Fácil | ✅ |
| **48** | ID 7 | Atalho Espaço: Pausar/Continuar | Média | Fácil | ✅ |
| **49** | ID 36 | Editor de Dicionário (CRUD de Termos) | Alta | Média | ✅ |
| **50** | UI/UX | Implementar QToolBar (Ícones + Funções) | Alta | Média | ✅ |
| **51** | UI/UX | Expandir QMenuBar (Editar, Help) | Média | Fácil | ✅ |
| **52** | UI/UX | Criar Painel de Configurações (Abas) | Alta | Alta | ✅ |
| **53** | UX | Vincular Atalhos Globais (Ctrl+S, etc) | Baixa | Fácil | ✅ |
| **37** | ID 5 | Comandos de Voz Estruturais | Alta | Média | ✅ |
| **47** | ID 3 | Diarização Real via ONNX | Alta | Alta | ✅ |
| **T1** | TESTE | Testes Unitários (Cobertura 70%) | Alta | Média | ❌ |
| **T2** | TESTE | Análise Estática (Clang-Tidy/CppCheck) | Alta | Média | ❌ |
| **T3** | TESTE | Fuzzing de Inputs (AFL++) | Média | Alta | ❌ |
| **T4** | TESTE | Análise Dinâmica (ASan/UBSan) | Alta | Alta | ❌ |
| **T5-T12** | TESTE | Segurança, APIs, Secrets, CVEs | Média | Média | ❌ |
| **A1-A10** | AUDIT | Auditoria Arquitetural e Final | Alta | Alta | ❌ |

---

## 🛠 Regras de Execução

1. **SOLID Estrito**: Nenhuma classe com mais de uma responsabilidade.
2. **Wayland-Native**: Evitar X11/xdotool. Usar DBus ou protocolos nativos.
3. **C++20**: Smart pointers e modern C++ apenas.
4. **Pós-Sprint**: Build -> Deploy -> Update Tabela -> Memory.
