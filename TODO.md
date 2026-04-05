# TODO — Sumário Operacional (Referência Rápida)

**Para tabela mestra completa com 126 itens, ver `CLAUDE.md`**

---

## 📊 Status Geral

- ✅ **28 prontas** (~22%): IDs 00-17, 19-20, 26, 90 + outros (ver CLAUDE.md para lista completa)
- ❌ **~100 por fazer** (~79%): IDs restantes + T01-T17, A01-A10

---

## 🔴 EXTREMAMENTE CRÍTICO

| ID | Descrição | Status |
|:---|:---|:---|
| **90** | `IDerivadorChave` (port) + `DerivadorArgon2id` (adapter) — extrair KDF de `GerenciadorBanco`, corrigir SHA-256→HKDF em `Criptografia`, renomear `pbkdf2_salt`→`kdf_salt`. Mandato em `CONTRACT.md §8.3` | ✅ |

---

## 🚨 Próximos 10 Críticos (Bloqueadores)

| ID | Descrição | Bloqueador? | Libera |
|:---|:---|:---|:---|
| **110** | GPU Context Pool (moodycamel MPMC queue) | Sim | ID-111 |
| **111** | STT Multi-Threading (4 contextos Whisper dinâmicos) | Sim | ID-112 |
| **112** | Diarization Async (thread separada, paralelo c/ encrypt) | Sim | ID-114 |
| **114** | AliasMap LRU Cache Integration (20-slot, event-driven invalidation) | Sim | ID-26,27,28,29 |
| **21** | Wizard: Whisper download (tiny/base/small/large + URL/FTP) | Sim | Session ready |
| **22** | Wizard: ECAPA-TDNN download | Sim | Session ready |
| **25** | Sessão: Nova/Continuar dialog | Sim | ID-26,27 |
| **26** | Sessão: Salvar (segmentos + AliasMap + refs áudio) | Sim | UI display |
| **27** | Sessão: Carregar (decrypt + recarregar editor) | Sim | UI display |

---

## ✅ Itens Concluídos (Auditados)

| ID | Descrição |
|:---|:---|
| **00** | Interfaces (ports): IMotorTranscricao, IMotorDiarizacao, ICriptografia, IRepositorioSessao, IAudioCaptura |
| **01** | CMake config: Fedora 43, Qt6, Ninja, Qt6WaylandClient |
| **02** | FetchContent: whisper.cpp v1.7.2, ONNX Runtime, FFTW3, RNNoise |
| **03** | Build reproduzível: RPATH ($ORIGIN), zero warnings, glslc |
| **04** | GPU runtime: GGML_VULKAN=ON, DetectorGPU vendor detection (NVIDIA/AMD/Intel) |
| **05** | AES-256-GCM com seed aleatória por sessão — SecureBuffer + RAND_bytes |
| **06** | Áudios criptografados com seed aleatória por arquivo — salvarAudioCriptografado |
| **07** | SQLite criptografado: PBKDF2 KEK/DEK, WAL mode, IRepositorioSessao |
| **08** | MotorWhisper: wrapper whisper.cpp + GPU + multi-modelo |
| **09** | GerenciadorModelos: download assíncrono + SHA-256 |
| **11** | CapturadorAudio: QAudioSource, hotplug real, lista dispositivos |
| **15** | SegmentoTranscricao: data model {ts_ms, falante_id, texto, confianca} |
| **16** | AliasMap SQL persist (falante_id → display_name criptografado) — 10 testes (4 ATDD + 6 TDD) |
| **17** | Nome do médico via QSettings + DoctorLock |
| **20** | SetupWizard: "mostrar ao iniciar" com checkbox padrão |
| **90** | IDerivadorChave (port) + DerivadorArgon2id (adapter) + HKDF-SHA256 + kdf_salt migration |

---

## 📌 Notas de Contexto

- **ID-10 (MotorDiarizacao)**: Implementação 100% completa (27 testes ✅). Bloqueador crítico para diarização.
- **ID-30 (LIMITE_FALANTES=9)**: Lógica implantada em ID-10. Falta aviso visual (UI).
- **IDs 110-115**: Design paralelo pipeline (GPU context pooling, STT multi-threading, async diarization, AliasMap LRU, performance monitoring, integration wiring). Fase 1 depend block.
- **IDs 116-117**: Issues do ISSUES.md incorporadas (QSS Resource Paths, Microphone validation).

---

*Atualizado: 2026-04-05 | Fonte de Verdade: CLAUDE.md (126 itens) | Contrato de segurança: CONTRACT.md §8.3*
