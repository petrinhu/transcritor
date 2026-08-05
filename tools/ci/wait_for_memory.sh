#!/usr/bin/env bash
# Gate de memória do job pesado: espera até haver RAM sobrando no HOST antes de
# deixar o build (`cmake --build -j2`) começar. É o mecanismo de "prioridade
# glintfx"/anti-OOM concorrente entre os dois runners self-hosted desta
# máquina (glintfx-heavy-runner + transcritor-heavy-runner) mais a sessão do
# líder -- ver tools/ci/README.md "Risco de concorrência" pro racional
# completo e por que isto substitui (sem precisar tocar outro repositório) o
# mutex `flock` que tinha ficado pendente na entrega anterior.
#
# PREMISSA VERIFICADA AO VIVO, não suposta (2026-08-05, container
# transcritor-heavy-runner já rodando com --memory=8g):
#   host:      MemTotal 32548164 kB / MemAvailable ~15651008 kB
#   container: MemTotal 32548164 kB / MemAvailable ~15647212 kB (idêntico,
#              diferença de ~4 MiB é só o intervalo de alguns ms entre as duas
#              leituras)
#   cgroup:    /sys/fs/cgroup/memory.max = 8589934592 (= 8 GiB, o teto real do
#              `docker run --memory=8g`)
# Ou seja: SEM lxcfs (não instalado/montado nesta imagem), `/proc/meminfo`
# DENTRO do container reflete o HOST inteiro, não o cgroup -- o container só é
# limitado a 8 GiB na hora de alocar (o kernel mata processo que estourar o
# cgroup), mas ENXERGA a pressão de memória real do host, incluindo o que o
# glintfx-heavy-runner e a sessão do líder estão consumindo AGORA. É
# exatamente essa visão externa (não distorcida pelo próprio teto de 8 GiB)
# que faz este gate funcionar como "espera a RAM sobrar", não "espera o
# próprio container ter espaço" (que seria sempre verdade, dado que ele nem
# começou a alocar).
#
# Uso:
#   tools/ci/wait_for_memory.sh
#
# Configuração (env, todas opcionais):
#   TRANSCRITOR_CI_MIN_MEM_GIB     limiar de MemAvailable exigido antes de
#                                  liberar o build. Default 12 GiB -- o
#                                  container pesado pede até 8 GiB
#                                  (--memory=8g), +4 GiB de margem pro host,
#                                  pro glintfx concorrente e pra sessão do
#                                  líder não sentir a diferença.
#   TRANSCRITOR_CI_MEM_POLL_SEC    intervalo entre checagens. Default 15s.
#   TRANSCRITOR_CI_MEM_MAX_WAIT_MIN  timeout total de espera. Default 45min --
#                                  depois disso o script FALHA (exit 1): não
#                                  fica pendurado numa fila infinita segurando
#                                  o slot do runner ephemeral.
#   TRANSCRITOR_CI_MEMINFO_PATH    caminho alternativo a /proc/meminfo (só
#                                  pra teste local/dry-run; produção sempre
#                                  usa o real).
set -euo pipefail

min_mem_gib="${TRANSCRITOR_CI_MIN_MEM_GIB:-12}"
poll_interval_sec="${TRANSCRITOR_CI_MEM_POLL_SEC:-15}"
max_wait_min="${TRANSCRITOR_CI_MEM_MAX_WAIT_MIN:-45}"
meminfo_path="${TRANSCRITOR_CI_MEMINFO_PATH:-/proc/meminfo}"

# Tudo em KiB (a unidade nativa de /proc/meminfo) -- evita ponto flutuante em
# bash, que não tem aritmética real. GiB só aparece nos logs, via awk.
min_mem_kib=$(( min_mem_gib * 1024 * 1024 ))
max_wait_sec=$(( max_wait_min * 60 ))

mem_available_kib() {
    awk '/^MemAvailable:/ { print $2; exit }' "${meminfo_path}"
}

kib_to_gib_1dp() {
    awk -v kib="$1" 'BEGIN { printf "%.1f", kib / 1024 / 1024 }'
}

if [ ! -r "${meminfo_path}" ]; then
    echo "wait_for_memory: ${meminfo_path} não existe/não é legível -- gate não pode avaliar, falhando fail-secure." >&2
    exit 1
fi

elapsed_sec=0
while true; do
    avail_kib="$(mem_available_kib)"
    if [ -z "${avail_kib}" ]; then
        echo "wait_for_memory: não achei 'MemAvailable:' em ${meminfo_path} -- formato inesperado, falhando fail-secure." >&2
        exit 1
    fi

    if [ "${avail_kib}" -ge "${min_mem_kib}" ]; then
        echo "wait_for_memory: MemAvailable $(kib_to_gib_1dp "${avail_kib}") GiB >= ${min_mem_gib} GiB -- liberado, prosseguindo pro build."
        exit 0
    fi

    if [ "${elapsed_sec}" -ge "${max_wait_sec}" ]; then
        echo "wait_for_memory: timeout de ${max_wait_min} min esgotado (última leitura: MemAvailable $(kib_to_gib_1dp "${avail_kib}") GiB < ${min_mem_gib} GiB). Falhando o job -- não fica na fila pra sempre segurando o slot do runner." >&2
        exit 1
    fi

    echo "wait_for_memory: MemAvailable $(kib_to_gib_1dp "${avail_kib}") GiB < ${min_mem_gib} GiB, aguardando... (${elapsed_sec}s/${max_wait_sec}s de timeout)"
    sleep "${poll_interval_sec}"
    elapsed_sec=$(( elapsed_sec + poll_interval_sec ))
done
