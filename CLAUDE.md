# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a "memória de trabalho" e contrato de qualidade para o projeto.
Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

---

### 📋 Tabela de Controle de Pendências (Resumo Sprint 4)

| ID | Requisitos | Descrição Técnica | Status |
| :---: | :--- | :--- | :---: |
| **1-33** | Geral | Core (Audio, IA, Banco, Temas) | ✅ |
| **34** | ID 29 | Inserção Direta via DBus KWin (Wayland) | ✅ |
| **36** | ID 36 | Sanitização Médica (JSON dinâmico) | ✅ |
| **38** | ID 36 | Anonimização LGPD (Remoção de PII) | ✅ |
| **42** | ID 4 | Medical Prompting (Especialidades) | ✅ |
| **45** | ID 27 | Supressão de Ruído Ativa (RNNoise) | ✅ |
| **46** | ID 21 | Mini-UI Flutuante (Always-on-top) | ✅ |
| **48** | ID 7 | Atalho Espaço: Pausar/Continuar | ✅ |
| **49** | ID 36 | Editor de Dicionário (CRUD UI) | ✅ |
| **50** | UI/UX | Implementar QToolBar (Ícones) | ❌ |
| **51** | UI/UX | Expandir QMenuBar (Editar, Help) | ❌ |
| **52** | UI/UX | Painel de Configurações (Tabs) | ❌ |
| **37** | ID 5 | Comandos de Voz Estruturais | ❌ |
| **47** | ID 3 | Diarização Real via ONNX | ❌ |

---

## 🛠 Comandos Úteis (Fedora)

- **Build:** `mkdir -p build && cd build && cmake .. && make -j$(nproc)`
- **Testes:** `./build/tests/test_backend`
- **Deploy:** `./scripts/build-fedora.sh`

## 📝 Notas de Arquitetura
- **Injeção:** Usando `org.kde.KWin.FakeInput` via DBus para compatibilidade Wayland.
- **Áudio:** PipeWire via QtMultimedia.
- **IA:** whisper.cpp (Local) + RNNoise para supressão.
- **Dicionário:** Persistência em `QStandardPaths::AppDataLocation` para permitir escrita no Linux.
