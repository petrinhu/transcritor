#!/usr/bin/env bash
# PID 1 do container do runner pesado do Transcritor (tools/ci/Containerfile.runner).
# Registra UM runner efêmero do GitHub Actions e passa a bola pro run.sh; o
# processo sai assim que aquele job único termina, e o supervisor do lado do
# host (tools/ci/transcritor-heavy-runner.service, Restart=always) sobe um
# container novo. Espelho literal de runner_entrypoint.sh da glintfx (mesma
# máquina, mesmo desenho já validado) -- só os nomes de env var mudaram de
# GLINTFX_* para TRANSCRITOR_*.
#
# O token de registro chega pelo STDIN, uma linha, e por mais lugar nenhum. Não
# é argumento do `docker run` (argv é legível por qualquer um no `ps` do host),
# não é variável de ambiente (env é legível via `docker inspect`). Ele já é de
# vida curta (cerca de uma hora) e é mintado a cada partida pelo
# tools/ci/runner_up.sh, então nenhum Personal Access Token de vida longa chega
# a ser escrito em disco.
# Exposição residual, dita com honestidade: o `config.sh` só aceita o token como
# argumento de linha de comando, então durante os poucos segundos em que ele
# roda o token fica visível na lista de processos DENTRO deste container. O
# container é mono-inquilino e efêmero, então esse é o piso aceito, não um
# descuido.
set -euo pipefail

repo_url="${TRANSCRITOR_RUNNER_REPO_URL:?TRANSCRITOR_RUNNER_REPO_URL not set}"
labels="${TRANSCRITOR_RUNNER_LABELS:-self-hosted,linux,x64,transcritor-heavy}"
name="${TRANSCRITOR_RUNNER_NAME:-transcritor-heavy-$(head -c 4 /dev/urandom | od -An -tx1 | tr -d ' \n')}"

# Uma linha no stdin, com timeout pra um supervisor mal ligado falhar rápido em
# vez de pendurar um container pra sempre segurando 8 GiB de cota.
if ! IFS= read -r -t 30 token; then
  echo "runner_entrypoint: no registration token on stdin after 30s" >&2
  exit 1
fi
if [ -z "${token}" ]; then
  echo "runner_entrypoint: empty registration token on stdin" >&2
  exit 1
fi

cd /home/runner/actions-runner

# --ephemeral    um job, depois sai e se des-registra (o GitHub remove o runner).
# --disableupdate  nunca se auto-atualiza: a versão fixada no Containerfile.runner
#                  é a fonte única de verdade (e uma auto-atualização se perderia
#                  com o container de qualquer forma).
# --replace        tolera registro obsoleto de mesmo nome depois de um crash.
# --unattended     sem prompts.
./config.sh \
  --unattended \
  --ephemeral \
  --disableupdate \
  --replace \
  --url "${repo_url}" \
  --token "${token}" \
  --name "${name}" \
  --labels "${labels}" \
  --work /home/runner/_work

unset token

exec ./run.sh
