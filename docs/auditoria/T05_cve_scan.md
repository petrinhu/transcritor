# T05 — CVE Scan (SCA de dependências)

**ID:** ID-245 (W7)
**Data:** 2026-06-02T09:47Z
**Autor:** security-engineer
**Categoria:** OWASP A06:2021 — Vulnerable and Outdated Components / CWE-1395
**Status:** Concluído — scan real executado; 0 CVE no escopo do produto

---

## 1. Problema original

`reports/cve_grype.txt` e `reports/trivy_table.txt` continham literalmente
`comando não encontrado`. **Nenhum scan CVE real jamais havia rodado** — os arquivos
eram stubs enganosos que davam falsa sensação de cobertura (a memória de auditoria
`auditoria_2026_05_28.md` já marcava isto como "CVE scan teatral", achado ID-245).

## 2. Ferramentas — disponibilidade e decisão

| Ferramenta | Disponível? | Origem | Decisão |
|---|---|---|---|
| **grype** 0.112.0 | Instalado | binário GitHub (anchore), verificado por SHA256 → `~/.local/bin` | **Usado** — scanner canônico de CVE |
| **syft** 1.44.0 | Instalado | binário GitHub (anchore), verificado por SHA256 → `~/.local/bin` | **Usado** — geração de SBOM |
| **trivy** 0.69.3 | Disponível no dnf Fedora 44, **não instalado** | `sudo dnf install trivy` | **Pendente** — exige root; não instalado sem confirmação do líder |

### Por que não `curl \| sh`
A instalação oficial da anchore (`curl ... install.sh \| sh`) é um anti-pattern de
**supply chain** (executa script remoto não auditado). Em vez disso, para cada binário:
1. baixei o tarball da release **pinada** + o `checksums.txt`;
2. conferi o **SHA256** (`grype` `acb14a03…`, `syft` `0e91737a…`) — ambos bateram;
3. só então extraí e instalei. Fail-secure: hash divergente = aborta.

### Por que trivy não foi forçado
- Instalar via dnf exige root; a política do projeto proíbe `sudo` sem confirmação explícita do líder supremo.
- A cobertura de **SCA de dependências** já está atendida por grype.
- A força principal do trivy (scan de **imagem de container** e **IaC**) ainda **não se aplica**: o projeto não publica imagem OCI própria nesta fase. trivy entra como step complementar quando empacotarmos o app numa imagem para distribuição.

## 3. Scan executado

```
grype dir:. --exclude './build/**' --exclude './exemplo/**' --exclude './.git/**' --output table
```

**DB de vulnerabilidades grype:** built 2026-06-01T08:11:23Z (atualizado no run).

### Resultado canônico (escopo do produto)

```
No vulnerabilities found
```

Salvo em `reports/cve_grype_real.txt`.

## 4. Escopo — por que excluir `build/` e `exemplo/`

O primeiro scan (sem exclusão) reportou ~30 CVEs Python (pytorch-lightning, aiohttp,
pillow, tornado, urllib3…). **Nenhum desses faz parte do produto.** Origem rastreada:

| Fonte do ruído | O que é | Versionado? |
|---|---|---|
| `./exemplo/pyannote-audio-main/uv.lock` | Material de **referência/estudo** (lockfile Python do pyannote) | **Não** — em `.gitignore` (linha 167) |
| `./build/_deps/whisper-src/models/requirements-*.txt` | Scripts upstream de conversão de modelo (CoreML/OpenVINO) do whisper.cpp | **Não** — diretório de build |

Essas deps Python **nunca são instaladas nem linkadas** no binário C++/Qt do Transcritor.
Incluí-las no gate de release seria falso-positivo — bloquearia o merge por CVE de código
que não embarca. O scan amplo fica preservado em `reports/cve_grype_amplo.txt` (com cabeçalho
explicativo) para transparência da auditoria.

## 5. Limite do SCA em projeto C++ (importante)

grype/syft detectam pacotes de **ecossistemas com manifesto** (npm, pip, go, cargo, rpm…).
As dependências que **de fato linkam** no binário vêm via **FetchContent** (clone Git de
fonte C++ com tag fixa) e **não têm manifesto de pacote** — não são auto-detectadas pelo SCA.
Por isso a avaliação dessas versões pinadas é **manual** (abaixo).

### 5.1 Deps que compõem o binário (FetchContent, pinadas — ADR/ID-03)

| Dep | Versão pinada (commit) | Latest | CVE conhecido | Avaliação |
|---|---|---|---|---|
| whisper.cpp (ggerganov) | v1.7.2 (`6266a9f9`) | > v1.7.2 (dev ativo) | Nenhum advisory de segurança | OK — release notes pós-1.7.2 são melhorias, não fixes de CVE |
| CTranslate2 (OpenNMT) | v4.7.2 (`452375eb`) | **v4.7.2 (é o latest)** | Nenhum advisory | OK — na ponta |
| QtKeychain (frankosterfeld) | 0.15.0 (`ad7344c4`) | 0.15.0 | "There aren't any published security advisories" | OK |
| concurrentqueue (cameron314) | v1.0.4 (`6dd38b8a`) | v1.0.4 | Nenhum advisory | OK — header-only, lock-free queue |

### 5.2 Deps de sistema (Fedora 44, patch cadence do distro)

| Lib | Versão (rpm Fedora 44) | Observação |
|---|---|---|
| OpenSSL | 3.5.5-2.fc44 (27 jan 2026) | Atualizado; cripto AES-256-GCM/HKDF/Argon2id do projeto depende disto |
| onnxruntime | 1.22.2-2.fc44 | Diarização ECAPA-TDNN (ID-10) |
| ffmpeg-libs | 8.1.1-1.fc44 | Decode de áudio |
| qt6-qtbase | 6.11.1-1.fc44 | Framework |
| rnnoise | 0.2-4.fc44 | Denoise |
| fftw | 3.3.10-17.fc44 | FFT |

Deps de sistema seguem a **patch cadence do Fedora** (atualização via `dnf upgrade`).
Não são bundladas no binário — são linkadas dinamicamente da versão do SO.

## 6. SBOM

`reports/sbom_produto.spdx.json` (SPDX-JSON, via syft, escopo do produto).
**Limitação registrada:** como as deps reais são FetchContent C++ sem manifesto, o SBOM
auto-gerado é magro. SBOM completo de release (com as libs C++ pinadas declaradas
manualmente) é trabalho futuro — recomendado vincular ao item de release.

## 7. Gate no CI (.woodpecker.yml)

Adicionado step **`cve`** (paralelo, depende só de `configure`):
- instala grype **0.112.0** via binário verificado por SHA256 (não `curl \| sh`);
- roda `grype dir:. --exclude build/ --exclude exemplo/ --exclude .git/ --fail-on critical`;
- **falha o pipeline somente em severidade Critical**. High/Medium são achados triados
  (patch cadence: alto <30d, médio <90d), não bloqueiam merge para evitar fadiga de gate.

## 8. Artefatos gerados

| Arquivo | Conteúdo |
|---|---|
| `reports/cve_grype_real.txt` | Scan escopado do produto — **resultado canônico** (`No vulnerabilities found`) |
| `reports/cve_grype_amplo.txt` | Scan de todo o disco, com nota sobre o ruído de `exemplo/`+`build/` |
| `reports/cve_grype.txt` | Stub enganoso **substituído** por resumo honesto + ponteiros |
| `reports/trivy_table.txt` | Stub enganoso **substituído** por status real (não instalado, exige sudo) + plano |
| `reports/sbom_produto.spdx.json` | SBOM SPDX do escopo do produto |
| `.woodpecker.yml` (step `cve`) | Gate de CVE Critical no CI |
| `docs/auditoria/T05_cve_scan.md` | Este relatório |

## 9. Ações pendentes (release-blockers / melhorias)

1. **trivy** — instalar via `sudo dnf install trivy` antes do release (decisão do líder); usar como step complementar de container scan quando houver imagem OCI.
2. **SBOM completo** — declarar manualmente as 4 deps FetchContent C++ no SBOM de release (syft não as detecta).
3. **Renovate/Dependabot** — automatizar bump das tags FetchContent + advisory watch (whisper.cpp/CTranslate2 têm dev ativo; revisar a cada release de patch).
4. **Catalogar grype/syft no TOOLING.md** — atualizar status `⬇` → instalado (binário verificado em `~/.local/bin`).

## 10. Conclusão

- Scan CVE **real** executado pela primeira vez. **0 vulnerabilidades** no escopo do produto.
- Stubs enganosos eliminados; cobertura agora honesta e auditável.
- Gate de CVE Critical no CI ativo.
- Deps C++ pinadas avaliadas manualmente — todas limpas na data do scan.
- Pendência rastreada: trivy (sudo) + SBOM completo + automação de bump.
