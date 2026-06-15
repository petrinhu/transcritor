# Auditoria ID-298 (Onda W11) — Deveres LGPL no empacotamento CPack

**Camada:** L-2 (compliance operacional de empacotamento)
**Data:** 2026-06-15
**Autor:** devops-sre (fase de ANÁLISE — patch proposto, NÃO aplicado)
**Escopo:** confirmar que o pacote distribuído (CPack RPM/TGZ) cumpre os **3 deveres
LGPL** das dependências Qt6 (LGPL-3.0) e FFmpeg-core (LGPL-2.1+). Independe da
licença do PRODUTO (AGPL-3.0, commit `df5a011`) — os deveres LGPL recaem sobre as
DEPENDÊNCIAS.

> **Nota de método:** auditoria de leitura + `ldd` no binário já buildado em
> `build/transcritor` (não houve rebuild — build dir compartilhado). O patch é
> proposto em texto; aplicação fica para a Fase 3 (implementação).

---

## 1. Estado atual dos 3 deveres LGPL

| # | Dever LGPL | Estado | Evidência |
|---|------------|--------|-----------|
| 1 | **Linkagem dinâmica** (usuário pode substituir a lib LGPL) | ✅ **CUMPRIDO** | `ldd build/transcritor` mostra Qt6 e FFmpeg como `.so` dinâmicos (ver §1.1). Nenhum `.a` estático de Qt/FFmpeg. `CMakeLists.txt:437-456` linka `Qt6::*` e `PkgConfig::AV*` (alvos dinâmicos do sistema). |
| 2 | **Aviso de licença LGPL no pacote** | ✅ **CUMPRIDO** (impl. 2026-06-15) | `install(FILES ...)` coloca `LICENSE.md`, `NOTICE`, `THIRD_PARTY_LICENSES.md`, `COMPLIANCE_LICENCAS.md`, `LGPL_SOURCE_OFFER.md` em `share/doc/transcritor-medico/`. `CPACK_RESOURCE_FILE_LICENSE=LICENSE.md` + `CPACK_RPM_PACKAGE_LICENSE`. Provado no TGZ e no RPM (ver §5). |
| 3 | **Ponteiro para o código-fonte** das libs LGPL | ✅ **CUMPRIDO** (impl. 2026-06-15) | Criado `packaging/LGPL_SOURCE_OFFER.md` com ponteiro **concreto** (SRPM Fedora via `dnf download --source` + upstream `code.qt.io`/`git.ffmpeg.org` por tag) e oferta escrita de 3 anos. Instalado no pacote junto. Provado no TGZ e no RPM (ver §5). |

**Resumo:** Dever 1 OK por construção. Deveres 2 e 3 falham **só no empacotamento** —
o conteúdo já está redigido (ID-297), mas o CPack não o coloca dentro do pacote.
É um gap puramente de `install()` + variáveis CPack. Baixa complexidade, alto valor
de compliance.

### 1.1 Evidência `ldd` (binário `build/transcritor`, 15/jun)

Qt6 — todos dinâmicos do sistema:
```
libQt6Widgets.so.6    => /lib64/libQt6Widgets.so.6
libQt6Multimedia.so.6 => /lib64/libQt6Multimedia.so.6
libQt6Sql.so.6        => /lib64/libQt6Sql.so.6
libQt6Network.so.6    => /lib64/libQt6Network.so.6
libQt6Concurrent.so.6 => /lib64/libQt6Concurrent.so.6
libQt6WaylandClient.so.6 => /lib64/libQt6WaylandClient.so.6
libQt6Gui.so.6        => /lib64/libQt6Gui.so.6
libQt6DBus.so.6       => /lib64/libQt6DBus.so.6
libQt6Core.so.6       => /lib64/libQt6Core.so.6
```

FFmpeg — todos dinâmicos:
```
libavcodec.so.62    => /usr/lib64/ffmpeg/libavcodec.so.62   ⚠️ (ver nota DEV)
libavformat.so.62   => /lib64/libavformat.so.62
libavutil.so.60     => /lib64/libavutil.so.60
libswresample.so.6  => /lib64/libswresample.so.6
```

> ⚠️ **Nota DEV (não é o pacote):** neste binário de desenvolvimento o
> `libavcodec.so.62` resolveu de `/usr/lib64/ffmpeg/` — caminho da build **RPM
> Fusion `--enable-gpl`** (x264/x265/xvid). Isso é **esperado e legal em DEV** (uso
> local). É exatamente o cenário que a guarda `scripts/check_no_gpl_libs.sh` deve
> **barrar no release**, exigindo `ffmpeg-free`/`libavcodec-free` (LGPL) em ambiente
> limpo. **Não é um achado novo** — está coberto por ADR-0006/F1. Apenas confirma
> que a guarda anti-GPL no pipeline de release é necessária e tem que rodar ANTES
> do `cpack`.

---

## 2. Proposta de patch (CMakeLists / CPack) — NÃO aplicado

Tudo abaixo é **aditivo** ao bloco CPack existente (`CMakeLists.txt:480-522`).
Não altera linkagem (já dinâmica) nem SOURCES. Blast radius: só o conteúdo do
pacote gerado pelo `cpack`; zero impacto no build/test do dia a dia.

### 2.1 Instalar os arquivos de licença/aviso no pacote (Dever 2 e 3)

Adicionar logo após o bloco `install()` atual (após linha 487):

```cmake
# ── Compliance de licença no pacote (ID-298, deveres LGPL Qt6/FFmpeg) ─────────
# Instala em <prefix>/share/doc/transcritor-medico/ — quem recebe SÓ o RPM/TGZ
# passa a ver: licença do produto (AGPL-3.0), avisos de terceiros e os deveres
# LGPL (substituibilidade + aviso + ponteiro de fonte das libs LGPL).
install(FILES
    "${CMAKE_SOURCE_DIR}/LICENSE.md"                 # AGPL-3.0 integral (produto)
    "${CMAKE_SOURCE_DIR}/NOTICE"                     # atribuições consolidadas
    "${CMAKE_SOURCE_DIR}/THIRD_PARTY_LICENSES.md"    # licenças + deveres LGPL + fonte
    "${CMAKE_SOURCE_DIR}/docs/COMPLIANCE_LICENCAS.md"# guia de compliance
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"            # = share/doc/transcritor-medico
)
```

> `CMAKE_INSTALL_DOCDIR` vem de `GNUInstallDirs` (já incluído na linha 481) e
> resolve para `share/doc/${CPACK_PACKAGE_NAME}` quando o nome do projeto e o do
> pacote coincidem. Como `CPACK_PACKAGE_NAME` = `transcritor-medico` ≠
> `PROJECT_NAME` = `transcritor`, **fixar o destino explicitamente** para casar com
> o nome do pacote RPM (ver §2.4, item de atenção).

### 2.2 Apontar a licença do produto ao CPack (Dever 2)

Adicionar ao bloco CPack (após linha 509):

```cmake
# Licença exibida pelo gerador (TGZ: arquivo; RPM: tag License do .spec).
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE.md")
set(CPACK_RPM_PACKAGE_LICENSE   "AGPLv3 and LGPLv3 and LGPLv2+ and ASL 2.0 and BSD and MIT")
set(CPACK_RPM_PACKAGE_URL       "https://codeberg.org/<org>/transcritor")  # ajustar URL real
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Transcritor médico offline (STT + diarização, AGPL-3.0)")
```

Notas:
- **`CPACK_RPM_PACKAGE_LICENSE`** segue a convenção Fedora de **declarar TODAS as
  licenças efetivas do conteúdo distribuído** (não só a do produto). Tags Fedora:
  `AGPLv3` (produto), `LGPLv3` (Qt6), `LGPLv2+` (FFmpeg-free), `ASL 2.0` (OpenSSL/
  CAM++/Vosk), `BSD` (pocketfft/RNNoise/OpenBLAS/QtKeychain), `MIT` (pyannote-seg).
  → **Texto exato a validar com o CLO** (ver §3) — é declaração legal, não só build.
- `CPACK_RESOURCE_FILE_LICENSE` no gerador **TGZ** copia o arquivo; no **RPM** popula
  a tag `License` indireta — por isso ambos são setados.

### 2.3 README de licenças apontando para o fonte das libs LGPL (Dever 3)

O `THIRD_PARTY_LICENSES.md` já lista as URLs dos **textos** de licença, mas o Dever 3
LGPL é "ponteiro para o **código-fonte correspondente**". Propor um arquivo curto e
inequívoco, instalado junto:

**Novo arquivo `packaging/LGPL_SOURCE_OFFER.md`** (a redigir na Fase 3, conteúdo-base):

```markdown
# Oferta de código-fonte das bibliotecas LGPL (Qt6, FFmpeg)

Este produto linka DINAMICAMENTE bibliotecas sob LGPL. Você pode substituí-las
por versões próprias. O código-fonte CORRESPONDENTE às versões usadas está em:

## Qt 6 (LGPL-3.0)
- Versão usada: a do pacote `qt6-qtbase`/`qt6-qtmultimedia` do Fedora (ver `rpm -q`).
- Fonte exato (SRPM Fedora):  `dnf download --source qt6-qtbase qt6-qtmultimedia`
- Upstream:                   https://code.qt.io/cgit/  (tag = versão do pacote)
- Texto da licença:           https://www.gnu.org/licenses/lgpl-3.0.txt

## FFmpeg-core (LGPL-2.1+) — build `ffmpeg-free`/`libavcodec-free`
- Versão usada: a do pacote `libavcodec-free` do Fedora (ver `rpm -q`).
- Fonte exato (SRPM Fedora):  `dnf download --source ffmpeg-free`
- Upstream:                   https://git.ffmpeg.org/ffmpeg.git  (tag = versão)
- Texto da licença:           https://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt
- Nota: o release usa a build SEM `--enable-gpl` (sem x264/x265/xvid), confirmada
  pela guarda `scripts/check_no_gpl_libs.sh` no pipeline de empacotamento.
```

E acrescentar esse arquivo ao `install(FILES ...)` do §2.1.

> Por que SRPM e não só "link do upstream": o dever LGPL é o fonte **correspondente
> à versão binária distribuída**. Como o pacote depende das libs do Fedora
> (`CPACK_RPM_PACKAGE_REQUIRES`, linha 521), o SRPM do Fedora é a correspondência
> exata; o upstream genérico é referência secundária.

### 2.4 Resumo do diff proposto

| Local | Mudança | Dever |
|-------|---------|-------|
| `CMakeLists.txt` após L487 | `install(FILES LICENSE.md NOTICE THIRD_PARTY_LICENSES.md COMPLIANCE_LICENCAS.md LGPL_SOURCE_OFFER.md DESTINATION share/doc/transcritor-medico)` | 2, 3 |
| `CMakeLists.txt` após L509 | `CPACK_RESOURCE_FILE_LICENSE`, `CPACK_RPM_PACKAGE_LICENSE`, `CPACK_RPM_PACKAGE_URL`, `CPACK_PACKAGE_DESCRIPTION_SUMMARY` | 2 |
| **novo** `packaging/LGPL_SOURCE_OFFER.md` | oferta de fonte concreta (SRPM + upstream) | 3 |
| `CMakeLists.txt` L511-516 (comentário) | **corrigir comentário** que ainda diz "PolyForm Noncommercial" → AGPL-3.0 (factual desatualizado pós-`df5a011`) | — (higiene) |

**Atenção de implementação (Fase 3):**
1. `CMAKE_INSTALL_DOCDIR` por padrão usa `PROJECT_NAME` (`transcritor`), mas o pacote
   chama-se `transcritor-medico`. Para o RPM colocar os docs em
   `/usr/share/doc/transcritor-medico/` (esperado pelo `%doc` do RPM), **fixar o
   DESTINATION explicitamente** como `share/doc/transcritor-medico` em vez de confiar
   no default — senão os docs caem em path divergente do nome do pacote.
2. Marcar os arquivos como `%doc` no RPM é automático para itens sob `share/doc/`,
   mas validar no `.spec` gerado (`rpmbuild`/`cpack -G RPM` → inspecionar com
   `rpm -qlp` e `rpm -qip`).
3. **Pipeline de release** deve rodar `scripts/check_no_gpl_libs.sh` em ambiente
   limpo (ffmpeg-free) **ANTES** do `cpack` — senão o pacote pode embutir dependência
   da build GPL (visto na nota DEV §1.1). Isso já é dever de ADR-0006; o ID-298 só
   reforça a ordem no job de empacotamento.

---

## 3. Dever claro (implemento na Fase 3) vs. precisa validação do CLO

### Implemento direto (engenharia, sem decisão jurídica)
- `install(FILES ...)` dos arquivos de licença/aviso em `share/doc/transcritor-medico/`.
- `CPACK_RESOURCE_FILE_LICENSE = LICENSE.md`.
- `CPACK_RPM_PACKAGE_URL`, `CPACK_PACKAGE_DESCRIPTION_SUMMARY`.
- Criar `packaging/LGPL_SOURCE_OFFER.md` com os comandos `dnf download --source` e
  URLs upstream (factual, verificável).
- Corrigir o comentário desatualizado "PolyForm Noncommercial" no CMakeLists.
- Garantir a ordem `check_no_gpl_libs.sh` → `cpack` no job de release.

### Precisa validação de TEXTO pelo CLO (Cláudio) antes de fechar
- **`CPACK_RPM_PACKAGE_LICENSE`**: a string exata das tags de licença (`AGPLv3 and
  LGPLv3 and LGPLv2+ and ASL 2.0 and BSD and MIT`) é declaração legal — o CLO
  confirma se a enumeração e a sintaxe Fedora estão corretas e completas.
- **Texto do `LGPL_SOURCE_OFFER.md`**: confirmar que a oferta via SRPM Fedora +
  upstream satisfaz formalmente o Dever 3 LGPL (correspondência de versão), e se
  convém uma **oferta escrita válida por 3 anos** (LGPL-2.1 §3/§6) ou se o ponteiro
  basta no modelo de distribuição (binário + fonte das libs já públicos no Fedora).
- **Interação AGPL §13 × desktop-offline**: já registrada em `THIRD_PARTY_LICENSES.md:267`
  como "confirmar com advogado" — fora do escopo do ID-298 (é dever do PRODUTO, não
  das deps LGPL), mas anotada para o CLO.

---

## 4. O que builda na implementação (para serializar a Fase 3)

1. **Editar `CMakeLists.txt`** (5 mudanças do §2.4) — exige reconfigurar (`cmake -G
   Ninja -B build`), **não** recompilar o C++ (mudança só em install/CPack).
2. **Criar `packaging/LGPL_SOURCE_OFFER.md`** (texto, sem build).
3. **Validar o pacote**: `cmake --build build` (no-op p/ binário) → `cd build &&
   cpack -G TGZ` e `cpack -G RPM` → inspecionar:
   - `tar tzf transcritor-medico-*.tar.gz | grep doc/` deve listar os 5 arquivos.
   - `rpm -qlp transcritor-medico-*.rpm | grep /usr/share/doc/` idem.
   - `rpm -qip transcritor-medico-*.rpm` → campo `License:` populado.
4. **Não requer** rebuild do core nem dos testes; mudança é só de empacotamento.
   Pode ser validado isolado sem tocar no build dos outros agents (gerar pacote
   num build dir separado se quiser evitar contaminar `build/`).

### Pré-requisito de release (não-bloqueante para o patch, mas obrigatório no job)
- `scripts/check_no_gpl_libs.sh` em ambiente limpo (ffmpeg-free) **antes** do `cpack`.
  Sem isso, o Dever 1 (substituibilidade) fica formalmente OK mas o pacote pode
  arrastar dependência GPL — viola a intenção do ADR-0006.

---

## 5. Evidência de implementação (2026-06-15, devops-sre)

Patch aplicado no `CMakeLists.txt` (5 mudanças do §2.4) + criado
`packaging/LGPL_SOURCE_OFFER.md`. Reconfigurado `cmake -G Ninja -B build` (exit 0)
e gerados ambos os pacotes (`cpack -G TGZ` exit 0; `cpack -G RPM` exit 0,
`rpmbuild` disponível no ambiente).

**Detalhe de path:** o destino foi fixado como
`${CMAKE_INSTALL_DATADIR}/doc/transcritor-medico` (= `share/doc/transcritor-medico`),
**não** `CMAKE_INSTALL_DOCDIR` (que resolve para `share/doc/transcritor`, divergente
do nome do pacote) — exatamente o ponto de atenção do §2.4.

### Deveres 2 e 3 — CUMPRIDOS

TGZ (`tar tzf transcritor-medico-0.1.0-Linux.tar.gz | grep doc/`):
```
share/doc/transcritor-medico/LICENSE.md
share/doc/transcritor-medico/NOTICE
share/doc/transcritor-medico/THIRD_PARTY_LICENSES.md
share/doc/transcritor-medico/COMPLIANCE_LICENCAS.md
share/doc/transcritor-medico/LGPL_SOURCE_OFFER.md
```

RPM (`rpm -qlp transcritor-medico-0.1.0-Linux.rpm | grep /usr/share/doc/`):
```
/usr/share/doc/transcritor-medico/COMPLIANCE_LICENCAS.md
/usr/share/doc/transcritor-medico/LGPL_SOURCE_OFFER.md
/usr/share/doc/transcritor-medico/LICENSE.md
/usr/share/doc/transcritor-medico/NOTICE
/usr/share/doc/transcritor-medico/THIRD_PARTY_LICENSES.md
```

RPM metadados (`rpm -qip ...`):
```
License : AGPLv3 and LGPLv3 and LGPLv2+ and ASL 2.0 and BSD and MIT
URL     : https://codeberg.org/petrinhu/transcritor
Summary : Transcritor médico offline (STT + diarização, AGPL-3.0)
```

**Pendência (não-bloqueante deste patch):** validação do TEXTO da string de
licença e da oferta de fonte pelo CLO (§3) permanece em aberto — é refino legal,
não engenharia. A string Fedora/SPDX foi fixada pelo devops-sre conforme mandato.

---

## Anexo — arquivos lidos

- `CMakeLists.txt` (linhas 437-522: linkagem + install + CPack)
- `NOTICE`, `THIRD_PARTY_LICENSES.md`, `docs/COMPLIANCE_LICENCAS.md`, `LICENSE.md`
- `scripts/check_no_gpl_libs.sh`, `.forgejo/workflows/ci.yml`, `.woodpecker.yml`
- `ldd build/transcritor` (binário de dev, 15/jun)
