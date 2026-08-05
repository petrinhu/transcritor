# CI self-hosted do Transcritor

Runner self-hosted do GitHub Actions (`transcritor-heavy`) para o job pesado
(`.github/workflows/heavy.yml`: configure + build + ctest). Espelha o desenho
já validado da glintfx (mesma máquina, `~/IDrive/.../loucura_c_asm/tools/ci/`):
container efêmero, tetos de recurso, sem docker socket, sem `pull_request`
trigger. Ver o cabeçalho de cada arquivo aqui para o racional linha-a-linha;
este README cobre só o que é NOVO ou DIFERENTE em relação à glintfx.

## Arquivos

| Arquivo | Papel |
|---|---|
| `Containerfile.f44` | Imagem base: Fedora 44 + deps de build do Transcritor (a mesma lista de `.woodpecker.yml`, mais lavapipe/unzip/patchelf -- ver comentários no arquivo). |
| `Containerfile.runner` | `Containerfile.f44` + `actions/runner` v2.336.0 fixado (mesma versão que a glintfx já pinou nesta máquina). |
| `runner_entrypoint.sh` | PID 1 do container: registra o runner `--ephemeral`, roda um job, sai. |
| `runner_up.sh` | Lado do host: minta token via `gh`, sobe o container com os tetos de recurso. |
| `build_image.sh` / `build_runner_image.sh` | Builda as duas imagens (`docker build`, que nesta máquina é `podman-docker`). |
| `transcritor-heavy-runner.service` | Unit `systemd --user` que supervisiona o ciclo efêmero (`Restart=always` = normal, não falha). |
| `wait_for_memory.sh` | Gate de memória, 1º step de verdade do job pesado -- espera `MemAvailable` do host sobrar antes do build. Ver "Risco de concorrência" abaixo. |

## Instalar / operar

```bash
tools/ci/build_runner_image.sh                    # builda as 2 imagens (dnf install, ~poucos min)
systemctl --user link  tools/ci/transcritor-heavy-runner.service
systemctl --user enable --now transcritor-heavy-runner
systemctl --user status transcritor-heavy-runner   # deve ficar "active (running)"
gh api repos/petrinhu/transcritor/actions/runners --jq '.runners[] | {name,status,labels:[.labels[].name]}'
```

## Risco de concorrência com o runner da glintfx -- resolvido PARCIALMENTE pelo gate de memória

Esta máquina hospeda **dois** runners self-hosted independentes:
`glintfx-heavy-runner` (repo `petrinhu/glintfx`) e `transcritor-heavy-runner`
(este repo). Cada `runner_up.sh` aplica seu próprio teto isolado
(`--memory=8g --memory-swap=8g --cpus=4`), mas **o GitHub não tem noção de
"prioridade" entre runners de repositórios diferentes** -- não existe
mecanismo nativo que impeça os dois de aceitarem um job pesado ao mesmo tempo.

### Mecanismo implementado: gate de memória (`tools/ci/wait_for_memory.sh`)

O job pesado do Transcritor (`.github/workflows/heavy.yml`) roda
`tools/ci/wait_for_memory.sh` como o primeiro step de verdade (logo após o
checkout, antes do cache/configure/build): ele lê `MemAvailable` de
`/proc/meminfo` e **bloqueia em loop** (`sleep` configurável, default 15s) até
haver pelo menos `TRANSCRITOR_CI_MIN_MEM_GIB` (default **12 GiB**) livres,
com um **timeout máximo** (default 45min) que FALHA o job em vez de esperar
pra sempre.

**Por que isso funciona sem tocar o repositório da glintfx:** verificado ao
vivo (2026-08-05, com `transcritor-heavy-runner` já rodando) que, SEM lxcfs,
`/proc/meminfo` **dentro** de um container `--memory=8g` mostra a memória do
**HOST inteiro**, não um valor recortado pelo cgroup:

```
host:      MemTotal 32548164 kB / MemAvailable ~15651008 kB
container: MemTotal 32548164 kB / MemAvailable ~15647212 kB   (mesmo valor, diferença de ms)
cgroup:    /sys/fs/cgroup/memory.max = 8589934592              (= 8 GiB, o teto real de alocação)
```

Ou seja: o container só é limitado a 8 GiB na hora de ALOCAR (o kernel mata
processo que estourar), mas **enxerga** a pressão de memória real do host --
inclusive o que o `glintfx-heavy-runner` e a sessão do líder estão consumindo
naquele momento. O gate, portanto, dá à glintfx prioridade **de fato**: ela
não tem este gate (não espera), o Transcritor espera se a glintfx (ou o
líder) já estiver com a memória ocupada.

**Limitação honesta -- isto NÃO é um mutex.** Existe uma janela de corrida
entre o gate liberar (`MemAvailable >= 12 GiB`) e o `cmake --build -j2`
começar a alocar de verdade: se a glintfx começar um build pesado bem nesse
intervalo, os dois ainda podem competir por memória simultaneamente. A
diferença pro cenário sem gate é que essa janela é curta (poucos segundos, o
tempo do `configure`) em vez de o job inteiro (dezenas de minutos). Pra
eliminar a janela por completo seria preciso o mutex `flock` abaixo.

### Mitigação mais forte (ainda pendente de confirmação -- NÃO implementada)

Um mutex por `flock` sobre um arquivo de lock **compartilhado e fixo no host**
(ex.: `/run/user/$(id -u)/gh-heavy-runners.lock`), envolvendo a chamada
`docker run` dentro de CADA `runner_up.sh`. Como os dois runners rodam como
processos do host (não dentro dos containers), esse é o ponto de coordenação
natural: o script do runner que perder a corrida do `flock` bloqueia até o
outro job terminar, em vez de subir concorrente -- eliminaria por completo a
janela de corrida que o gate de memória ainda deixa aberta.

**Por que não foi implementado nesta entrega:** um mutex só funciona se AMBOS
os lados o respeitam. Implementar só o lado do `transcritor-heavy` teria custo
zero real (nada protegido -- verificação que mente é pior que verificação
ausente) e precisaria editar `runner_up.sh` **da glintfx também**, um
repositório fora do escopo desta tarefa e que este agente não foi autorizado a
tocar. Rota correta: o líder confirma a abordagem, e uma tarefa dedicada edita
os dois `runner_up.sh` (glintfx + transcritor) no mesmo commit lógico (dois
commits, um por repo), dando prioridade ao lock da glintfx se quiser
preempção real (ex.: transcritor `flock -w <timeout>` cede e falha
rápido/reagenda se glintfx já segura o lock).

**Com o gate de memória em produção, a urgência desse mutex cai** -- ele
resolve o caso comum (um dos dois já buildando quando o outro tentaria
começar). Continua valendo a pena SE o líder quiser garantia forte (zero
janela de corrida), mas deixou de ser bloqueante.

## `WITH_SHERPA_ONNX=OFF` por padrão no job pesado

Decisão desta migração (documentada também no cabeçalho de `heavy.yml`):
`cmake/SherpaOnnx.cmake`, com `WITH_SHERPA_ONNX=ON` (o default do
`CMakeLists.txt`, o que `.woodpecker.yml` herda sem override), baixa um
tarball sherpa-onnx **com CUDA-12** mais as wheels NVIDIA
(cublas/cudart/curand/cufft/cudnn/nvjitlink -- a wheel do cudnn sozinha passa
de meio GB) -- multi-GB por execução fria. Este runner não tem GPU NVIDIA
passada ao container (nem o host reserva uma dedicada a CI), então esse
download não compraria cobertura real: o código que ele habilita
(`sherpa_onnx::cxx`) nunca teria hardware pra de fato exercitar em runtime
aqui. `CMakeLists.txt`/`SherpaOnnx.cmake` confirmam que `OFF` é uma
configuração limpa e suportada (os `.cpp` que usam sherpa continuam
compilando, atrás de `#ifdef HAS_SHERPA_ONNX`), não um workaround.

`heavy.yml` expõe `workflow_dispatch` com um input booleano
`with_sherpa_onnx` (default `false`) pra ligar isso sob demanda quando alguém
quiser validar especificamente aquele caminho, aceitando o custo do download
naquela execução.

## Validar o primeiro build com segurança

Este agente **não** rodou o build pesado (`cmake --build` completo) -- só
montou/registrou/habilitou o runner, por instrução explícita (constraint
anti-OOM: o líder usa a máquina). Testei `wait_for_memory.sh` isoladamente
(contra o `/proc/meminfo` real e contra fixtures sintéticas cobrindo os 4
caminhos: libera na hora, espera-e-libera, timeout, arquivo ilegível), mas
NÃO validei o gate integrado dentro de um job real do GitHub Actions. Pra
validar com segurança:

1. Confirmar que nenhum build pesado da glintfx está em andamento
   (`docker ps --filter name=glintfx-heavy-runner --format '{{.Status}}'`) --
   ver "Risco de concorrência" acima.
2. Disparar manualmente: `gh workflow run heavy.yml --repo petrinhu/transcritor`
   (ou um push que toque `src/**`/`CMakeLists.txt`/etc., ver `paths:` do
   workflow).
3. Acompanhar: `gh run watch --repo petrinhu/transcritor` ou
   `journalctl --user -u transcritor-heavy-runner -f`.
4. Se falhar por dependência de sistema faltando na imagem, ajustar
   `Containerfile.f44`, `tools/ci/build_runner_image.sh` de novo, e
   `systemctl --user restart transcritor-heavy-runner`.

O primeiro run será o mais lento (cache do `_deps` frio -- FetchContent
clona/compila whisper.cpp+GGML_VULKAN do zero); runs seguintes reusam o
`actions/cache` (`fetchcontent-selfhosted-f44-<hash CMakeLists.txt>`).
