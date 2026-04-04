# TODO — Transcritor Médico

Itens ordenados por prioridade. Ver tabela completa em `CLAUDE.md`.

## ✅ Concluídos

| ID | Descrição |
|:---|:---|
| 00 | Interfaces (ports): IMotorTranscricao, IMotorDiarizacao, ICriptografia, IRepositorioSessao, IAudioCaptura |
| 01 | CMake config: Fedora 43, Qt6, Ninja, Qt6WaylandClient |
| 02 | FetchContent: whisper.cpp v1.7.2, ONNX Runtime, FFTW3, RNNoise |
| 03 | Build reproduzível: RPATH ($ORIGIN), zero warnings, glslc |
| 04 | GPU runtime: GGML_VULKAN=ON, DetectorGPU vendor NVIDIA/AMD/Intel |
| 05 | AES-256-GCM com seed aleatória por sessão — SecureBuffer + RAND_bytes |
| 06 | Áudios criptografados com seed aleatória por arquivo — salvarAudioCriptografado |
| 07 | SQLite criptografado: PBKDF2 KEK/DEK, WAL mode, IRepositorioSessao |
| 17 | Nome do médico configurável via QSettings + DoctorLock |
| 20 | SetupWizard: lógica "mostrar ao iniciar" com checkbox padrão ✅ |

---

## ❌ Próximos (CRÍTICA)

| ID | Grupo | Descrição |
|:---|:---|:---|
| 08 | BACKEND | MotorWhisper: wrapper whisper.cpp + GPU + multi-modelo |
| 07 | DATABASE | SQLite criptografado: PBKDF2 KEK/DEK, WAL mode, audit log |
| 08 | BACKEND | MotorWhisper: wrapper whisper.cpp + GPU + multi-modelo |
| 09 | BACKEND | GerenciadorModelos: download assíncrono + SHA-256 |
| 10 | BACKEND | MotorDiarizacao: ECAPA-TDNN via ONNX + identificarFalante() |
| 11 | AUDIO | CapturadorAudio: QAudioSource, hotplug, low-latency |
| 12 | AUDIO | ProcessadorVAD: RMS + hangover + sensibilidade configurável |
| 13 | AUDIO | Buffer circular 3s zero-copy para Whisper Large |
| 14 | AUDIO | SupressorRuido: RNNoise integration |
| 15 | DATAMODEL | SegmentoTranscricao {ts_ms, falante_id, texto} |
| 16 | DATAMODEL | AliasMap<falante_id → display_name> persistido no SQLite |
| 18 | DATAMODEL | DoctorLock: captura 5s + embedding + nome → persiste criptografado |
| 19 | DATAMODEL | DoctorLock → Foundation → MotorDiarizacao::registrarMedico() conectado |
| 21 | WIZARD | SetupWizard: página download Whisper (tiny/base/small/large + URL/FTP) |
| 22 | WIZARD | SetupWizard: página download ECAPA-TDNN |
| 23 | WIZARD | SetupWizard: configuração de microfone + teste de áudio |
| 24 | WIZARD | Aviso ao iniciar se modelo não encontrado → link para Wizard |
| 25 | SESSÃO | Diálogo ao iniciar: "Nova Sessão" / "Continuar sessão anterior" |
| 26 | SESSÃO | Salvar sessão: segmentos + AliasMap + refs áudio criptografados |
| 27 | SESSÃO | Carregar sessão: descriptografar + recarregar UI |
| 28 | DIARIZAÇÃO | Display: `[ddmmyyyy - hh:mm:ss.d - utc+x] - [nome]: texto` |
| 29 | DIARIZAÇÃO | ListaFalantes: rename + AliasMap + rebind retroativo |
| 30 | DIARIZAÇÃO | Limite 5 falantes além do médico |
| 31 | EXPORT | Export .txt |
| 32 | EXPORT | Clipboard export |

## ❌ Alta Prioridade

| ID | Grupo | Descrição |
|:---|:---|:---|
| 33 | BACKEND | ModelChecksum: SHA-256 integridade |
| 34 | BACKEND | GerenciadorBanco: SQLite schema v1, prepared statements |
| 40 | MIDDLEWARE | InjetorTexto: DBus KWin FakeInput, Wayland nativo |
| 41 | MIDDLEWARE | DetectorGPU: Vulkan enumeration |
| 45 | SEGURANÇA | Auto-save incremental criptografado (30s, mínimo 10s) |
| 46 | SEGURANÇA | Dirty session flag + N sessões de recuperação |
| 54 | UI | JanelaPrincipal: QTextEdit rich text, ListaFalantes, StatusBar |
| 74 | BACKEND | GerenciadorDownload: HTTP/HTTPS/FTP assíncrono + SHA-256 + retry |
| 76 | SEGURANÇA | Crash recovery dialog |
| 77 | WIZARD | Aviso VRAM insuficiente ao selecionar modelo Whisper → diálogo confirmar CPU/RAM fallback |
| 78 | UI | Aviso de senha incorreta → QMessageBox::warning + até 3 tentativas, depois encerra app |

---

*Atualizado em: 2026-04-03 — IDs 05, 06 e 17 concluídos.*
