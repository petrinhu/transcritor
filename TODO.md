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
| 08 | MotorWhisper: wrapper whisper.cpp + GPU + multi-modelo + fix static prompt |
| 09 | GerenciadorModelos: download assíncrono + SHA-256 + fix sinal validacaoIniciada |
| 11 | CapturadorAudio: QAudioSource, hotplug real via QMediaDevices, lista dispositivos |
| 17 | Nome do médico configurável via QSettings + DoctorLock |
| 20 | SetupWizard: lógica "mostrar ao iniciar" com checkbox padrão ✅ |

---

## ❌ Próximos (CRÍTICA)

| ID | Grupo | Descrição |
|:---|:---|:---|
| ~~09~~ | ~~BACKEND~~ | ~~GerenciadorModelos: download assíncrono + SHA-256~~ ✅ |
| ~~10~~ | ~~BACKEND~~ | ~~MotorDiarizacao: ECAPA-TDNN via ONNX + identificarFalante()~~ ✅ |
| 11 | AUDIO | ~~CapturadorAudio: QAudioSource, hotplug, low-latency~~ ✅ |
| 12 | AUDIO | ProcessadorVAD: RMS + hangover + sensibilidade configurável |
| 13 | AUDIO | Buffer circular 3s zero-copy para Whisper Large |
| 14 | AUDIO | SupressorRuido: RNNoise integration |
| ~~15~~ | ~~DATAMODEL~~ | ~~SegmentoTranscricao {ts_ms, falante_id, texto}~~ ✅ |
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
| 30 | DIARIZAÇÃO | Limite 9 falantes além do médico |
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
| 79 | UX | Aviso ao iniciar se ECAPA-TDNN não encontrado → QMessageBox::warning + botão "Abrir Wizard" |
| 80 | UX | Alerta de dispositivo de áudio desconectado durante gravação → opções reconectar ou encerrar |
| 81 | UX | Indicador de estado do VAD na StatusBar (Silêncio / Voz detectada / Sem sinal) |
| 82 | UX | Diferenciar erro "Senha incorreta" vs. "Banco corrompido" com mensagens distintas |
| 83 | UX | Diálogo de falha no export com mensagem do SO (permissão / disco cheio) |
| 84 | UX | Aviso de SHA-256 inválido após download → Re-download ou Cancelar |
| 85 | UX | Indicador permanente de CPU fallback na StatusBar quando GPU indisponível |
| 86 | UX | Alerta na StatusBar se auto-save falhar (persiste até próximo save bem-sucedido) |
| 87 | UX | Toast breve "Sessão salva às HH:MM" após Ctrl+S bem-sucedido |
| 88 | UX | Aviso antes da primeira sessão se médico não configurado → abrir DoctorLock ou continuar |
| 89 | LGPD | Aviso LGPD ao copiar para clipboard: checkbox "Não mostrar novamente" + opção nas Config |

---

*Atualizado em: 2026-04-04 — ID-10 (MotorDiarizacao) + ID-15 (SegmentoTranscricao) concluídos. Bloqueadores liberados: ID-18, 19, 22.*
