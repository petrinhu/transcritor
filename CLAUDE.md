# GEMINI.md - Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

---

### 📋 Tabela de Controle de Pendências e Auditoria (UNIFICADA)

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
| **T1** | TESTE | Testes Unitários (Cobertura 70%) | Alta | Média | ✅ | Refeito: 9 exec, ~100 testes reais (era 5 exec com placeholders). Bugfix: ModelChecksum SIGSEGV corrigido. |
| **T2** | TESTE | Análise Estática (Clang-Tidy/CppCheck) | Alta | Média | ✅ | **COMPLETO v2:** 0 avisos bugprone/clang-diagnostic. 24 narrowing+widening corrigidos, dangling pointer eliminado, deprecated migrado, deadcode removido, UTF-8 fix. |
| **T3** | TESTE | Fuzzing de Inputs (AFL++) | Média | Alta | ✅ | Infraestrutura e Simulador OK |
| **T4** | TESTE | Análise Dinâmica (ASan/UBSan) | Alta | Alta | ✅ | Auditado (RPATH fixado + ASan) |
| **T5** | TESTE | Scanning de Dependências (Trivy) | Média | Média | ✅ | Auditado (Versões estáveis) |
| **T6** | TESTE | Teste de APIs (Hurl/FFUF) | Média | Média | ❌ | Não iniciado |
| **T7** | TESTE | Scanning de Binário (Radare2) | Média | Média | ❌ | Não iniciado |
| **T8** | TESTE | Verificação de Secrets (Gitleaks) | Alta | Média | ❌ | Não iniciado |
| **T9** | TESTE | Teste de Rede (Nmap Surface) | Baixa | Média | ❌ | Não iniciado |
| **T10** | TESTE | SQL Injection (Prepared Statements) | Alta | Média | ❌ | Não iniciado |
| **T11** | TESTE | Fuzzing de Protocolos de Rede | Média | Alta | ❌ | Não iniciado |
| **T12** | TESTE | Busca de CVEs nas Dependências (Grype) | Média | Média | ❌ | Não iniciado |
| **T13** | TESTE | Auditoria de Protocolo DBus (KWin/Wayland) | Alta | Média | ❌ | Não iniciado |
| **T14** | TESTE | Baseline de Performance (RSS/CPU/GPU) | Média | Fácil | ❌ | Não iniciado |
| **T15** | TESTE | Property-Based Testing (Sanitização Médica) | Alta | Média | ❌ | Não iniciado |
| **T16** | TESTE | Auditoria de Permissões de Arquivos (Security) | Baixa | Fácil | ❌ | Não iniciado |
| **T17** | TESTE | Visual/Screenshot Testing (Headless Wayland) | Média | Alta | ❌ | Não iniciado |
| **A1-A10** | AUDIT | Auditoria Arquitetural e Final | Alta | Alta | ❌ | Não iniciado |
| **68** | DIAR | **Data model central:** `SegmentoTranscricao {ts_ms, falante_id, texto}` + `AliasMap<id→nome>` — backbone de tela, export e session | Alta | Média | ❌ | Não iniciado |
| **69** | DIAR | **Nome do médico configurável** via QSettings (não hardcoded `"MÉDICO"`); DoctorLock salva o nome | Alta | Fácil | ❌ | Não iniciado |
| **70** | DIAR | **Display por segmento:** `[ddmmyyyy - hh:mm:ss.d - utc+x] - [nome]: texto` na tela de transcrição (HTML/rich text, não plain text) | Alta | Média | ❌ | Não iniciado |
| **71** | DIAR | **ListaFalantes: rename** (duplo clique) → atualiza AliasMap → rebinda retroativamente toda a transcrição na tela; persiste na sessão | Alta | Média | ❌ | Não iniciado |
| **72** | DIAR | **Export estruturado** (txt/md/json/srt/pdf) usando `SegmentoTranscricao` + AliasMap — falante + timestamp por linha | Alta | Média | ❌ | Não iniciado |
| **73** | DIAR | **Clipboard export** com falante + timestamp (mesmo formato do export em arquivo) | Alta | Fácil | ❌ | Não iniciado |
| **74** | DIAR | **Aviso de modelo não encontrado** ao iniciar: QDialog com link "Abrir Wizard"; aplica a Whisper e ECAPA-TDNN | Alta | Fácil | ❌ | Não iniciado |
| **75** | UI | **Wizard: checkbox "mostrar ao iniciar"** (padrão: ✅). Atualmente só mostra na 1ª execução — corrigir lógica em `main.cpp` | Alta | Fácil | ❌ | Não iniciado |
| **76** | UI | **Configurações: toggle "exibir wizard ao iniciar"** sincronizado com checkbox do Wizard | Baixa | Fácil | ❌ | Não iniciado |
| **77** | SESS | **Diálogo ao iniciar** (após wizard): "Nova Sessão" / "Continuar sessão anterior" (somente se houver sessão salva) | Alta | Média | ❌ | Não iniciado |
| **78** | SESS | **Salvar/carregar sessão:** segmentos + AliasMap + nome médico, criptografado AES-256-GCM | Alta | Alta | ❌ | Não iniciado |
| **79** | DIAR | **Modelo ECAPA-TDNN no Wizard:** adicionar página de download do modelo de diarização (separado do Whisper); aviso se ausente | Alta | Alta | ❌ | Não iniciado |
| **80** | DIAR | **DoctorLock → Foundation:** conectar embedding calibrado ao `MotorDiarizacao::registrarMedico()` efetivo (atualmente desconectado) | Alta | Média | ❌ | Não iniciado |

---

## 🛠 Regras de Execução (Sincronizadas)

1. **Arquitetura Hexagonal (Ports and Adapters) + Clean Arch**: Isolamento total do domínio (Foundation) via interfaces. A UI e a Infraestrutura são meros adaptadores.
2. **SOLID Estrito**: Nenhuma classe com mais de uma responsabilidade. 
3. **TDD & ATDD First**: Todo novo recurso ou correção deve iniciar pelo Teste de Aceitação (ATDD) seguido pelos Testes Unitários (TDD). Implementação só ocorre após teste falhar (Red).
3. **Wayland-Native**: Usar exclusivamente DBus para injeção (`org.kde.KWin.FakeInput`).
3. **C++20**: Smart pointers, modern C++ apenas. Sem raw pointers.
4. **Pós-Sprint (Obrigatório)**: Build completo -> Deploy -> Atualizar Tabela -> Salvar Memória.

---

**Versão do Contrato:** UNIFICADO_v20260403_S6_Complete_Asynchronous
**Referência principal:** GEMINI.md + CLAUDE.md + instructions.md
