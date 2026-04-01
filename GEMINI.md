# Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Este documento serve como a **memória de trabalho** e **contrato de qualidade** unificado do projeto.  
Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

---

### 📋 Tabela de Controle de Pendências e Auditoria (Exaustiva – Referência GEMINI.md)

| ID     | Requisitos     | Descrição Técnica da Pendência                          | Prioridade | Dificuldade | Status |
|--------|----------------|---------------------------------------------------------|------------|-------------|--------|
| **1-33**| Geral         | Sprints 1 e 2 (Audio, IA, Banco, Temas)                | Alta      | Média      | ✅     |
| **34** | ID 29         | Inserção Direta via DBus KWin (Wayland)                | Alta      | Alta       | ✅     |
| **36** | Nenhum        | Sanitização Médica (JSON dinâmico)                     | Média     | Média      | ✅     |
| **38** | ID 36         | Anonimização LGPD (Remoção de PII)                     | Alta      | Média      | ✅     |
| **42** | ID 4          | Medical Prompting (Especialidades)                     | Alta      | Média      | ✅     |
| **45** | ID 27         | Supressão de Ruído Ativa (RNNoise)                     | Alta      | Média      | ✅     |
| **46** | ID 21         | Mini-UI Flutuante (Always-on-top)                      | Média     | Fácil      | ✅     |
| **48** | ID 7          | Atalho Espaço: Pausar/Continuar                        | Média     | Fácil      | ✅     |
| **49** | ID 36         | Editor de Dicionário (CRUD de Termos)                  | Alta      | Média      | ✅     |
| **50** | UI/UX         | Implementar QToolBar (Ícones + Funções)                | Alta      | Média      | ✅     |
| **51** | UI/UX         | Expandir QMenuBar (Editar, Help)                       | Média     | Fácil      | ✅     |
| **52** | UI/UX         | Criar Painel de Configurações (Abas)                   | Alta      | Alta       | ✅     |
| **53** | UX            | Vincular Atalhos Globais (Ctrl+S, etc)                 | Baixa     | Fácil      | ✅     |
| **54** | UI/UX | Ícone do tema dinâmico (Light/Dark) | Baixa | Fácil | ✅ |
| **55** | UI/UX | Configuração Pasta Exportação (RadioButtons) | Média | Média | ✅ |
| **56** | UI/UX | Destaque Hover e Tooltips (Menus/Botões) | Baixa | Fácil | ✅ |

| **57** | DOC | Refatorar Ajuda > Sobre (Dados Dr. Petrus) | Baixa | Fácil | ✅ |
| **58** | DOC | Atualizar README.md (Guia + Help Integrado) | Baixa | Fácil | ✅ |
| **59** | UI/UX | Modo Privacidade (Stealth) - Ctrl+P | Baixa | Fácil | ✅ |

| **60** | AI            | Indicador de Confiança da Transcrição                  | Média     | Média      | ❌     |
| **61** | UI/UX         | Visualizador FFT (Espectrograma)                       | Média     | Média      | ❌     |
| **62** | MID           | Auto-Save Inteligente (Buffer Cripto)                  | Alta      | Média      | ❌     |
| **63** | UI/UX | Status Hardware na StatusBar (GPU/CPU) | Baixa | Fácil | ✅ |
| **64** | UX            | Quick Setup Wizard (Primeira Execução)                 | Média     | Média      | ❌     |
| **65** | AI            | Comando de Voz "Abrir Ajuda"                           | Baixa     | Fácil      | ❌     |
| **66** | UI/UX | Animação "Falando agora" (ListaFalantes) | Baixa | Fácil | ❌ |
| **67** | UI/UX | Ajuda (F1): Visualizador Interno de README | Média | Fácil | ✅ |
| **68** | AI | Integração TTS (Piper) para leitura de notas | Média | Alta | ❌ |
| **69** | AI | Machine Translation (Bergamot) para multilíngue | Baixa | Alta | ❌ |
| **70** | UX | Tray Icon (Bandeja) para controle rápido | Média | Fácil | ❌ |
| **71** | MID | Gravação Paralela em WAV (Auditoria) | Baixa | Média | ❌ |
| **72** | CHORE | Suporte a Empacotamento Flatpak | Média | Média | ❌ |
| **73** | MID | DBus Speech API (Interface net.mkiol.Speech) | Alta | Média | ❌ |
| **74** | MID | Systemd Service para IA (Carregamento em background) | Baixa | Média | ❌ |
| **75** | MID | Normalização EBU R128 (Áudio Profissional) | Média | Média | ❌ |
| **76** | AI | LLM Summarizer Local (Resumo da Consulta) | Alta | Alta | ❌ |
| **77** | UI/UX | Heatmap de Fala (Diarização Visual) | Baixa | Média | ❌ |
| **37** | ID 5 | Comandos de Voz Estruturais | Alta | Média | ✅ |

| **47** | ID 3          | Diarização Real via ONNX                               | Alta      | Alta       | ✅     |
| **T1** | TESTE         | Testes Unitários (Cobertura 70%)                       | Alta      | Média      | ❌     |
| **T2** | TESTE         | Análise Estática (Clang-Tidy/CppCheck)                 | Alta      | Média      | ❌     |
| **T3** | TESTE         | Fuzzing de Inputs (AFL++)                              | Média     | Alta       | ❌     |
| **T4** | TESTE         | Análise Dinâmica (ASan/UBSan)                          | Alta      | Alta       | ❌     |
| **T5-T12** | TESTE     | Segurança, APIs, Secrets, CVEs                         | Média     | Média      | ❌     |
| **A1-A10** | AUDIT     | Auditoria Arquitetural e Final                         | Alta      | Alta       | ❌     |

---

## 🛠 Regras de Execução (Unificadas)

1. **SOLID Estrito + Clean Architecture**: Nenhuma classe com mais de uma responsabilidade. Toda lógica deve respeitar as camadas definidas em **ARCHITECTURE.md** e **CONTRACT.md**.
2. **Wayland-Native**: Evitar X11/xdotool. Usar exclusivamente DBus ou protocolos nativos (org.kde.KWin.FakeInput, etc.).
3. **C++20**: Smart pointers, modern C++ apenas. Sem raw pointers, sem macros desnecessárias.
4. **Pós-Sprint (Obrigatório)**: Após finalizar qualquer sprint ou tarefa significativa:
   - Build completo (`mkdir -p build && cd build && cmake .. && make -j$(nproc)`).
   - Corrigir todas as falhas de compilação e warnings.
   - Executar testes unitários e análise estática.
   - Commit com mensagem clara.
   - Deploy via `./scripts/build-fedora.sh`. Use ssh://git@codeberg.org/petrinhu/transcritor.git
   - Atualizar esta tabela de pendências.
   - Memorizar o estado atual.
   - Mostrar a tabela completa atualizada e solicitar ao usuário qual o próximo passo.

---

## Comandos Úteis (Fedora)

- **Build:** `mkdir -p build && cd build && cmake .. && make -j$(nproc)`
- **Testes:** `./build/tests/test_backend`
- **Deploy:** `./scripts/build-fedora.sh`

---

## 📝 Notas de Arquitetura (Unificadas)

- **Injeção de Dependência:** `org.kde.KWin.FakeInput` via DBus para compatibilidade Wayland (conforme **ARCHITECTURE.md**).
- **Áudio:** PipeWire via QtMultimedia.
- **IA:** whisper.cpp (execução local) + RNNoise para supressão ativa de ruído.
- **Dicionário Médico:** Persistência em `QStandardPaths::AppDataLocation` (escrita permitida no Linux).
- **Referências Obrigatórias:** Todas as decisões arquiteturais devem seguir **ARCHITECTURE.md**, **CONTRACT.md** e **TESTES.md**. Nunca desviar dessas especificações.

---

## Sempre (Fluxo Obrigatório)

- Após acabar sprint, build, conserte falhas, memorize, commit, deploy, mostre tabela completa de pendências e solicite ao usuário qual o próximo passo.
- Que forem solicitados os testes pelo usuário, use os testes em **TESTES.md**.
- Que for solicitado salvar memória, inclua instructions.md, GEMINI.md e CLAUDE.md, além dos outros arquivos que você usa.
- Que for atualizada a tabela, atualize TODO.md

## Nunca

- Esqueça de ser fiel ao **ARCHITECTURE.md** e ao **CONTRACT.md**.
- Adicione regras novas além das já definidas nos documentos de referência.
- Quebre SOLID, Clean Architecture, rigor C++20 ou compatibilidade Wayland-Native.

---

**Versão do Contrato:** UNIFICADO_v20260401  
**Referência principal:** GEMINI.md + CLAUDE.md + instructions.md
