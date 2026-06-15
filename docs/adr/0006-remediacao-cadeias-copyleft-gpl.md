# ADR-0006: Remediação das cadeias copyleft GPL (FFTW e FFmpeg)

- **Status:** Aceito (atualizado pós-migração AGPL-3.0 — ver nota abaixo)
- **Data:** 2026-06-06 · **Atualizado:** 2026-06-15 (ID-297, migração AGPL-3.0)
- **Decisores:** Petrus (líder supremo / CLO + CTO) — veredito do General Counsel
  registrado em `docs/COMPLIANCE_LICENCAS.md` (2026-06-06).
- **Contexto técnico:** Achados de compliance 1 (FFTW) e 2 (FFmpeg) em
  `docs/COMPLIANCE_LICENCAS.md`, `NOTICE`, `THIRD_PARTY_LICENSES.md`. Precedente
  de licença do produto **à época da decisão**: **PolyForm Noncommercial 1.0.0**
  (source-available, não-comercial, não-GPL e não-GPL-compatível).

> **NOTA DE ATUALIZAÇÃO (2026-06-15 — migração AGPL-3.0, commit `df5a011`):** a
> licença do produto migrou de PolyForm Noncommercial 1.0.0 para **AGPL-3.0-or-later**.
> Isso **dissolve a motivação original** deste ADR (incompatibilidade de licença
> do projeto com GPL): a AGPL-3.0 é copyleft forte e **GPL-compatível**. A decisão
> A1+F1 **permanece em vigor**, mas o *motivo* mudou: deixa de ser "remover GPL
> para não violar a licença do projeto" e passa a ser "cumprir os **deveres LGPL**
> do Qt6/FFmpeg-core (substituibilidade das libs) e não shipar encoders GPL
> (x264/x265/xvid) que o app não usa". A guarda `check_no_gpl_libs.sh` segue útil.
> O texto original abaixo é preservado como registro histórico da decisão.

## Contexto

> *Parágrafo histórico (licença à época = PolyForm Noncommercial). Sob a AGPL-3.0
> atual, o raciocínio de incompatibilidade abaixo não se aplica mais — ver NOTA
> DE ATUALIZAÇÃO no topo.*

A licença do produto **era** **PolyForm Noncommercial 1.0.0**. A GPL é copyleft
forte: qualquer obra combinada que linke código GPL e seja **distribuída** teria
de ser, ela mesma, licenciada sob a GPL (com fonte disponível, inclusive para
redistribuição comercial por terceiros). A PolyForm nem concedia as liberdades
GPL, nem permitia o uso comercial que a GPL garante a quem recebe a obra — eram
incompatíveis. Logo, **um único componente GPL linkado contaminava o binário
distribuído**. *(Com a migração para AGPL-3.0, GPL-compatível, essa contaminação
deixou de existir; a remediação seguiu por dever LGPL.)*

O gatilho do copyleft é a **distribuição** a terceiros (binário avulso, pacote
RPM/TGZ do CPack, instalador — gratuito ou pago), **não** o build nem o uso
local pelo próprio desenvolvedor. Compilar e rodar na máquina de dev **não
viola**; entregar o binário a terceiros viola.

Duas cadeias GPL foram identificadas no produto distribuído:

1. **FFTW3 / FFTW3F** (GPL-2.0-or-later, **sem exceção de linkagem**) — usada no
   featurizer/STFT. Cadeia GPL direta no nosso código.
2. **FFmpeg** (`libavformat/libavcodec/libavutil/libswresample`). As libs do
   libav **são LGPL-2.1+ por padrão** — usá-las é OK. A contaminação vem
   **apenas** da build **RPM Fusion** instalada na máquina de dev, que compila o
   FFmpeg com `--enable-gpl` e arrasta **x264/x265/xvidcore** (encoders de
   **vídeo**, que o app **não usa** — só decodificamos áudio em
   `src/backend/leitor_escritor_arquivos.cpp`, via `avcodec_find_decoder` /
   `avcodec_receive_frame`, sem nenhum encode).

Há **duas portas de entrada** do FFmpeg GPL no binário:
(a) nosso **link direto** a `libavcodec/format/util/swresample`
(`pkg_check_modules(... IMPORTED_TARGET)` no `CMakeLists.txt`);
(b) o plugin **`libffmpegmediaplugin.so`** do **Qt Multimedia**, que pode ser
carregado em runtime e também linka x264/x265 na build RPM Fusion.

## Decisão

### A1 — FFTW → pocketfft (FEITO)

Remover a FFTW3/FFTW3F e substituí-la por **pocketfft** (BSD-3-Clause,
header-only, a engine de FFT do numpy/scipy), vendorada em
`third_party/pocketfft/pocketfft_hdronly.h`. Semântica idêntica (r2c
não-normalizada, entrada preservada). Sem nenhuma linkagem residual contra a
FFTW. **Estado: já implementado e commitado** — ver `THIRD_PARTY_LICENSES.md`
(Achado 1 ✅ RESOLVIDO) e `CMakeLists.txt:78-79`.

### F1 — FFmpeg: distribuir SOMENTE contra build LGPL

**Não trocamos o decodificador de áudio.** O libav é LGPL e cobre os formatos
comprimidos que precisamos (mp3/m4a/ogg/etc.). Trocar por libsndfile/dr_libs
(F2) perderia formatos sem necessidade. A remediação é de **ambiente de
distribuição**, não de código:

1. **Release linka contra a build LGPL do FFmpeg** — Fedora `ffmpeg-free` /
   `libavcodec-free` (FFmpeg compilado **sem** `--enable-gpl`, **sem**
   x264/x265/xvid). O release **deve ser construído em ambiente limpo**, sem
   RPM Fusion.
2. **Linkagem dinâmica** ao FFmpeg-LGPL e ao Qt-LGPL (dever LGPL:
   substituibilidade das libs + aviso + fonte). Já é o caso (libav via
   `.so` do sistema; Qt dinâmico).
3. **Ambas as portas resolvem para LGPL** no ambiente de release: o nosso link
   direto **e** o plugin `libffmpegmediaplugin.so` do Qt Multimedia devem
   apontar para libs `*-free`.
4. **Guarda automática de empacotamento** — `scripts/check_no_gpl_libs.sh` roda
   `ldd` no binário e nos plugins de multimedia do Qt e **falha (exit 1)** se
   encontrar `libx264`/`libx265`/`libxvidcore` ou um `libavcodec` resolvido de
   `/usr/lib64/ffmpeg/` (caminho da build RPM Fusion). É **guarda de RELEASE**,
   roda em ambiente limpo — **não** entra no build normal nem no pre-commit
   (falharia na máquina de dev RPM Fusion, e dev é legal).
5. **Metadados de pacote (CPack)** — `CPACK_RPM_PACKAGE_REQUIRES` exige
   `libavcodec-free` / `ffmpeg-free` (a build LGPL) como dependência de runtime.

## Opções consideradas

1. **(A1 — escolhida p/ FFTW) pocketfft (BSD).** Remove a cadeia GPL com custo de
   engenharia baixo-médio (~4 call sites de r2c de tamanho fixo), zero custo
   recorrente, mantém o produto não-GPL. Casa acurácia com a FFTW.
2. **(A2 — rejeitada) Comprar licença comercial FFTW.** Custo recorrente/único;
   não resolve o Achado 2 (FFmpeg). Mantém uma dependência paga sem ganho.
3. **(A3 — rejeitada à época, depois efetivamente adotada) Relicenciar o produto
   sob licença copyleft.** Em 2026-06-06 foi rejeitada por obrigar abrir o código
   — conflitava com a escolha de então (PolyForm Noncommercial). **Pós-migração
   (2026-06-15):** o líder optou justamente por abrir o código sob **AGPL-3.0**,
   o que **resolve a raiz** do conflito GPL. A1 seguiu mesmo assim (reduz
   dependência, cumpre deveres LGPL).
4. **(F1 — escolhida p/ FFmpeg) Build LGPL (`ffmpeg-free`) + linkagem dinâmica +
   guarda ldd.** Mantém o decodificador libav (cobre os formatos comprimidos),
   elimina a cadeia GPL na distribuição, custo recorrente zero. Move o problema
   para o **ambiente de release**, não para o código.
5. **(F2 — rejeitada) Substituir FFmpeg por libsndfile / dr_libs / minimp3.**
   Eliminaria a cadeia FFmpeg, mas **perde formatos comprimidos** (mp3/m4a/ogg)
   que o libav decodifica hoje, com esforço médio-alto e sem necessidade —
   libav já é LGPL. **Parqueada** como melhoria opcional de longo prazo (reduzir
   superfície de dependência), **não exigida** para compliance.

## Consequências

**Positivas:**

- Ambas as cadeias copyleft (FFTW + FFmpeg) saem do **produto distribuído**, sem
  custo recorrente. *(Originalmente para manter a licença não-GPL; pós-migração
  AGPL-3.0, para cumprir os deveres LGPL do Qt6/FFmpeg-core e evitar shipar
  encoders GPL não usados.)*
- O decodificador de áudio (libav, LGPL) e os formatos suportados ficam
  **inalterados** — F1 não toca `src/backend/leitor_escritor_arquivos.cpp`.
- A guarda `check_no_gpl_libs.sh` torna a verificação **mecânica e auditável** no
  pipeline de release (não depende de inspeção manual).

**Custo aceito:**

- O **release deve ser construído em ambiente limpo** (sem RPM Fusion;
  `ffmpeg-free`/`libavcodec-free` instalados). Isso adiciona uma exigência de
  ambiente ao processo de empacotamento (não ao desenvolvimento).
- Quem instalar via RPM precisa do repositório que fornece `ffmpeg-free` /
  `libavcodec-free` (Fedora base já fornece).

**Riscos / atenção:**

- A **máquina de dev do líder permanece como está** (RPM Fusion, FFmpeg
  GPL-enabled) — **legal para dev/uso local**. NÃO mexer nela. Por isso o CI de
  PR (que instala RPM Fusion deliberadamente para reproduzir o ambiente de dev)
  **não** roda a guarda anti-GPL; ela é exclusiva do pipeline de release.
- O plugin `libffmpegmediaplugin.so` do Qt Multimedia é a porta menos óbvia —
  a guarda inspeciona explicitamente os plugins de multimedia do Qt, não só o
  binário principal.

## Reversibilidade

- A1 (pocketfft) é one-way no código (call sites migrados), mas two-way em
  princípio (a FFTW poderia voltar — indesejável).
- F1 é **two-way** e barato: é configuração de **ambiente e metadados de
  pacote**, não de código. Trocar a build de FFmpeg do release é só instalar o
  pacote certo; a guarda ldd só verifica o resultado. A decisão de manter o
  decodificador libav (não migrar para F2) pode ser revista no futuro sem
  reverter este ADR.
