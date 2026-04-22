# Arquitetura do Sistema - Transcritor Médico

## 🔍 Auditando Esta Arquitetura

Para entender, validar ou questionar a arquitetura deste projeto em profundidade:

```bash
# Use CRust_Agent para análise automática e detalhada
@me: "Audita a arquitetura do Transcritor — procura SOLID violations e layer violations"

# Agent validará:
# ✅ Isolamento de camadas (Frontend → Foundation → Backend)
# ✅ Uso de interfaces (DIP compliance em todos os componentes)
# ✅ SRP em todas as classes (uma responsabilidade por classe)
# ✅ Acoplamento vs coesão (métricas CA/CE/instabilidade)
# ✅ Design patterns aplicados corretamente
# ✅ Violações de camada (upward dependencies, cross-layer imports)
# ✅ Code smells que afetam arquitetura
```

**Documentação do CRust_Agent:**
- Quick Start: `~/.claude/agents/QUICKSTART.md` (30 segundos)
- Exemplos: `~/.claude/agents/EXAMPLES.md` (auditorias reais)
- Testes: `~/.claude/agents/TESTING.md` (validação)

---

## Visão Geral

O **voice-medical-transcriber** segue **Clean Architecture com 4 camadas** bem definidas: isolamento total do domínio (Foundation) via interfaces (Hexagonal Ports & Adapters), garantindo testabilidade e manutenção sem acoplamento.

```
┌─────────────────────────────────────────────────────────────┐
│                    FRONTEND (Qt6 Widgets)                    │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ MainWindow  │  │ ConfigPanel │  │ LiveAudioPreview    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ SpeakerList │  │ MiniPanel   │  │ Help/About Dialogs  │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                        ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│            FOUNDATION (Orchestrator — QObject)               │
│  ┌──────────────────────────────────────────────────────┐   │
│  │  Core Domain: SegmentoTranscricao, AliasMap,         │   │
│  │  Ports: IMotorTranscricao, IMotorDiarizacao,         │   │
│  │         ICriptografia, IRepositorioSessao,           │   │
│  │         IAudioCaptura                                 │   │
│  └──────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
                        ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    MIDDLEWARE (Processamento)                │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ VADProcessor│  │ AudioNorm   │  │ NoiseSupressor (RNN)│  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ CommandProc │  │ MedSanitizer│  │ LGPDAnonimizer      │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ PromptMgr   │  │ DictManager │  │ AliasMapLRUCache    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────────────────────────────────────────────────┐  │
│  │  LatencyTracker: 6 instrumentation points (P50/95/99)   │  │
│  └─────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                        ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    BACKEND (Infraestrutura)                  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │AudioCapture │  │Whisper (CPP)│  │ Diarization (ONNX)  │  │
│  │(QAudioSource)│ │(GPU/CPU)    │  │ (ECAPA-TDNN, GPU)   │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │  FileIO     │  │  ModelMgr   │  │   GerenciadorBanco  │  │
│  │(WAV in-mem) │  │ (download)  │  │   (SQLite WAL)      │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌──────────────────────────────────────────────────────────┐ │
│  │  Encryption: AES-256-GCM per-segment, DEK/KEK per-session │ │
│  └──────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
```

## Princípios SOLID Aplicados

- **SRP (Single Responsibility):** O `ProcessadorComandos` cuida apenas da lógica de voz, enquanto o `InjetorTexto` cuida apenas da escrita no sistema.
- **OCP (Open/Closed):** O sistema de formatadores (`IFormatador`) permite adicionar novos formatos (PDF, SRT, etc.) sem alterar o núcleo da `JanelaPrincipal`.
- **DIP (Dependency Inversion):** O Frontend interage com abstrações de motores de IA, permitindo trocar o backend (ex: CPU para GPU) de forma transparente.

## Camadas e Componentes Recentes

### Frontend (Qt6)
- **JanelaAjuda:** Renderizador de Markdown interno para o `README.md` (F1).
- **Monitor de Hardware:** Timer integrado que monitora CPU (`/proc/stat`) e GPU.
- **Modo Stealth:** Filtro de desfoque neural (`QGraphicsBlurEffect`) para privacidade.

### Middleware (Inteligência)
- **ProcessadorComandos:** Regex engine para comandos estruturais (seções, listas e ações).
- **SupressorRuido:** Integração RNNoise para filtragem de ruído de fundo em tempo real.

### Backend (Motores)
- **MotorWhisper:** Inferência local utilizando `whisper.cpp`.
- **MotorDiarizacao:** Inferência ONNX (ECAPA-TDNN) para identificação biométrica de falantes.

## Fluxo de Dados (Pipelined + Encrypted)

```
Capture Thread (Main Audio Loop):
  Microfone (16kHz PCM)
    → moodycamel::ConcurrentQueue (lock-free MPMC)
    → Preprocess threads (1-2): RNNoise + Normalizador + VAD
    → STT Queue (mutex) 

STT Threads (1-4 conforme GPU VRAM):
  Whisper.cpp (CUDA streams c/ priorities)
    → [Display UNKNOWN imediato]
    → SegmentoTranscricao {ts_ms, falante_id, texto}

Diarization Thread (Async, parallel c/ encryption):
  ECAPA-TDNN ONNX (CPU/GPU)
    → AliasMap LRU Cache (eventual consistency)
    → identificarFalante() → falante_id final
    → [Display speaker name update]

Encryption Thread:
  Per-segment AES-256-GCM (random DEK, PBKDF2 KEK)
    → OPENSSL_cleanse buffers

Database Thread:
  SQLite WAL mode (crash-safe)
    → Persist SegmentoTranscricao + AliasMap

Display Thread (Qt Main):
  Signal from pipeline stages
    → UI update (QTextEdit rich text, ListaFalantes)
    → StatusBar (latency P50/95/99, GPU backend, confidence)

Performance Monitoring (6 instrumentation points):
  capture → STT → diarization → encrypt → DB → display
  Track: P50, P95, P99 latency + memory stability
```

## Threading Model (Concorrência & Sincronização)

### Lock-Free Audio Path
- **moodycamel::ConcurrentQueue**: MPMC (multiple producer, multiple consumer) lock-free bounded queue
  - Capture thread → preprocess threads (async push)
  - Zero mutex contention on hot path
  - Allocation strategy: eager alloc on init, zero allocation per frame

### Synchronized Processing Stages
- **STT Queue (mutex + condition_variable)**
  - Whisper contexts (1-4 threads, dynamic per GPU VRAM)
  - CUDA stream priorities: STT high, diarization normal, encrypt low
  - No model reload mid-session (stateful)

- **Diarization Thread (async deferred)**
  - Parallel with encryption to hide latency
  - Fallback UNKNOWN_SPEAKER if ECAPA-TDNN unavailable
  - P99 <15s for 30-second segment

- **Encryption Thread (per-segment)**
  - AES-256-GCM with per-segment random DEK
  - OPENSSL_cleanse all intermediate buffers
  - Chain: STT → diarization resolved → encrypt → DB

- **Database Thread (SQLite WAL)**
  - Sequential writes preserve consistency
  - Crash recovery via WAL journal
  - Prepared statements prevent SQL injection

### Display Thread (Qt Main)
- **Signals from pipeline stages** (thread-safe via Q_DECLARE_METATYPE + qRegisterMetaType)
- **No blocking calls** on main thread
- **Rich-text updates** from Foundation → MainWindow

### Configuration
- **Preprocess threads**: Fixed 2 (RNNoise + normalization are CPU-light)
- **STT threads**: Dynamic 1-4 based on GPU VRAM available
  - Tiny/Base: 2 threads
  - Small: 3 threads
  - Large: 4 threads (requires ≥8GB VRAM)
- **Fallback**: CPU mode uses 1 STT thread, P99 <15s

---

## Segurança & Criptografia

### Per-Segment Encryption (AES-256-GCM)
```
For each SegmentoTranscricao:
  1. Generate random DEK: RAND_bytes(32) → base64
  2. Encrypt segment audio: AES-256-GCM(plaintext, DEK, IV)
     - IV = RAND_bytes(16) per file
     - Tag T = MSBt(GCTRk(J0, GHASHh(4,C))) (authentication)
  3. Store: (IV || Tag || Ciphertext) in SQLite
  4. OPENSSL_cleanse(plaintext, DEK) after encryption
```

### Key Derivation (PBKDF2-HMAC-SHA256)
```
Master Password (user input)
  → PBKDF2-HMAC-SHA256(100K iterations)
  → KEK (Key Encryption Key, 32 bytes)
  → Encrypt DEK per session: AES-256-GCM(DEK, KEK)
  → Store encrypted DEK in SQLite
  
No DEK ever written in plaintext to disk.
```

### Database Protection
- **SQLite WAL mode** (Write-Ahead Logging)
  - Crash-safe: recoverable from journal
  - Zero data loss on power failure
- **Encrypted connection string** via PBKDF2 KEK
- **Prepared statements** (100% query coverage)
- **File permissions**: 0600 (owner read/write only)

### Audio File Storage
- **In-memory processing**: Capture → buffer → Whisper (never disk in plaintext)
- **Encrypted export**: Export formats (TXT/PDF/JSON) include option to encrypt output
- **LGPD compliance**: Expunge data on user request via secure wipe (overwrite 3x before delete)

### Credential Security
- **Doctor name embedding**: Stored encrypted in SQLite (DoctorLock feature)
- **Password caching**: Never cached on disk; stored only in memory (via QSettings masked)
- **Session isolation**: Each session uses unique DEK, KEK derived from password + session salt

---

## Considerações Wayland (Fedora 43)
O sistema utiliza `org.kde.KWin.FakeInput` via DBus para garantir que a injeção de texto funcione nativamente no Wayland, evitando dependências obsoletas do X11.
