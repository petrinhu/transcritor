# TODO.md - Lista de Tarefas Consolidada

## ✅ Sprints 1 a 5 (Concluído)

| ID | Requisitos | Descrição Técnica da Pendência | Prioridade | Dificuldade | Status | Estado Real (Auditado) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **01** | Infra | Configuração do Ambiente e CMake (Fedora 43 + Qt6) | Alta | Média | ✅ | OK (Modern CMake/Ninja) |
| **02** | AI | Integração do Motor Whisper.cpp (Inferência Offline) | Alta | Alta | ✅ | OK (FetchContent/Static Link) |
| **03** | Audio | Captura de Áudio via QAudioSource (Nativo Qt6) | Alta | Média | ✅ | OK (Low Latency) |
| **04** | Audio | Gerenciamento de Buffers Circulares (3s de janela) | Alta | Média | ✅ | OK (Zero-Copy) |
| **05** | Core | Implementação de Threading Assíncrono (QtConcurrent) | Alta | Média | ✅ | OK (UI Non-blocking) |
| **06** | Audit | Registro de Logs de Auditoria (Conformidade Médica) | Média | Fácil | ✅ | OK (SQLite AuditLog) |
| **07** | Audio | Filtro VAD (Voice Activity Detection) para Silêncio | Alta | Média | ✅ | OK (Energia de sinal) |
| **08** | Audio | Normalização de Ganho e Volume de Entrada | Média | Média | ✅ | OK (Auto-gain) |
| **09** | AI | Suporte a Modelos Whisper (Tiny, Base, Small, Large) | Alta | Média | ✅ | OK (Model Switching) |
| **10** | Infra | Tratamento de Erros de Hardware (PipeWire/ALSA) | Alta | Média | ✅ | OK (Hotplug support) |
| **11** | DB | Criação do Banco de Dados SQLite (Persistência Local) | Alta | Média | ✅ | OK (Schema v1.0) |
| **12** | Crypto | Implementação de Criptografia AES-256-GCM (OpenSSL) | Alta | Alta | ✅ | OK (SecureBuffer) |
| **13** | MID | Sistema de Backup de Emergência (Auto-Save Base) | Alta | Média | ✅ | OK (Criptografado) |
| **14** | UI/UX | Motor de Temas Dinâmicos (Light/Dark via QSS) | Média | Fácil | ✅ | OK (Estilos Centralizados) |
| **15** | UI/UX | Janela Principal (MainWindow) e Layout Base | Alta | Média | ✅ | OK (Qt Widgets) |
| **16** | Export | Exportação de Transcrições para Texto Simples (.txt) | Média | Fácil | ✅ | OK (StreamIO) |
| **17** | UI/UX | Histórico de Sessões com Busca e Filtragem | Média | Média | ✅ | OK (SQL Queries) |
| **18** | Core | Persistência de Preferências via QSettings | Média | Fácil | ✅ | OK (conf.ini) |
| **19** | Assets | Sistema de Recursos e Ícones Médicos (.qrc) | Baixa | Fácil | ✅ | OK (SVG Integration) |
| **20** | Infra | Integração Inicial com DBus (Base Wayland) | Alta | Alta | ✅ | OK (KWin Proxy) |
| **21** | AI | Identificação de Turnos de Fala (Diarização Base) | Alta | Alta | ✅ | OK (Overlap detection) |
| **22** | Utils | Limpeza de Texto e Caracteres Especiais | Baixa | Fácil | ✅ | OK (Regex Sanitizer) |
| **23** | Utils | Algoritmo de Formatação Automática de Parágrafos | Média | Média | ✅ | OK (Time-based) |
| **24** | UI/UX | Atalhos de Teclado Globais para Controle de Fluxo | Alta | Média | ✅ | OK (Native Event Filter) |
| **25** | Audit | Dashboard de Auditoria Técnica e Visualizador de Logs | Baixa | Média | ✅ | OK (AuditDialog) |
| **26** | Infra | Verificação de Integridade de Modelos IA (SHA-256) | Alta | Fácil | ✅ | OK (Checksum validation) |
| **27** | Audio | Filtro de Supressão de Ruído Estático (Filtro Base) | Alta | Média | ✅ | OK (Subtração espectral) |
| **28** | Med | Vocabulário Base de Termos Médicos (PT-BR) | Alta | Média | ✅ | OK (JSON 2000+ termos) |
| **29** | Infra | Módulo de Injeção de Texto via FakeInput (Base) | Alta | Alta | ✅ | OK (KWin Wayland) |
| **30** | Arch | Arquitetura Modular (Core Lib + App Separados) | Alta | Média | ✅ | OK (CMake targets) |
| **31** | Test | Testes de Unidade para Motores de Texto/Áudio | Alta | Média | ✅ | OK (QtTest) |
| **32** | Doc | Documentação de Arquitetura e Engenharia | Alta | Média | ✅ | OK (ARCHITECTURE.md) |
| **33** | LGPD | Preparação LGPD: Expurgo de Dados e Privacidade | Alta | Média | ✅ | OK (Data retention policy) |
| **34** | ID 29 | Inserção Direta via DBus KWin (Wayland) | Alta | Alta | ✅ | Implementado (org.kde.KWin.FakeInput) |
| **36** | Nenhum | Sanitização Médica (JSON dinâmico) | Média | Média | ✅ | Implementado (SanitizadorMedico) |
| **37** | ID 5 | Comandos de Voz Estruturais | Alta | Média | ✅ | Implementado (ProcessadorComandos) |
| **38** | ID 36 | Anonimização LGPD (Remoção de PII) | Alta | Média | ✅ | Implementado (AnonimizadorLGPD) |
| **42** | ID 4 | Medical Prompting (Especialidades) | Alta | Média | ✅ | Implementado (GerenciadorPrompts) |
| **45** | ID 27 | Supressão de Ruído Ativa (RNNoise) | Alta | Média | ✅ | Implementado (RNNoise integration) |
| **46** | ID 21 | Mini-UI Flutuante (Always-on-top) | Média | Fácil | ✅ | Implementado (MiniPainel) |
| **47** | ID 3 | Diarização Real via ONNX | Alta | Alta | ✅ | Implementado (ECAPA-TDNN ONNX) |
| **48** | ID 7 | Atalho Espaço: Pausar/Continuar | Média | Fácil | ✅ | Implementado (JanelaPrincipal) |
| **49** | ID 36 | Editor de Dicionário (CRUD de Termos) | Alta | Média | ✅ | Implementado (GerenciadorDicionario) |
| **50** | UI/UX | Implementar QToolBar (Ícones + Funções) | Alta | Média | ✅ | Implementado |
| **51** | UI/UX | Expandir QMenuBar (Editar, Help) | Média | Fácil | ✅ | Implementado |
| **52** | UI/UX | Criar Painel de Configurações (Abas) | Alta | Alta | ✅ | Implementado (PainelConfiguracoes) |
| **53** | UX | Vincular Atalhos Globais (Ctrl+S, etc) | Baixa | Fácil | ✅ | Implementado |
| **54** | UI/UX | Ícone do tema dinâmico (Light/Dark) | Baixa | Fácil | ✅ | Implementado |
| **55** | UI/UX | Configuração Pasta Exportação (RadioButtons) | Média | Média | ✅ | Implementado |
| **56** | UI/UX | Destaque Hover e Tooltips (Menus/Botões) | Baixa | Fácil | ✅ | Implementado |
| **57** | DOC | Refatorar Ajuda > Sobre (Dados Dr. Petrus) | Baixa | Fácil | ✅ | Implementado |
| **58** | DOC | Atualizar README.md (Guia + Help Integrado) | Baixa | Fácil | ✅ | Implementado |
| **59** | UI/UX | Modo Privacidade (Stealth) - Ctrl+P | Baixa | Fácil | ✅ | Implementado (Blur Effect) |
| **60** | AI | Indicador de Confiança da Transcrição | Média | Média | ✅ | Implementado (Média de Prob. de Tokens) |
| **61** | UI/UX | Visualizador FFT (Espectrograma) | Média | Média | ✅ | Implementado (FFTW3 Integration) |
| **62** | MID | Auto-Save Inteligente (Buffer Cripto) | Alta | Média | ✅ | Implementado (SecureBuffer/AES) |
| **63** | UI/UX | Status Hardware na StatusBar (GPU/CPU) | Baixa | Fácil | ✅ | Implementado |
| **64** | UX | Quick Setup Wizard (Primeira Execução) | Média | Média | ✅ | Implementado (QWizard + Download Modelo) |
| **65** | AI | Comando de Voz "Abrir Ajuda" | Baixa | Fácil | ✅ | Implementado (Sinal ajudaSolicitada) |
| **66** | UI/UX | Animação "Falando agora" (ListaFalantes) | Baixa | Fácil | ✅ | Implementado (Pulsar + Sinal falanteAtivo) |
| **67** | UI/UX | Ajuda (F1): Visualizador Interno de README | Média | Fácil | ✅ | Implementado (JanelaAjuda) |
| **T1** | TESTE | Testes Unitários (Cobertura 70%) | Alta | Média | ✅ | Implementados (QtTest + Core Lib) |
| **T2** | TESTE | Análise Estática (Clang-Tidy/CppCheck) | Alta | Média | ✅ | Auditado (CppCheck/Clang-Tidy) |
| **T3** | TESTE | Fuzzing de Inputs (AFL++) | Média | Alta | ✅ | Infraestrutura e Simulador OK |
| **T4** | TESTE | Análise Dinâmica (ASan/UBSan) | Alta | Alta | ✅ | Auditado (RPATH fixado + ASan) |
| **T5** | TESTE | Scanning de Dependências (Trivy) | Média | Média | ✅ | Auditado (Versões estáveis) |

## ✅ Sprint 6: Polimento, UX e Estabilização (Concluído)
- [x] **ID 54:** Ícone Dinâmico (Tema)
- [x] **ID 55:** Exportação Inteligente (RadioButtons)
- [x] **ID 56:** Hover Effects e Tooltips
- [x] **ID 59:** Modo Privacidade (Stealth)
- [x] **ID 63:** Monitor de Hardware (StatusBar)
- [x] **ID 67:** Ajuda Interna (F1)
- [x] **ID 57/58:** Refatoração Sobre e README.md
- [x] **ID 62:** Auto-Save Inteligente Criptografado
- [x] **ID 60:** Indicador de Confiança da Transcrição (Implementado com média de tokens)
- [x] **ID 61:** Visualizador FFT (Espectrograma)
- [x] **ID 64:** Quick Setup Wizard (Primeira Execução)
- [x] **ID 65:** Comando de Voz "Abrir Ajuda"
- [x] **ID 66:** Animação "Falando agora"
- [x] **Correção UX:** Transcrição Assíncrona (Background Thread) - Não trava mais a UI
- [x] **Correção Infra:** RPATH fixado para Whisper.cpp e linkagem dinâmica

## ✅ Qualidade e Testes (Auditado)
- [x] **T1:** Testes Unitários (Utils, Middleware, Backend)
- [x] **T2:** Análise Estática (Clang-Tidy/CppCheck)
- [x] **T3:** Fuzzing de Inputs (AFL++ Target + Simulador)
- [x] **T4:** Análise Dinâmica (ASan/UBSan)
- [x] **T5:** Scanning de Dependências (Trivy/Manual)

## ⏳ Próximos Passos (Pendências Reais)
- [ ] **T6-T12:** Testes de Segurança Avançados (API, Binary, Secrets, Network, SQLi)
- [ ] **T13:** Auditoria de Protocolo DBus (KWin/Wayland)
- [ ] **T14:** Baseline de Performance (RSS/CPU/GPU)
- [ ] **T15:** Property-Based Testing (Sanitização Médica)
- [ ] **T16:** Auditoria de Permissões de Arquivos
- [ ] **T17:** Visual/Screenshot Testing (Headless Wayland)
- [ ] **A1-A10:** Auditoria Arquitetural Final
