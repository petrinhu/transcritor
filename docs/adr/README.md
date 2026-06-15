# Architecture Decision Records (ADR)

Registros de decisões arquiteturais do transcritor, no formato [MADR](https://adr.github.io/madr/) conciso.

Convenção de nome: `NNNN-titulo-kebab.md` (numeração sequencial de 4 dígitos).
Status possíveis: `Proposto`, `Aceito`, `Substituído por ADR-XXXX`, `Obsoleto`.

## Índice

- [ADR-0001](0001-portas-runtime-qobject-vs-interfaces-puras.md) — Portas de runtime QObject (com sinais) vs. interfaces puras ISP.
- [ADR-0002](0002-chave-mestra-no-keystore-do-so.md) — Chave-mestra do banco no keystore do SO (Secret Service/KWallet via QtKeychain), não em QSettings.
- [ADR-0003](0003-error-handling-std-expected-portas-falíveis.md) — Portas falíveis retornam `std::expected<T, ErroX>` (enum por domínio: ErroDb/ErroCripto/ErroModelo), não `bool` opaco.
- [ADR-0004](0004-iaudioframe.md) — `IAudioFrame` (PCM em `SecureVec<float>` + sampleRate/canais) como tipo de quadro de áudio das portas STT/diarização, no lugar de `std::vector<float>` cru.
- [ADR-0005](0005-arquitetura-diarizacao.md) — Arquitetura de diarização real: segmentação `SegmentadorPyannote` (pyannote/segmentation-3.0 → ONNX, C++ puro) + embedding CAM++ advanced (Apache, EER 0,50%, `dim=512`) com featurizer fbank Kaldi validado por gabarito (`cos_sim > 0.9999`) + classificação greedy com âncora DoctorLock. ECAPA legado `[[deprecated]]`; seleção de motor em runtime via QSettings; zero-Python verificado por `ldd`; máximo de falantes 1..9 (default 2).
- [ADR-0006](0006-remediacao-cadeias-copyleft-gpl.md) — Remediação das cadeias copyleft GPL: A1 (FFTW→pocketfft, BSD, feito) e F1 (distribuir só contra FFmpeg LGPL `ffmpeg-free` + linkagem dinâmica + guarda `check_no_gpl_libs.sh`). Não troca o decodificador de áudio (libav é LGPL).
