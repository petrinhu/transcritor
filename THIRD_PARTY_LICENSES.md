# Licenças de Terceiros — Transcritor Médico

> **Licença do produto:** GNU Affero General Public License v3.0
> (AGPL-3.0-or-later — ver `LICENSE.md`). Copyleft FORTE, com cláusula de rede
> (§13). Uso comercial permitido sob os deveres copyleft.
> Copyright 2026 Dr. Petrus Silva Costa.
>
> **Disclaimer:** Este documento é **orientação técnica de compliance** preparada
> para subsidiar a revisão por advogado/DPO. **Não constitui aconselhamento
> jurídico vinculante.** A decisão final sobre remediação dos achados de licença é
> do líder do projeto (CLO/CTO) com o jurídico responsável. Jurisdição-base do
> produto: Brasil (LGPD); a análise de licenças OSS é internacional (direito
> autoral / contrato de licença).

---

## ✅ ACHADO HISTÓRICO DE COMPLIANCE — cadeias copyleft GPL (reenquadrado pós-AGPL-3.0)

**Severidade ATUAL: BAIXA (deveres LGPL a cumprir, sem incompatibilidade de licença do projeto).**

> **NOTA DE ATUALIZAÇÃO (migração AGPL-3.0):** este bloco foi originalmente
> redigido quando a licença do produto era **PolyForm Noncommercial 1.0.0**
> (source-available, não-comercial, **não-GPL e não-GPL-compatível**), e a
> presença de qualquer lib GPL no binário era um **conflito CRÍTICO de licença**.
> Com a **migração para AGPL-3.0** (copyleft forte, **GPL-compatível** pela FSF —
> compatível com GPL-3.0 e GPL-2.0-or-later), **esse conflito de licença do
> projeto deixou de existir**: o produto agora PODE conter código GPL sem violar
> a própria licença. O registro histórico é mantido abaixo por rastreabilidade;
> a análise técnica das libs permanece válida e a remediação A1+F1 continua em
> vigor, agora por motivos de **dever LGPL** (substituibilidade do Qt6/FFmpeg-core),
> não de incompatibilidade.

Sob a licença anterior (PolyForm Noncommercial), distribuir um binário que linka
código GPL era violação da GPL. **Isso não se aplica mais sob AGPL-3.0** — a
AGPL-3.0 é uma das licenças de destino compatíveis da GPL. A migração resolve a
raiz do achado crítico original.

**O que permanece válido e por quê (deveres LGPL, não licença do projeto):** o
Qt6 (LGPL-3.0) e o FFmpeg-core (LGPL-2.1+) impõem deveres de **substituibilidade
das libs** (linkagem dinâmica + permitir relink/troca) + aviso + fonte. A build
**RPM Fusion `--enable-gpl`** arrasta **x264/x265/xvidcore** (encoders de VÍDEO
que o app NÃO usa — só decodificamos áudio), transformando o libav LGPL em GPL e
puxando para a distribuição encoders que não queremos shipar. Por isso o
**release** continua sendo construído em ambiente limpo contra
`ffmpeg-free`/`libavcodec-free` (LGPL) com a guarda `scripts/check_no_gpl_libs.sh`
bloqueando x264/x265/xvidcore e libav* da RPM Fusion. **A guarda anti-GPL no
empacotamento permanece útil** — protege os deveres LGPL, não a licença do
projeto.

**Quando dispara (gatilho do copyleft):** a obrigação de disponibilizar fonte
é acionada pela **distribuição** da obra a terceiros (binário avulso, pacote
RPM/TGZ do CPack, instalador, imagem) e, sob AGPL-3.0 §13, também pela
**disponibilização do programa modificado a usuários através de uma rede**. NÃO é
acionada pelo *build* nem pelo *uso local* do próprio desenvolvedor. (Sobre §13 e
o modelo desktop-offline deste produto, ver nota na seção de pendências.)

Foram encontradas **duas** cadeias GPL no produto distribuído. **O Achado 1
(FFTW) foi RESOLVIDO** (A1/ADR-0006); o **Achado 2 (FFmpeg) está MITIGADO**
(F1/ADR-0006): documentado em ADR-0006 + guarda de empacotamento
`scripts/check_no_gpl_libs.sh`. Dev/uso local usa a build RPM Fusion; o
**release** é construído em ambiente limpo contra `ffmpeg-free`/`libavcodec-free`
(LGPL) e a guarda `ldd` bloqueia x264/x265/xvidcore e libav* da RPM Fusion.

### Achado 1 — FFTW3 / FFTW3F (GPL-2.0-or-later) — ✅ RESOLVIDO (A1/ADR-0006)

- **Status:** RESOLVIDO. A FFTW3/FFTW3F foi **removida** e substituída por
  **pocketfft** (BSD-3-Clause, header-only, engine de FFT do numpy/scipy),
  vendorada em `third_party/pocketfft/pocketfft_hdronly.h` e encapsulada em
  `include/utils/fft_real.hpp` (`utils::FftReal<T>`, r2c).
- **O que mudou:**
  - `CMakeLists.txt`: removidos `pkg_check_modules(FFTW3/FFTW3F ...)` e os links
    `PkgConfig::FFTW3`/`PkgConfig::FFTW3F`; adicionado include dir do pocketfft.
  - `tests/CMakeLists.txt`: removido o link `PkgConfig::FFTW3F` do
    `tests_segmentador_pyannote`; adicionado include dir do pocketfft.
- **Onde era usado (4 arquivos, todos migrados para `utils::FftReal`):**
  - `src/middleware/gerenciador_embeddings.cpp` — featurizer fbank (F3).
  - `src/backend/segmentador_pyannote.cpp` — STFT da segmentação.
  - `src/backend/motor_faster_whisper.cpp` — mel spectrogram Whisper.
  - `src/frontend/preview_audio.cpp` — espectrograma do preview (double).
- **Corretude preservada:** o gate de paridade do featurizer
  (`tests_embeddings_fbank`) permanece verde com **cos_sim = 0.99999999997**
  (≈ 1; bem acima do limiar travado de 0.9999) contra o gabarito kaldi-native-fbank.
  Semântica idêntica à FFTW: r2c não-normalizada (fct=1), entrada preservada
  (equivalente a `FFTW_PRESERVE_INPUT`).
- **Verificação:** `grep -rn fftwf_ src include` = 0 ; `grep -i fftw CMakeLists.txt`
  = só comentário; nenhuma linkagem contra a FFTW no binário.

### Achado 2 — FFmpeg GPL-enabled na build atual — ✅ MITIGADO (F1/ADR-0006)

- **O quê:** `pkg_check_modules` puxa `libavcodec/libavformat/libavutil/libswresample`.
- **Detalhe descoberto:** o `libavcodec.pc` instalado no ambiente
  (`/usr/lib64/pkgconfig/libavcodec.pc`, versão 62.28.101 — build **RPM Fusion**)
  declara em `Libs.private`: `-lx264 -lx265 -lxvidcore`. **x264, x265 e xvidcore
  são GPL.** Logo, esta build do FFmpeg foi compilada com `--enable-gpl` e a
  cadeia inteira vira **GPL-2.0-or-later**, não LGPL-2.1.
- **Risco:** mesma natureza do Achado 1. Mesmo que o código do app só use a API
  LGPL do FFmpeg, distribuir o binário ligado contra a build GPL-enabled arrasta
  a GPL. (O FFmpeg *core* é LGPL-2.1+ por padrão — o problema é a **build de
  distro** escolhida.)
- **Verdade técnica:** as libs do libav (`libavformat/libavcodec/libavutil/
  libswresample`) **são LGPL** — usá-las é OK. O app só **decodifica áudio**
  (`src/backend/leitor_escritor_arquivos.cpp`, via `avcodec_find_decoder`/
  `avcodec_receive_frame` — sem nenhum encode). x264/x265/xvid são encoders de
  **vídeo** que o app **não usa**; vêm apenas como dependência transitiva da
  build RPM Fusion `--enable-gpl`. Há **duas portas** do FFmpeg GPL no binário:
  (a) o nosso link direto a libav; (b) o plugin `libffmpegmediaplugin.so` do Qt
  Multimedia.
- **Status:** **MITIGADO** (F1/ADR-0006). NÃO trocamos o decodificador (libav é
  LGPL e cobre os formatos comprimidos mp3/m4a/ogg — trocar por libsndfile/
  dr_libs perderia formatos e é desnecessário). A mitigação é de **ambiente de
  distribuição**:
  - **Documentado em ADR-0006** (`docs/adr/0006-remediacao-cadeias-copyleft-gpl.md`).
  - **Guarda de empacotamento** `scripts/check_no_gpl_libs.sh`: roda `ldd` no
    binário **e** nos plugins de multimedia do Qt e **falha (exit 1)** se achar
    `libx264`/`libx265`/`libxvidcore` ou um `libavcodec` resolvido de
    `/usr/lib64/ffmpeg/` (caminho RPM Fusion). É **guarda de RELEASE**, não roda
    no build/PR de dev.
  - **Release** construído em **ambiente limpo** (sem RPM Fusion) contra a build
    **LGPL** `ffmpeg-free`/`libavcodec-free` (sem `--enable-gpl`), com **linkagem
    dinâmica** (dever LGPL). Tanto o link direto quanto o plugin Qt resolvem para
    libs LGPL.
  - **CPack** (`CMakeLists.txt`): `CPACK_RPM_PACKAGE_REQUIRES` exige
    `libavcodec-free`/`ffmpeg-free` como dependência de runtime.
  - **Dev local** segue como está (RPM Fusion) — **legal** (uso/build local não
    distribui; o copyleft só dispara na entrega a terceiros).

### Opções de remediação (NÃO implementar — decisão do líder + jurídico)

| # | Opção | Esforço | Trade-off |
|---|---|---|---|
| **A1** | **Trocar FFTW por FFT permissiva** (pffft BSD, kissfft BSD, pocketfft BSD, ou o KissFFT que **já vem dentro do whisper.cpp/ggml**). Atinge os 4 arquivos com `fftwf_*`. | Médio (reimplementar ~4 call sites de `fftwf_plan_dft_r2c_1d`/`execute`; r2c de tamanho fixo n_fft=512). | Remove a dependência GPL com custo de engenharia baixo-médio. **Recomendada tecnicamente** (zero custo recorrente, mantém produto não-GPL). pocketfft tende a casar acurácia; reusar o KissFFT do ggml evita nova dependência. |
| **A2** | **Comprar licença comercial da FFTW** (MIT TLO). | Baixo (negociação). | Custo recorrente/único; mantém o código como está. Não resolve o Achado 2 (FFmpeg). |
| **A3** | ~~**Relicenciar o produto sob GPL.**~~ (registro histórico) | Baixo (trocar `LICENSE.md`). | **DESATUALIZADO pós-migração:** o projeto **efetivamente migrou para AGPL-3.0** (commit `df5a011`), que é copyleft forte e GPL-compatível. Na época, sob PolyForm Noncommercial, esta opção era "indesejável" por obrigar abrir o código; a decisão do líder foi justamente abrir (AGPL-3.0), o que **resolve a raiz** da incompatibilidade GPL. A1/F1 seguem em vigor por dever LGPL. |
| **F1** ✅ | **(ESCOLHIDA) (FFmpeg) Trocar para build LGPL** (Fedora `ffmpeg-free`/`libavcodec-free`, sem `--enable-gpl`) **+ linkagem dinâmica** + cumprir obrigações LGPL (substituibilidade, aviso, fonte) + **guarda `check_no_gpl_libs.sh`** no empacotamento. | Médio (mudar dependência de pacote; release em ambiente limpo). | **Adotada (ADR-0006).** Mantém o decodificador libav (cobre mp3/m4a/ogg), legal num produto não-GPL. Linkagem dinâmica (já é o caso) + guarda ldd. |
| **F2** ⏸️ | **(PARQUEADA) (FFmpeg) Substituir FFmpeg** por libsndfile (LGPL) / dr_libs (public domain) / minimp3. | Médio-alto. | **Parqueada** — NÃO necessária para compliance (libav já é LGPL). **Perderia formatos comprimidos** (mp3/m4a/ogg). Fica como melhoria opcional de longo prazo (reduzir superfície de dependência), não roadmap. |

> **Decisão (ADR-0006):** **A1 + F1**. A1 (FFTW→pocketfft) FEITO; F1 (release só
> contra `ffmpeg-free` LGPL + guarda `check_no_gpl_libs.sh`) MITIGA o Achado 2 sem
> trocar o decodificador. **Dev local** segue legal (RPM Fusion); o **release** é
> construído em ambiente limpo e passa pela guarda ldd antes da distribuição.

---

## Inventário completo (componentes compilados / shipped)

| Componente | Versão | Licença SPDX | Shipped? | Conflito? | Atribuição exigida | Origem |
|---|---|---|---|---|---|---|
| whisper.cpp (+ ggml) | v1.7.2 | MIT | ✅ | não | sim (aviso copyright) | github.com/ggerganov/whisper.cpp |
| ONNX Runtime | sistema | MIT | ✅ | não | sim | github.com/microsoft/onnxruntime |
| OpenSSL (libcrypto) | 3.x | Apache-2.0 | ✅ | não | sim (NOTICE) | openssl.org |
| QtKeychain | 0.15.0 | BSD-3-Clause | ✅ | não | sim | github.com/frankosterfeld/qtkeychain |
| moodycamel ConcurrentQueue | v1.0.4 | BSD-2-Clause / Boost-1.0 | ✅ | não | sim | github.com/cameron314/concurrentqueue |
| RNNoise | sistema | BSD-3-Clause | ✅ | não | sim | github.com/xiph/rnnoise |
| Qt 6 | 6.x | LGPL-3.0-only / comercial | ✅ | ⚠️ LGPL (cumprir) | sim + obrigações LGPL | qt.io |
| **FFmpeg** (avcodec/format/util/swresample) | 62.x | **LGPL-2.1+** no release (`ffmpeg-free`); dev usa RPM Fusion GPL | ✅ | ✅ mitigado (F1/ADR-0006) | sim + obrigações LGPL | fedora `ffmpeg-free` (release) / rpmfusion (dev) |
| **pocketfft** (vendored) | branch `cpp` (2024) | **BSD-3-Clause** | ✅ | não (✅ substituiu a FFTW) | sim | github.com/mreineck/pocketfft |
| ~~FFTW3 / FFTW3F~~ | ~~3.3.10~~ | ~~GPL-2.0-or-later~~ | ❌ removida (A1/ADR-0006) | ✅ resolvido | — | — |
| CTranslate2 | v4.7.2 | MIT | opcional (`WITH_FASTER_WHISPER`) | não | sim | github.com/OpenNMT/CTranslate2 |
| libvosk | — | Apache-2.0 | opcional (`WITH_VOSK`) | não | sim | alphacephei.com / github.com/alphacep/vosk-api |
| OpenBLAS | sistema | BSD-3-Clause | opcional (se `BLAS_FOUND`) | não | sim | github.com/OpenMathLib/OpenBLAS |
| Vulkan loader | sistema | Apache-2.0 | opcional (se `Vulkan_FOUND`) | não | sim | khronos.org |

## Modelos baixados em tempo de execução (NÃO embarcados no binário)

Baixados pelo Wizard; não distribuídos com o app. Atribuição reproduzida por boa
prática / exigência de licença.

| Modelo | Licença SPDX | Atribuição / nota | Origem |
|---|---|---|---|
| Whisper ggml (tiny/base/small/medium/large-v3) | MIT | aviso de copyright; pesos Whisper (OpenAI) MIT | huggingface.co/ggerganov/whisper.cpp |
| **CAM++ advanced** (produção, F4) | Apache-2.0 | NOTICE 3D-Speaker; arquivo `3dspeaker_speech_campplus_sv_zh_en_16k-common_advanced.onnx` (sha256 `aa3cfc16…f00ceba2`) | release `k2-fsa/sherpa-onnx` tag `speaker-recongition-models`; upstream `modelscope/3D-Speaker` |
| pyannote/segmentation-3.0 | MIT | citação acadêmica solicitada; acesso **gated** no HF (aceite de termos) | huggingface.co/pyannote/segmentation-3.0 |
| Silero VAD | MIT | aviso de copyright | github.com/snakers4/silero-vad |
| Vosk pt-BR (opcional) | Apache-2.0 | NOTICE | alphacephei.com/vosk/models |
| WeSpeaker ECAPA-512 (**NÃO escolhido**) | **CC-BY-4.0** | ver "Atenção" abaixo | wespeaker / huggingface |
| ECAPA speechbrain (**removida do código no ID-288/F5**) | Apache-2.0 | ref de download **removida** — anteriormente apontava para `speechbrain/spkrec-ecapa-voxceleb` (URL 404), substituída pelo CAM++ advanced; ver achado menor | huggingface.co/speechbrain/spkrec-ecapa-voxceleb |

---

## Achados menores (não bloqueantes)

1. **CC-BY-4.0 no modelo NÃO escolhido (WeSpeaker ECAPA-512).** O eval (F4)
   empatou CAM++ (Apache) e WeSpeaker (CC-BY-4.0) em 0,50% EER; o líder decidiu
   por **CAM++ advanced (Apache-2.0)**. CC-BY-4.0 exigiria atribuição
   *e* indicação de modificações — atrito maior para produto. Como **não foi
   escolhido**, não há obrigação. **Se** algum dia o WeSpeaker for usado/baixado,
   a atribuição CC-BY torna-se obrigatória. Garantir que o catálogo de modelos
   (`config/engines.json`/`gerenciador_modelos.cpp`) não ofereça download dele
   sem a atribuição correspondente.

2. **Qt LGPL-3.0 — obrigações a cumprir (não é conflito, é dever).** Para usar Qt
   sob LGPL num produto proprietário/não-GPL: (a) **linkagem dinâmica** do Qt (ou
   fornecer object files para relink); (b) permitir que o usuário **substitua** as
   libs Qt; (c) reproduzir o aviso (feito no `NOTICE`); (d) disponibilizar o
   **código-fonte do Qt** usado (link à versão exata basta). ⚠️ Validar que o
   empacotamento (CPack RPM/TGZ, `CMakeLists.txt:506`) **não** linka Qt
   estaticamente — a build atual usa Qt do sistema (dinâmico), o que está OK, mas
   confirmar no pacote final.

3. **Referência ao speechbrain ECAPA — já removida do código (ID-288/F5).** O
   catálogo de modelos **não** baixa mais nada de `speechbrain/spkrec-ecapa-voxceleb`:
   a entrada (que apontava para uma URL 404) foi substituída pelo id `"diarizacao"`
   → **CAM++ advanced (Apache-2.0)** no ID-288/F5. O `MotorDiarizacao` baseado em
   ECAPA permanece apenas como caminho **legado/deprecated** (não dispara download
   de rede). Registro mantido aqui só para coerência histórica da atribuição.

4. **pyannote/segmentation-3.0 é gated.** Embora a **licença** seja MIT (uso
   comercial permitido, sem atribuição obrigatória — confirmado no card HF), o
   **download** exige aceite de termos no Hugging Face (token + compartilhamento
   de contato; o card avisa que enviará e-mails sobre modelos premium/serviços
   pagos). Duas consequências que vão além de licença:
   - **Contratual:** quem aceita o gate adere a um termo do HF/pyannote (compartilhar
     contato + receber marketing). Quem aceita? Se for o **usuário final** (médico)
     no Wizard, ele adere em nome próprio — o app deve deixar isso claro na UI. Se
     for o **titular do projeto** distribuindo o peso já baixado, atenção: a licença
     MIT do peso permite redistribuir, mas o **termo gated** é um contrato de acesso
     entre quem baixou e o HF; redistribuir o arquivo a terceiros é coberto pela MIT,
     porém os terceiros não terão aceitado o gate (sem efeito sobre a MIT, mas a
     dependência do canal de download HF pode sumir/mudar a qualquer tempo).
   - **LGPD (do lado do app):** se o Wizard envia o token/contato do usuário ao HF,
     há transferência de dado pessoal a terceiro (operador fora do Brasil) — exige
     base legal e transparência. Alinhar com Narciso (CISO) / Cândido (CDO).
   - A **citação acadêmica** é *solicitada* (não exigida pela MIT) — mantida no
     `NOTICE` por boa prática.

---

## Textos de licença a incluir no pacote de distribuição

As licenças MIT, BSD-2/3-Clause e Apache-2.0 exigem que o **aviso de copyright +
texto da permissão** acompanhem a distribuição (cobertos pelo `NOTICE`). LGPL-3.0
e GPL-2.0 exigem o **texto integral** da licença na distribuição. Incluir no
pacote (ex.: `licenses/`):

- `LICENSE.md` (AGPL-3.0-or-later — produto; texto integral da AGPL-3.0)
- `NOTICE` (atribuições consolidadas, inclui o texto BSD-3 do pocketfft)
- Apache-2.0 (OpenSSL, CAM++, Vosk) — http://www.apache.org/licenses/LICENSE-2.0
- LGPL-3.0 (Qt) — https://www.gnu.org/licenses/lgpl-3.0.txt
- BSD-3-Clause (pocketfft, QtKeychain, RNNoise, OpenBLAS) — texto no `NOTICE` e
  no topo de `third_party/pocketfft/pocketfft_hdronly.h`
- LGPL-2.1 (FFmpeg `ffmpeg-free` no release) — https://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt
  *(o release linka a build LGPL `ffmpeg-free`/`libavcodec-free`, sem
  x264/x265/xvid; a guarda `scripts/check_no_gpl_libs.sh` confirma. NÃO incluir o
  texto GPL-2.0: a build GPL-enabled da RPM Fusion é só de dev/uso local, não vai
  no pacote. Achado 1/FFTW e Achado 2/FFmpeg ambos remediados — A1+F1/ADR-0006.)*

---

## Itens que o líder / advogado precisa revisar (resumo)

1. ✅ **RESOLVIDO:** FFTW GPL (Achado 1) remediado via A1/ADR-0006 (pocketfft BSD-3).
2. ✅ **MITIGADO:** FFmpeg GPL-enabled (Achado 2) — F1/ADR-0006: release contra
   `ffmpeg-free` (LGPL) + linkagem dinâmica + guarda `scripts/check_no_gpl_libs.sh`.
   Dev local segue legal (RPM Fusion). **F2 (dropar libav) PARQUEADA** (não
   necessária; perderia formatos). Ação operacional: o pipeline de release roda a
   guarda em ambiente limpo antes de publicar o pacote.
3. Confirmar **linkagem dinâmica do Qt** no pacote final (obrigação LGPL).
4. Política para o WeSpeaker CC-BY (não oferecer download sem atribuição, ou
   remover do catálogo).
5. Validar a atribuição exata exigida pelo card do **CAM++ advanced** e do
   **pyannote** (textos NOTICE/citação) com o jurídico.
6. ✅ **RESOLVIDO (migração AGPL-3.0):** a escolha de licença do produto agora é
   **AGPL-3.0-or-later** (commit `df5a011`). Uso comercial **é permitido** (incl.
   uso clínico remunerado), sob os deveres copyleft (disponibilizar o fonte sob
   AGPL-3.0 a quem recebe o binário, e — §13 — a usuários que interajam via rede
   com uma versão modificada). Avaliar a interação da §13 com o modelo de
   distribuição **desktop-offline** (ver nota no item 7 abaixo).
7. **AGPL §13 vs. modelo desktop-offline (avaliar):** o Transcritor é um app
   desktop 100% offline (zero-cloud por contrato), não um serviço de rede. A
   cláusula §13 da AGPL obriga ofertar o fonte a usuários que interajam com o
   programa **remotamente através de uma rede**. Num app desktop local, esse
   gatilho **normalmente não dispara** (não há usuário remoto interagindo via
   rede). A §13 passaria a importar apenas se, no futuro, o produto for exposto
   como serviço de rede (ex.: modo servidor, API remota). Manter o desenho
   offline mantém a obrigação §13 inerte; o dever copyleft padrão (fonte a quem
   recebe o binário) permanece. **Confirmar com advogado.**
