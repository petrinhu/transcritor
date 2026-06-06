# Nota de Compliance de Licenças — Transcritor Médico

> **Disclaimer:** orientação técnica de compliance para subsidiar a revisão por
> advogado/DPO. **Não é aconselhamento jurídico vinculante.** Decisão final =
> líder do projeto (CLO/CTO) + jurídico. Documentos-fonte: `LICENSE.md`,
> `NOTICE`, `THIRD_PARTY_LICENSES.md`.
>
> Data: 2026-06-06 · Contexto: F5 do projeto de diarização (ID-288).

## TL;DR

- Licença do produto: **PolyForm Noncommercial 1.0.0** (source-available,
  **não-comercial**, **não é GPL nem GPL-compatível**).
- **2 conflitos copyleft GPL CRÍTICOS** que bloqueiam a distribuição do binário:
  1. **FFTW3/FFTW3F** (GPL-2.0-or-later, sem exceção de linkagem) — o central.
  2. **FFmpeg** na build RPM Fusion atual está **GPL-enabled** (puxa x264/x265/
     xvidcore GPL).
- Demais dependências (whisper.cpp MIT, ONNX Runtime MIT, OpenSSL Apache,
  QtKeychain BSD, moodycamel BSD, RNNoise BSD, Qt LGPL) são compatíveis —
  Qt exige cumprir as obrigações LGPL (linkagem dinâmica + aviso + fonte).
- Modelos de runtime (CAM++ Apache, pyannote MIT, Silero MIT, Whisper ggml MIT,
  Vosk Apache) são compatíveis e atribuídos no `NOTICE`.

## Por que GPL é incompatível com PolyForm Noncommercial

A GPL é copyleft "forte": qualquer obra combinada que linke código GPL e seja
**distribuída** deve, ela mesma, ser licenciada sob a GPL e ter o código-fonte
disponível para redistribuição (inclusive comercial por terceiros). A PolyForm
Noncommercial:
- proíbe uso comercial (cláusula "Commercial Purposes"), o que **contradiz** a
  liberdade de redistribuição comercial que a GPL garante a quem recebe a obra;
- não concede as liberdades GPL.

Logo, **um único arquivo que linke FFTW (GPL) já contamina** o binário
distribuído. O problema é de **distribuição**, não de uso interno: compilar e
rodar localmente não viola; **entregar o binário a terceiros viola** (binário
avulso, pacote RPM/TGZ do CPack, instalador — gratuito ou não, comercial ou não).

**Defesas que NÃO funcionam aqui (analisadas e descartadas):**
- *Exceção de biblioteca de sistema (GPLv2 §3):* dispensa o distribuidor de uma
  obra **GPL** de incluir o fonte de componentes do SO (compilador, kernel, etc.).
  Ela **não** autoriza linkar GPL num produto **não-GPL** — é sobre *qual fonte
  acompanha uma obra GPL*, não sobre tornar GPL-compatível uma licença que não é.
  Não socorre o caso.
- *Linkagem dinâmica / "mera agregação":* FFTW e FFmpeg são linkados
  dinamicamente (`.so` do sistema). A posição da FSF é que linkar GPL — estática
  ou dinamicamente — forma obra derivada. A FFTW **não tem** exceção de linkagem
  (ao contrário da LGPL). "Mera agregação" descreve obras independentes no mesmo
  meio; um featurizer que chama `fftwf_*` NÃO é agregação, é uso funcional.
  Não socorre o caso.
- *Uso comercial vedado pela PolyForm:* não ajuda — a GPL é violada
  independentemente de o produto ser comercial; e a própria proibição comercial é
  uma restrição que a GPL não admite impor a quem recebe a obra combinada.

## Achado 1 — FFTW3/FFTW3F (CRÍTICO)

- `CMakeLists.txt:78-79` (`pkg_check_modules FFTW3/FFTW3F REQUIRED`) → linkado
  PUBLIC em `transcritor_core` (linhas 453-454) → vai em todo o produto.
- Uso real (4 arquivos shipped): `gerenciador_embeddings.cpp` (featurizer fbank),
  `segmentador_pyannote.cpp` (STFT), `motor_faster_whisper.cpp`, `preview_audio.cpp`.
- FFTW é GPL-2.0-or-later **sem exceção de linkagem**; licença comercial paga
  existe (`fftw@fftw.org`).

### Opções (decisão do líder — não implementar)
- **A1 (recomendada):** trocar FFTW por FFT permissiva — **pffft**/**kissfft**/
  **pocketfft** (BSD), ou reusar o **KissFFT já embutido no whisper.cpp/ggml**
  (zero dependência nova). Uso é um r2c real→complexo de tamanho fixo (n_fft=512);
  migração de ~4 call sites. Esforço médio, custo recorrente zero.
- **A2:** comprar licença comercial FFTW. Custo; mantém o código.
- **A3:** relicenciar o produto sob GPL. Indesejável p/ produto médico
  proprietário (obrigaria abrir código e permitir redistribuição comercial).

## Achado 2 — FFmpeg GPL-enabled na build atual

- `libavcodec.pc` do ambiente (RPM Fusion, v62.x) tem em `Libs.private`:
  `-lx264 -lx265 -lxvidcore` → codecs **GPL** → build `--enable-gpl` → cadeia GPL.
- O FFmpeg *core* é LGPL-2.1+ por padrão; o problema é a **build de distro**.

### Opções (decisão do líder — não implementar)
- **F1 (recomendada):** usar build **LGPL** do FFmpeg (Fedora `ffmpeg-free`/
  `libavcodec-free`, sem `--enable-gpl`) + **linkagem dinâmica** + cumprir
  obrigações LGPL. Validar que os codecs de **decode de áudio** usados pelo app
  ainda estão presentes (o app só decodifica áudio comum).
- **F2:** substituir FFmpeg por libsndfile (LGPL) / dr_libs (domínio público) /
  minimp3 se o uso for só decode de áudio.

## Recomendação consolidada (não-vinculante)

**A1 + F1** (ou **A1 + F2**): elimina ambas as cadeias GPL, mantém o produto
não-GPL, sem custo recorrente. Registrar a escolha como **ADR** (próximo número
livre, ex.: ADR-0006) e abrir IDs no `TODO.md`. **Até a remediação, o binário
NÃO deve ser distribuído.**

## Pendências de atribuição a validar com jurídico

- Texto NOTICE exato exigido pelo card do **CAM++ advanced** (3D-Speaker) e a
  **citação** do **pyannote/segmentation-3.0**.
- Política para **WeSpeaker (CC-BY-4.0)**: não foi escolhido; se um dia for
  oferecido para download, a atribuição CC-BY (incl. indicação de modificações)
  passa a ser obrigatória.
- Limpar referência legada ao **speechbrain ECAPA** (`gerenciador_modelos.cpp:94`)
  quando o caminho `"ecapa"` for deprecado (ADR-0005).
- Confirmar **linkagem dinâmica do Qt** no pacote CPack final (obrigação LGPL).

## Revisão do CLO (General Counsel) — 2026-06-06

Esta nota e os arquivos `NOTICE` / `THIRD_PARTY_LICENSES.md` foram revisados em
nível de General Counsel (Cláudio/CLO). Os dois achados GPL (FFTW e FFmpeg
GPL-enabled) estão **juridicamente corretos** e **mantidos**. Foram acrescentadas:
(a) a análise das defesas que NÃO socorrem o caso (exceção de sistema GPLv2 §3;
linkagem dinâmica/mera agregação; uso não-comercial); (b) o gatilho exato do
copyleft (distribuição a terceiros, não build/uso local); (c) implicação
contratual + LGPD do gate do pyannote. Veredito de **DISTRIBUIÇÃO: No-Go** até
remediar A1 e F1/F2; **DESENVOLVIMENTO: Go** (uso/build local não viola).
Recomendação de remediação como GC: **A1 (reusar KissFFT do ggml) + F1
(ffmpeg-free LGPL)**. Registrar via **ADR-0006**.

> Orientação técnica de compliance para alinhamento com advogado externo. **Não
> constitui aconselhamento jurídico vinculante.** As decisões de remediação,
> escolha de licença do produto e go/no-go de distribuição são do líder do
> projeto (petrus).

## Referências

- FFTW license (GPLv2-or-later, sem exceção de linkagem): https://www.fftw.org/doc/License-and-Copyright.html
- FFmpeg legal: https://www.ffmpeg.org/legal.html
- GPL-2.0 (inc. §3 system library exception): https://www.gnu.org/licenses/old-licenses/gpl-2.0.html
- FSF GPL-FAQ (linkagem dinâmica forma obra derivada): https://www.gnu.org/licenses/gpl-faq.html#GPLStaticVsDynamic
- LGPL-3.0 (Qt): https://www.gnu.org/licenses/lgpl-3.0.html
- Apache-2.0: https://www.apache.org/licenses/LICENSE-2.0
- PolyForm Noncommercial 1.0.0: https://polyformproject.org/licenses/noncommercial/1.0.0
- moodycamel ConcurrentQueue (dual BSD-2 / Boost-1.0): https://github.com/cameron314/concurrentqueue/blob/master/LICENSE.md
- pyannote/segmentation-3.0 (MIT, gated): https://huggingface.co/pyannote/segmentation-3.0
