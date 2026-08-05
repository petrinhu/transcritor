# ROADMAP — Fases Estratégicas Transcritor Médico

**Versão**: 2026-04-22 | **Status**: ~28/135 itens concluídos (~21%)

---

## Visao Geral

O Transcritor Medico e a **ponte entre a consulta gravada e o prontuario SOAP**. O produto entrega uma transcricao diarizada com timestamps; o medico exporta o resultado e cola numa LLM externa (ChatGPT, Claude, etc.) que monta o prontuario com raciocinio clinico (qualquer especialidade medica). A LLM nao e parte do app -- o app e 100% offline e zero-cloud.

Fluxo principal: gravar consulta → transcricao ao vivo (linha provisoria) → diarizacao em lote pos-stop → exportar SRT + TXT diarizado → LLM externa → prontuario SOAP.

Stack atual: **sherpa-onnx v1.13.3** -- Whisper large-v3 ONNX (STT, GPU/CUDA) + pyannote-segmentation-3.0/CAM++ (diarizacao, CPU multi-thread, lote). Zero Python, zero cloud. Distribuicao planejada em rpm/deb/aur.

O roadmap abaixo detalha as 5 fases de implementacao:

| Fase | Foco | Timeline | IDs | Status |
|:---|:---|:---|:---|:---|
| **1** | Parallelização de Pipeline | Semanas 1-2 | 110-115 | 🔴 Design complete, aguarda impl |
| **2** | Gestão de Sessões + UI Display | Semanas 3-4 | 16, 25-30, 114 | 🔴 Bloqueado por Fase 1 |
| **3** | Wizard + Download de Modelos | Semanas 5-6 | 21-24, 74-75, 77-79 | 🔴 Bloqueado por Fases 1-2 |
| **4** | UI Completa + Export | Semanas 7-8 | 49-72, 31-32, 56-58, 62-68 | 🔴 Bloqueado por Fase 2 |
| **5** | Testes + Auditoria QA | Semanas 9-10 | T01-T17, A01-A10 | 🔴 Final stage |

---

## Fase 1: Parallelização de Pipeline (Semanas 1-2)

**Objetivo**: Implementar arquitetura paralela com lock-free MPMC queue + multi-threading STT + async diarization.

### Dependências
- ✅ Concluído: IDs 00-09, 11 (foundation layer + audio capture existente)
- Requer: GPU context pooling, CUDA streams com priorities, latency monitoring

### IDs Critérios

| ID | Nome | Descrição | Prioridade | Entrada |
|:---|:---|:---|:---|:---|
| **110** | GPU Context Pool | moodycamel::ConcurrentQueue, eager alloc, health check, VRAM detection | CRÍTICA | Design complete |
| **111** | STT Multi-Threading | 4 contextos Whisper dinâmicos (1-4 conforme GPU VRAM), CUDA streams c/ priorities | CRÍTICA | Design: "GPU Context Pooling com 1-4 STT threads" |
| **112** | Diarization Async | Thread separada, paralelo c/ encryption, fallback UNKNOWN_SPEAKER, P99 <15s | CRÍTICA | Design: "Parallelização com deferred diarization" |
| **113** | Performance Monitoring | Latency tracker (P50/P95/P99), 6 instrumentation points, zero overhead | Alta | Design complete |
| **114** | AliasMap LRU Cache | Load-on-demand, 20-slot cache, event-driven invalidation, eventual consistency | CRÍTICA | Design: "Eventual consistency AliasMap" |
| **115** | Pipeline Integration | Wire all stages (capture→preprocess→STT→diarization→encryption→DB→display), backpressure | CRÍTICA | Depends on 110-114 |

### Success Criteria
- [ ] Capture → STT latency: P50 <2s, P99 <5s (vs baseline ~10s)
- [ ] Memory stable: RSS +0% (moodycamel reuses allocations)
- [ ] CPU: main 5%, workers 40% each (parallelization effective)
- [ ] All 6 latency points instrumented + graphable
- [ ] No deadlocks, contention <5% (lock-free metric)

### Bloqueadores Lançados
Fase 2 desalternado: ID-25, 26, 27, 28, 29 (session flow) aguardam pipeline estável.

---

## Fase 2: Gestão de Sessões + UI Display (Semanas 3-4)

**Objetivo**: Persistência criptografada de sessões + renaming speaker dinâmico via AliasMap + display rich-text.

### Dependências
- ✅ Fase 1 completa (IDs 110-115)
- ✅ Concluído: IDs 07 (SQLite criptografado), 15 (SegmentoTranscricao), 17 (doctor name)
- Requer: Session dialog, UI rich-text, AliasMap persistence

### IDs Críticos

| ID | Nome | Descrição | Prioridade |
|:---|:---|:---|:---|
| **16** | AliasMap SQL Persist | falante_id → display_name criptografado no SQLite, load-on-session-open | CRÍTICA |
| **25** | Sessão: Nova/Continuar | Dialog ao iniciar: "Nova Sessão" / "Continuar" (somente se houver salva) | CRÍTICA |
| **26** | Sessão: Salvar | Segmentos + AliasMap + nome médico + refs áudio criptografados | CRÍTICA |
| **27** | Sessão: Carregar | Decrypt + recarregar editor rich-text + ListaFalantes + AliasMap | CRÍTICA |
| **28** | Display Segmento | `[ddmmyyyy - hh:mm:ss.d - utc+x] - [nome]: texto` (QTextEdit, não plain) | CRÍTICA |
| **29** | ListaFalantes Rename | Duplo clique → editar → atualiza AliasMap → rebind retroativo na tela | CRÍTICA |
| **30** | LIMITE_FALANTES UI | Aviso visual ao atingir 9 pacientes (lógica em ID-10) | Alta |
| **114** | AliasMap LRU Cache | (de Fase 1) Integração com display (eventual consistency resolution) | CRÍTICA |

### Success Criteria
- [ ] Session file encrypted (AES-256-GCM)
- [ ] Rename propagates retroactively to display (≤100ms)
- [ ] Load-on-session-open performance: P95 <500ms for 1000-segment session
- [ ] 9-speaker limit enforced + visual warning on 9th
- [ ] Display format exact: timezone included, speaker name from AliasMap

### Bloqueadores Lançados
Fase 3 desalternado: IDs 21-22 (Wizard) aguardam sessão estável para testar fluxo "primeira sessão".

---

## Fase 3: Wizard + Download de Modelos (Semanas 5-6)

**Objetivo**: Download infrastructure (HTTP/HTTPS/FTP) + curated model catalog + VRAM warnings.

### Dependências
- ✅ Fase 2 completa (IDs 16, 25-30, 114)
- ✅ Concluído: IDs 01 (CMake), 02 (FetchContent deps), 09 (GerenciadorModelos scaffold)
- Requer: GerenciadorDownload, model catalog JSON, dialog stacks

### IDs Críticos

| ID | Nome | Descrição | Prioridade |
|:---|:---|:---|:---|
| **21** | Wizard: Whisper Download | Página: lista modelos (tiny/base/small/large) + campo URL/FTP customizado | CRÍTICA |
| **22** | Wizard: ECAPA-TDNN Download | Página: lista modelos voice fingerprint + campo URL/FTP customizado | CRÍTICA |
| **23** | Wizard: Mic Config | Página: seleção dispositivo + teste áudio ao vivo (hotplug real) | CRÍTICA |
| **24** | Wizard: Model-Not-Found Warning | Aviso ao iniciar se modelo ausente → link para Wizard | Alta |
| **74** | GerenciadorDownload | HTTP/HTTPS/FTP assíncrono, SHA-256 pós-download, retry, cancelamento | Alta |
| **75** | Model Catalog | JSON curado (Whisper oficial + ECAPA-TDNN compatível), URL, SHA-256, tamanho | Alta |
| **77** | VRAM Warning | "Este modelo requer Xgb. Sua GPU tem Ygb. Continuar (CPU/RAM mais lento)?" | Alta |
| **79** | ECAPA-TDNN Missing Warning | QMessageBox antes da 1ª sessão se ECAPA-TDNN não encontrado | Alta |

### Success Criteria
- [ ] Download resumable (partial downloads OK)
- [ ] SHA-256 verification automatic
- [ ] Model catalog updateable manually (JSON in ~/.config/transcritor/)
- [ ] VRAM detection via DetectorGPU accurate
- [ ] Wizard skip-on-demand (checkbox in SetupWizard)
- [ ] Timeout graceful: 30min max per model, user can cancel

### Bloqueadores Lançados
Fase 4 desalternado: IDs 49-72 (UI completa, config panels) aguardam Wizard estável (define model selection UX pattern).

---

## Fase 4: UI Completa + Export (Semanas 7-8)

**Objetivo**: Interface gráfica full + 5 formatos export + settings painéis + temas Light/Dark.

### Dependências
- ✅ Fase 3 completa (IDs 21-24, 74-75, 77-79)
- ✅ Concluído: IDs 17 (doctor name), 20 (wizard show-on-startup)
- Requer: Qt6 Widgets, QSS stylesheets, rich text formatter

### IDs Críticos

| ID | Nome | Descrição | Prioridade |
|:---|:---|:---|:---|
| **49** | PainelConfiguracoes | Abas: Áudio, IA, Modelos, Privacidade, Exportação, Aparência | Alta |
| **50-52** | Config: Sessões, Toggle Wizard, Models | Listar sessões, deletar, reativar wizard, radiobutton modelos | Alta |
| **53** | Config: Seleção Áudio + Teste | Dispositivo + live test | Fácil |
| **54** | JanelaPrincipal | QTextEdit rich, ListaFalantes, PreviewAudio, StatusBar | Alta |
| **55** | Atalhos Teclado | Espaço (pausar), Ctrl+S, Ctrl+P (stealth), F1 (ajuda) | Fácil |
| **56-58** | Export: Markdown, JSON, SRT | 3 formatos (txt já em ID-31) | Alta |
| **62-65** | Toolbar, Menu, Status, Temas | QToolBar ícones, QMenuBar, StatusBar (GPU/modelo/confiança/CPU%), Light/Dark | Alta |
| **66** | Indicador Confiança | Barra ou % por segmento | Média |
| **67** | Animation | Pulse speaker em ListaFalantes | Média |
| **68** | Export PDF | Relatório médico formatado | Média |
| **69** | Stealth Mode | Ctrl+P: QGraphicsBlurEffect, sem destaque Wayland | Média |
| **70-73** | MiniPanel, Help, Assets, Dynamic Icon | Flutuante, F1 Markdown viewer, SVG icons, dia/noite | Baixa |

### Success Criteria
- [ ] Dark/Light theme toggle: instant (no reload)
- [ ] Export: all 5 formats (txt, md, json, srt, pdf)
- [ ] Drag-drop model to change, auto-apply on save
- [ ] StatusBar: GPU backend name, model loaded, confidence, CPU%
- [ ] Zero QSS hardcoded colors (palette-driven)
- [ ] Accessibility: keyboard nav full, tooltips on all buttons

### Bloqueadores Lançados
Fase 5 desalternado: T01-T10 (unit tests, coverage, static analysis) & A01-A10 (audits) cumpram código estabilizado.

---

## Fase 5: Testes + Auditoria QA (Semanas 9-10)

**Objetivo**: Cobertura de testes ≥70%, análise estática/dinâmica limpa, auditoria arquitetural, zero CVEs críticas.

### Dependências
- ✅ Fase 4 completa (UI estável)
- ✅ Concluído: IDs 00-09, 11, 15, 17, 20 (componentes já auditados em sessões anteriores)

### IDs Críticos

#### Testes (T01-T17)
| ID | Nome | Ferramenta | Target |
|:---|:---|:---|:---|
| **T01** | Unit Tests | QtTest + GTest + LCOV | ≥70% coverage, all modules |
| **T02** | Static Analysis | Clang-Tidy bugprone-*, modernize-* + CppCheck | Zero real errors |
| **T03** | Fuzzing Inputs | AFL++ | JSON, sanitizador, parser robusto |
| **T04** | Dynamic Analysis | ASan + UBSan | Zero leaks, zero UB |
| **T05** | Dependency Scan | Trivy | Zero critical CVEs |
| **T06** | API Tests | Hurl + dbus-send | DBus FakeInput, SQLite protocol |
| **T07** | Binary Scan | Radare2 | No hardcoded secrets, symbols clean |
| **T08** | Secrets Check | Gitleaks | Zero secrets in git history |
| **T09** | Network | Nmap | Zero open ports (100% local) |
| **T10** | SQL Injection | Manual audit | All queries prepared statements |
| **T11** | DBus Fuzzing | Custom harness | FakeInput malformed inputs |
| **T12** | CVE Search | Grype | Transitive dependencies safe |
| **T13** | DBus Protocol | Replay capture | KWin/Wayland protocol valid |
| **T14** | Performance Baseline | Custom benchmark | RSS/CPU/GPU/latency metrics |
| **T15** | Property-Based | Hypothesis or Quickcheck | SanitizadorMedico random inputs |
| **T16** | Permissions Audit | chmod check | Files 0600 where encrypted |
| **T17** | Visual Testing | Headless Wayland | Weston screenshots consistent |

#### Auditorias (A01-A10)
| ID | Nome | Escopo |
|:---|:---|:---|
| **A01** | Discovery & Mapping | Classe completa, dependências, camadas Front/Mid/End |
| **A02** | Architecture Audit | Clean Arch, DIP, SRP violations → fixes |
| **A03** | UI/UX & A11y | Contrast, keyboard nav, tooltips |
| **A04** | C++ QA | Rule of Five/Zero, RAII, smart pointers, sem raw owning |
| **A05** | Static + Dynamic | Clang-Tidy full + Valgrind Memcheck report |
| **A06** | Coverage Report | LCOV/Gcovr HTML, ≥70% por módulo |
| **A07** | Dependency Analysis | CA, CE, instabilidade por módulo |
| **A08** | Consistency | .hpp vs .cpp, toda declaração implementada |
| **A09** | Architectural Review | Completa por camada (Front/Mid/End) |
| **A10** | Audit Report | Documento consolidado com todos achados |

### Success Criteria
- [ ] Coverage: ≥70% overall, no module <50%
- [ ] Clang-Tidy: zero warnings (upgrade C++20 modern patterns)
- [ ] ASan/UBSan: clean run on full test suite
- [ ] Valgrind: zero definite leaks, zero possibly-lost >1KB
- [ ] Gitleaks: no secrets found
- [ ] Performance baseline: P99 <5s (capture→display), RSS stable
- [ ] Architecture audit: zero layer violations, DIP 100%

### Deliverables
- LCOV HTML coverage report in `build/coverage/index.html`
- Clang-Tidy JSON report in `build/analysis/clang-tidy.json`
- Valgrind XML in `build/analysis/valgrind.xml`
- Security audit summary in `SECURITY_AUDIT.md`
- Release notes in `CHANGELOG.md` v1.0

---

## Dependency Tree (Grafo Crítico)

```
IDs 00-09, 11 (Foundation) ✅
    ↓
Fase 1: IDs 110-115 (Pipeline Paralela) 🔴
    ↓
Fase 2: IDs 16, 25-30, 114 (Sessions + UI Display) 🔴
    ├── IDs 28-30 (Display, Rename, Limit UI)
    ├── IDs 26-27 (Save/Load Crypt)
    └── ID-114 (AliasMap LRU)
    ↓
Fase 3: IDs 21-24, 74-75, 77-79 (Wizard + Download) 🔴
    ├── IDs 21-23 (Wizard pages)
    ├── IDs 74-75 (Download infra)
    └── IDs 77, 79 (VRAM/Model warnings)
    ↓
Fase 4: IDs 49-72, 31-32, 56-68 (UI + Export) 🔴
    ├── ID-49 (Config main)
    ├── IDs 50-53 (Config abas)
    ├── IDs 54-55 (Main window, shortcuts)
    ├── IDs 56-58, 62-68 (Export + Toolbar/Menu)
    └── IDs 69-73 (Stealth, MiniPanel, Help)
    ↓
Fase 5: IDs T01-T17, A01-A10 (QA + Audit) 🔴
    ├── Unit + Integration Tests
    ├── Static + Dynamic Analysis
    ├── Security Audit
    └── Architecture Audit
```

---

## Latency Targets & Metrics

### P50 (Median)
- Capture → STT: <2s
- STT → Diarization: <3s (async, parallel w/ encrypt)
- Full pipeline (capture → display): <5s

### P95
- Full pipeline: <7s (tail is diarization wait)

### P99 (Target optional <3s)
- Requires GPU + VRAM ≥8GB
- Per-VRAM config in Settings
- Fallback CPU: graceful degrade to P95 <15s

---

## Milestones & Checkpoints

| Marco | Data Alvo | Verificação |
|:---|:---|:---|
| **Fase 1 Complete** | +2 semanas | All 110-115 IDs impl + latency targets met |
| **Fase 2 Complete** | +4 semanas | Sessions persist/load + AliasMap dynamic + display format exact |
| **Fase 3 Complete** | +6 semanas | Wizard flow end-to-end + models download/verify + VRAM warnings accurate |
| **Fase 4 Complete** | +8 semanas | UI polished + 5 export formats + config abas complete + themes toggle |
| **Fase 5 Complete** | +10 semanas | Coverage ≥70% + Clang-Tidy/ASan clean + Security audit passed |
| **v1.0 Release** | +11 semanas | All audits passed, release notes, distribution ready |

---

## Documentação de Suporte

- **Architecture Details**: `ARCHITECTURE.md` — camadas, threading, encryption, AliasMap eventual consistency
- **Technical Learnings**: `../CLAUDE.md` → Aprendizados Técnicos (por ID, acumulado)
- **Contract & Rules**: `CONTRACT.md` — SOLID, clean arch, no raw pointers, Wayland-native
- **Task Tracking**: `../TODO.md` — tabela mestra 135 itens (fonte única de verdade)

---

*Versão: elegant-cooking-hearth (2026-04-04) | Atualizado no post-Sprint 8 | Próximo review: Fase 1 kickoff*
