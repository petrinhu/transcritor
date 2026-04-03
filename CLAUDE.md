# CLAUDE.md - Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).
Referência completa de regras: CONTRACT.md | ARCHITECTURE.md | TESTES.md | CLAUDE.md global

---

### 📋 Tabela de Controle de Pendências e Auditoria (UNIFICADA)

| ID | Grupo | Descrição Técnica | Prioridade | Dificuldade | Status | Estado Real (Auditado) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **01** | INFRA | CMake config: Fedora 43, Qt6, Ninja, Vulkan, todas as deps | Alta | Média | ❌ | Pendente revisão |
| **02** | INFRA | FetchContent: whisper.cpp v1.7.2, ONNX Runtime, FFTW3, RNNoise | Alta | Média | ❌ | Pendente revisão |
| **03** | INFRA | Build reproduzível: RPATH ($ORIGIN), linkagem robusta, zero warnings | Alta | Média | ❌ | Pendente revisão |
| **04** | INFRA | GPU: GGML_VULKAN=ON, DetectorGPU runtime (NVIDIA/AMD/Intel → CPU fallback) | Alta | Média | ❌ | Pendente revisão |
| **05** | INFRA | Interfaces C++ (ports): IMotorTranscricao, IMotorDiarizacao, ICriptografia, IRepositorioSessao | Alta | Alta | ❌ | Ausentes — violação DIP |
| **06** | BACKEND | MotorWhisper: wrapper whisper.cpp + whisper_init_from_file_with_params + use_gpu runtime | Alta | Alta | ❌ | Pendente revisão |
| **07** | BACKEND | MotorWhisper: suporte multi-modelo (tiny/base/small/large-v3) via QSettings | Alta | Média | ❌ | Pendente revisão |
| **08** | BACKEND | MotorWhisper: confidence score (média de prob. de tokens por segmento) | Média | Média | ❌ | Pendente revisão |
| **09** | BACKEND | ModelChecksum: verificação SHA-256 de integridade dos modelos | Alta | Fácil | ❌ | Pendente revisão |
| **10** | BACKEND | GerenciadorModelos: download assíncrono + listagem + seleção + progresso | Alta | Média | ❌ | Pendente revisão |
| **11** | BACKEND | MotorDiarizacao: ECAPA-TDNN via ONNX Runtime, identificarFalante(), registrarMedico() | Alta | Alta | ❌ | Pendente revisão |
| **12** | BACKEND | GerenciadorBanco: SQLite, schema v1, sessões + segmentos + audit log | Alta | Média | ❌ | Pendente revisão |
| **13** | BACKEND | LeitorEscritorArquivos: leitura de áudio (FFmpeg/WAV), exportação multiformato | Média | Média | ❌ | Pendente revisão |
| **14** | AUDIO | CapturadorAudio: QAudioSource, hotplug, listagem de dispositivos, low-latency | Alta | Média | ❌ | Pendente revisão |
| **15** | AUDIO | ProcessadorVAD: energia RMS + hangover, sensibilidade configurável | Alta | Média | ❌ | Pendente revisão |
| **16** | AUDIO | NormalizadorAudio: auto-gain, fator de ganho configurável | Média | Média | ❌ | Pendente revisão |
| **17** | AUDIO | SupressorRuido: RNNoise integration, processamento in-place | Alta | Média | ❌ | Pendente revisão |
| **18** | AUDIO | Buffer circular 3s zero-copy para Whisper Large | Alta | Média | ❌ | Pendente revisão |
| **19** | AUDIO | Visualizador FFT: espectrograma via FFTW3, conectado ao CapturadorAudio | Média | Média | ❌ | Pendente revisão |
| **20** | DATAMODEL | SegmentoTranscricao {ts_ms, falante_id, texto} — data model central (Foundation) | Alta | Média | ❌ | Ausente — crítico |
| **21** | DATAMODEL | AliasMap\<falante\_id → display\_name\> persistido por sessão (QSettings/SQLite) | Alta | Média | ❌ | Ausente — crítico |
| **22** | DATAMODEL | Nome do médico configurável via QSettings; DoctorLock salva o nome preferido | Alta | Fácil | ❌ | Hardcoded "MÉDICO" |
| **23** | DATAMODEL | DoctorLock: calibração de voz (captura 5s) + salvar embedding + nome do médico | Alta | Média | ❌ | Pendente revisão |
| **24** | DATAMODEL | DoctorLock → Foundation: embedding calibrado conectado a MotorDiarizacao::registrarMedico() | Alta | Média | ❌ | Desconectado |
| **25** | MIDDLEWARE | SanitizadorMedico: dicionário JSON dinâmico, siglas PT-BR, CRUD via GerenciadorDicionario | Alta | Média | ❌ | Pendente revisão |
| **26** | MIDDLEWARE | AnonimizadorLGPD: remoção de PII (CPF, RG, nomes, e-mails, telefones) | Alta | Média | ❌ | Pendente revisão |
| **27** | MIDDLEWARE | ProcessadorComandos: regex engine para comandos de voz estruturais (pontuação, seções) | Alta | Média | ❌ | Pendente revisão |
| **28** | MIDDLEWARE | GerenciadorDicionario: CRUD de termos e siglas médicas (JSON persistido) | Alta | Média | ❌ | Pendente revisão |
| **29** | MIDDLEWARE | GerenciadorPrompts: especialidades médicas para contextualizar inferência Whisper | Alta | Média | ❌ | Pendente revisão |
| **30** | MIDDLEWARE | HotSwapModel: troca de modelo Whisper sem reiniciar o app | Média | Alta | ❌ | Pendente revisão |
| **31** | MIDDLEWARE | InjetorTexto: DBus KWin FakeInput (org.kde.KWin.FakeInput), Wayland nativo | Alta | Alta | ❌ | Pendente revisão |
| **32** | MIDDLEWARE | DetectorGPU: runtime detection Vulkan (NVIDIA/AMD/Intel) → fallback CPU | Alta | Média | ❌ | Pendente revisão |
| **33** | SEGURANÇA | Criptografia AES-256-GCM: todos os dados persistidos localmente | Alta | Alta | ❌ | Pendente revisão |
| **34** | SEGURANÇA | Auto-save inteligente: SecureBuffer criptografado, intervalo configurável | Alta | Média | ❌ | Pendente revisão |
| **35** | SEGURANÇA | Backup de emergência: auto-save base pré-falha | Alta | Média | ❌ | Pendente revisão |
| **36** | SEGURANÇA | Modo Stealth (Ctrl+P): QGraphicsBlurEffect, janela sem foco no Wayland | Baixa | Fácil | ❌ | Pendente revisão |
| **37** | LGPD | Expurgo de dados: data retention policy, exclusão segura de sessões antigas | Alta | Média | ❌ | Pendente revisão |
| **38** | LGPD | Logs anonimizados antes de persistência (nenhum PII em disco sem criptografia) | Alta | Média | ❌ | Pendente revisão |
| **39** | WIZARD | SetupWizard: lógica "mostrar ao iniciar" (checkbox, padrão: ✅, não só 1ª exec) | Alta | Fácil | ❌ | Bug: só 1ª exec |
| **40** | WIZARD | SetupWizard: página de download Whisper (tiny/base/small/large) com progresso | Alta | Média | ❌ | Pendente revisão |
| **41** | WIZARD | SetupWizard: página de download ECAPA-TDNN (modelo de diarização, separado do Whisper) | Alta | Alta | ❌ | Ausente |
| **42** | WIZARD | SetupWizard: configuração de microfone (lista de dispositivos, teste de áudio) | Alta | Fácil | ❌ | Pendente revisão |
| **43** | WIZARD | Aviso ao iniciar se modelo Whisper ou ECAPA-TDNN não encontrado (link → Wizard) | Alta | Fácil | ❌ | Ausente |
| **44** | CONFIG | PainelConfiguracoes: abas (Áudio, IA, Privacidade, Exportação, Aparência) | Alta | Alta | ❌ | Pendente revisão |
| **45** | CONFIG | Config: toggle "exibir wizard ao iniciar" sincronizado com checkbox do Wizard | Baixa | Fácil | ❌ | Ausente |
| **46** | SESSÃO | Diálogo ao iniciar: "Nova Sessão" / "Continuar sessão anterior" (se houver salva) | Alta | Média | ❌ | Ausente |
| **47** | SESSÃO | Salvar sessão: SegmentoTranscricao[] + AliasMap + nome médico, AES-256-GCM | Alta | Alta | ❌ | Ausente |
| **48** | SESSÃO | Carregar sessão: descriptografar + recarregar tela com falantes e segmentos anteriores | Alta | Alta | ❌ | Ausente |
| **49** | UI | JanelaPrincipal: layout base — editor (rich text), lista falantes, preview áudio, statusbar | Alta | Alta | ❌ | Pendente revisão |
| **50** | UI | QToolBar: ícones + ações (gravar, parar, exportar, config, stealth, tema) | Alta | Média | ❌ | Pendente revisão |
| **51** | UI | QMenuBar: menus Arquivo, Editar, Visualizar, Ajuda completos | Média | Fácil | ❌ | Pendente revisão |
| **52** | UI | StatusBar: backend GPU ativo, modelo carregado, confiança, CPU% | Baixa | Fácil | ❌ | Pendente revisão |
| **53** | UI | Motor de temas Light/Dark via QSS, troca dinâmica sem reiniciar | Média | Fácil | ❌ | Pendente revisão |
| **54** | UI | Atalhos de teclado globais: Espaço (pausar/continuar), Ctrl+S, Ctrl+P, F1 | Alta | Fácil | ❌ | Pendente revisão |
| **55** | UI | MiniPainel flutuante always-on-top (modo compacto para consulta) | Média | Fácil | ❌ | Pendente revisão |
| **56** | UI | JanelaAjuda (F1): visualizador interno de README.md com Markdown renderizado | Baixa | Fácil | ❌ | Pendente revisão |
| **57** | UI | Assets: ícones médicos SVG, sistema .qrc, integração com temas | Baixa | Fácil | ❌ | Pendente revisão |
| **58** | DIARIZAÇÃO | Display formatado por segmento: [ddmmyyyy - hh:mm:ss.d - utc+x] - [nome]: texto | Alta | Média | ❌ | Ausente |
| **59** | DIARIZAÇÃO | ListaFalantes: pulse animation em quem está falando agora | Baixa | Fácil | ❌ | Pendente revisão |
| **60** | DIARIZAÇÃO | ListaFalantes: rename (duplo clique) → atualiza AliasMap → rebinda retroativamente na tela | Alta | Média | ❌ | Ausente |
| **61** | DIARIZAÇÃO | Limite de 5 falantes além do médico (PESSOA_1..PESSOA_5); aviso se limite atingido | Média | Fácil | ❌ | Ausente |
| **62** | DIARIZAÇÃO | Indicador de confiança de transcrição por segmento (barra visual ou %) | Média | Média | ❌ | Pendente revisão |
| **63** | EXPORT | Export .txt: [timestamp] - [nome]: texto, um segmento por linha | Alta | Fácil | ❌ | Pendente revisão |
| **64** | EXPORT | Export .md: formatação Markdown com cabeçalho de sessão + segmentos por falante | Alta | Fácil | ❌ | Pendente revisão |
| **65** | EXPORT | Export .json: metadados de sessão + array de SegmentoTranscricao com AliasMap | Alta | Média | ❌ | Pendente revisão |
| **66** | EXPORT | Export .srt: legenda com timestamp SRT + identificação de falante | Alta | Média | ❌ | Pendente revisão |
| **67** | EXPORT | Export .pdf: relatório médico formatado com cabeçalho + segmentos por falante | Média | Alta | ❌ | Pendente revisão |
| **68** | EXPORT | Clipboard export: mesmo formato do .txt, Ctrl+C disponível | Alta | Fácil | ❌ | Pendente revisão |
| **T01** | TESTE | Testes Unitários: cobertura ≥70% (QtTest + GoogleTest, LCOV) | Alta | Alta | ❌ | Pendente revisão |
| **T02** | TESTE | Análise Estática: Clang-Tidy (bugprone-*, modernize-*) + CppCheck zero erros reais | Alta | Média | ❌ | Pendente revisão |
| **T03** | TESTE | Fuzzing de Inputs: AFL++ nos parsers (SanitizadorMedico, JSON, comandos) | Média | Alta | ❌ | Não iniciado |
| **T04** | TESTE | Análise Dinâmica: ASan + UBSan (zero leaks, zero UB) | Alta | Alta | ❌ | Pendente revisão |
| **T05** | TESTE | Scanning de Dependências: Trivy (versões estáveis, sem CVEs críticos) | Média | Média | ❌ | Pendente revisão |
| **T06** | TESTE | Teste de APIs: Hurl/FFUF (DBus, SQLite) | Média | Média | ❌ | Não iniciado |
| **T07** | TESTE | Scanning de Binário: Radare2 (symbols, hardcoded strings) | Média | Média | ❌ | Não iniciado |
| **T08** | TESTE | Verificação de Secrets: Gitleaks (zero secrets no histórico git) | Alta | Fácil | ❌ | Não iniciado |
| **T09** | TESTE | Teste de Rede: Nmap surface (zero portas abertas — app 100% local) | Baixa | Fácil | ❌ | Não iniciado |
| **T10** | TESTE | SQL Injection: Prepared Statements em todas as queries SQLite | Alta | Média | ❌ | Não iniciado |
| **T11** | TESTE | Fuzzing de Protocolos: DBus FakeInput com inputs malformados | Média | Alta | ❌ | Não iniciado |
| **T12** | TESTE | Busca de CVEs nas Dependências: Grype | Média | Média | ❌ | Não iniciado |
| **T13** | TESTE | Auditoria de Protocolo DBus (KWin/Wayland): replay + validação de mensagens | Alta | Média | ❌ | Não iniciado |
| **T14** | TESTE | Baseline de Performance: RSS/CPU/GPU por sessão de 30min | Média | Fácil | ❌ | Não iniciado |
| **T15** | TESTE | Property-Based Testing: SanitizadorMedico (inputs aleatórios, sem crash/corrupção) | Alta | Média | ❌ | Não iniciado |
| **T16** | TESTE | Auditoria de Permissões de Arquivos (0600 para dados criptografados) | Baixa | Fácil | ❌ | Não iniciado |
| **T17** | TESTE | Visual/Screenshot Testing: Headless Wayland (Weston/Xvfb) | Média | Alta | ❌ | Não iniciado |
| **A01** | AUDIT | Descoberta e Modelagem: mapa completo de classes, dependências, camadas | Alta | Alta | ❌ | Não iniciado |
| **A02** | AUDIT | Auditoria de Arquitetura e Camadas: violações de Clean Arch / DIP / SRP | Alta | Alta | ❌ | Não iniciado |
| **A03** | AUDIT | UI/UX e Acessibilidade: contraste, navegação teclado, tooltips | Média | Média | ❌ | Não iniciado |
| **A04** | AUDIT | QA Geral C++: Rule of Five, RAII, smart pointers, sem raw pointers | Alta | Alta | ❌ | Não iniciado |
| **A05** | AUDIT | Análise Estática e Dinâmica C++: Clang-Tidy full + Valgrind Memcheck | Alta | Alta | ❌ | Não iniciado |
| **A06** | AUDIT | Cobertura de Testes: LCOV/Gcovr, relatório HTML, ≥70% por módulo | Alta | Média | ❌ | Não iniciado |
| **A07** | AUDIT | Dependências e Acoplamento: métricas de coupling (CA, CE, instabilidade) | Média | Média | ❌ | Não iniciado |
| **A08** | AUDIT | Consistência .hpp vs .cpp: toda declaração implementada, sem stubs silenciosos | Alta | Média | ❌ | Não iniciado |
| **A09** | AUDIT | Análise Arquitetural Geral: revisão completa por camada (Front/Mid/End) | Alta | Alta | ❌ | Não iniciado |
| **A10** | AUDIT | Relatório Final de Auditoria: documento consolidado com todos os achados | Alta | Alta | ❌ | Não iniciado |

---

## 🛠 Regras de Execução (Sincronizadas com CONTRACT.md)

1. **Arquitetura Hexagonal + Clean Arch**: Isolamento total via interfaces. UI e Infraestrutura são adaptadores. Nenhuma violação de camada.
2. **SOLID Estrito**: SRP (uma razão para mudar), OCP (extensão via novas classes), LSP, ISP (interfaces ≤5 métodos), DIP (depender de abstrações).
3. **TDD & ATDD First**: Teste de aceitação → testes unitários → implementação. Nenhum código sem teste falhando primeiro (Red).
4. **Wayland-Native**: DBus exclusivo (`org.kde.KWin.FakeInput`). Sem X11.
5. **C++20**: Smart pointers, RAII, Rule of Five/Zero. Zero raw pointers owning.
6. **Zero-Cloud**: 100% offline. Sem APIs externas.
7. **Criptografia**: AES-256-GCM em todos os dados persistidos.
8. **LGPD**: Anonimização antes de logs ou persistência.
9. **Pós-Sprint**: Build limpo → commit → tabela atualizada → memória salva.

---

**Versão do Contrato:** UNIFICADO_v20260403_S7_Review
**Referência principal:** CONTRACT.md + ARCHITECTURE.md + TESTES.md + CLAUDE.md global
