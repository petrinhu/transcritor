# Oferta de código-fonte das bibliotecas LGPL (Qt 6, FFmpeg)

O **Transcritor Médico** é licenciado sob **AGPL-3.0** (código do produto). Este
documento trata exclusivamente das **dependências sob LGPL** que o produto linka
**dinamicamente** e cumpre os deveres da LGPL: (1) substituibilidade, (2) aviso de
licença e (3) **ponteiro para o código-fonte correspondente** à versão distribuída.

> Por que SRPM do Fedora e não só o upstream genérico: o dever LGPL é fornecer o
> fonte **correspondente à versão binária efetivamente distribuída/exigida**. Como
> este pacote depende das libs do Fedora (ver `Requires` do RPM), o **SRPM do
> Fedora** é a correspondência exata da versão; o upstream é referência secundária
> (use a *tag* igual à versão do pacote instalado).

## Como descobrir a versão exata instalada na sua máquina

```sh
rpm -q qt6-qtbase qt6-qtmultimedia ffmpeg-free libavcodec-free
```

---

## Qt 6 — LGPL-3.0

Componentes usados: `qt6-qtbase` (Core/Gui/Widgets/Network/Sql/DBus/Concurrent),
`qt6-qtmultimedia` (captura/decodificação de áudio).

- **Fonte correspondente (SRPM Fedora):**
  ```sh
  dnf download --source qt6-qtbase qt6-qtmultimedia
  ```
- **Upstream (use a tag = versão do pacote):** https://code.qt.io/cgit/
- **Texto da licença:** https://www.gnu.org/licenses/lgpl-3.0.txt

Você pode recompilar o Qt e substituir as `.so` do sistema; o Transcritor linka
dinamicamente e usará a sua versão.

---

## FFmpeg-core — LGPL-2.1-or-later (build `ffmpeg-free` / `libavcodec-free`)

Componentes usados: `libavcodec-free`, `libavformat-free`, `libavutil-free`,
`libswresample-free`.

- **Fonte correspondente (SRPM Fedora):**
  ```sh
  dnf download --source ffmpeg-free
  ```
- **Upstream (use a tag = versão do pacote):** https://git.ffmpeg.org/ffmpeg.git
- **Texto da licença:** https://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt

> **Nota anti-GPL (ADR-0006 / F1):** este produto exige a build **`ffmpeg-free`**,
> compilada **SEM** `--enable-gpl` (sem x264/x265/xvidcore). O pipeline de release
> roda `scripts/check_no_gpl_libs.sh` em ambiente limpo (sem RPM Fusion) **antes**
> do empacotamento, garantindo que o pacote não arraste a build GPL-enabled por
> dependência transitiva do Qt Multimedia.

---

## Oferta escrita (validade)

Esta oferta de código-fonte é válida pelo prazo de distribuição do binário e, no
mínimo, por **3 (três) anos** a partir da entrega do binário correspondente, em
conformidade com a LGPL-2.1 §3/§6 e a LGPL-3.0. Para solicitar a mídia do fonte
correspondente, contate: **petrus@transcritor**.

As versões exatas das libs (e seus SRPMs) estão publicamente disponíveis nos
repositórios oficiais do Fedora; os comandos `dnf download --source` acima
recuperam o fonte correspondente sem custo.
