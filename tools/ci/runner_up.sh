#!/usr/bin/env bash
# Wrapper do lado do host que sobe UM runner do GitHub Actions conteinerizado e
# efêmero para o job pesado do Transcritor. Ele minta um token de registro novo
# com a CLI `gh` (já autenticada nesta máquina, token no keyring de login) e o
# entrega ao container pelo stdin. Nada fica armazenado: não há Personal Access
# Token em arquivo nenhum, e o token mintado expira em cerca de uma hora.
# Espelho de tools/ci/runner_up.sh da glintfx, mesma máquina -- só os nomes
# (GLINTFX_* -> TRANSCRITOR_*, repo/label/tag) mudaram.
#
# Rode sob o supervisor, não à mão:
#   systemctl --user enable --now transcritor-heavy-runner
# À mão segue válido pra depurar (fica em primeiro plano, Ctrl-C encerra):
#   tools/ci/runner_up.sh
#
# Tetos de recurso, e POR QUÊ (mesmos números da glintfx, mesma máquina, mesmo
# líder trabalhando nela -- NÃO subir por conta própria):
#   --memory=8g --memory-swap=8g : teto de 8 GiB E swap zerado pro container.
#       Igualar --memory-swap a --memory é o que desliga o swap; sem isso o
#       container pode empurrar a RAM do líder pro swap, e pressão de swap já
#       contribuiu pra um OOM real nesta máquina (ver glintfx). O teto protege a
#       sessão dele, não o job.
#   --cpus=4 : de 16 núcleos. Mesmo motivo. O workflow pesado fixa todo build em
#       `-j2` (literal, nunca `$(nproc)`: dentro do container o nproc continua
#       reportando os 16 núcleos do host e dispararia 16 compiladores sob um
#       teto de 8 GiB -- receita exata do OOM).
#
# ⚠️ CONCORRÊNCIA COM O RUNNER DA GLINTFX (glintfx-heavy-runner, mesma máquina):
#   estes dois tetos protegem CADA container isoladamente, mas o GitHub NÃO
#   coordena entre runners de repositórios diferentes -- nada aqui impede os
#   DOIS runners de aceitarem um job pesado ao mesmo tempo e somarem até 16 GiB
#   de memória + 8 CPUs reservados, em cima do que o líder já está usando na
#   sessão. Ver tools/ci/README.md "Risco de concorrência" para o racional
#   completo e a proposta de mutex (NÃO implementada aqui -- pendente de
#   confirmação do líder porque mexeria também no runner_up.sh da glintfx, outro
#   repositório).
#
# Isolamento, e POR QUÊ (o repositório é PÚBLICO -- `gh repo view` confirma
# visibility=PUBLIC): sem socket do docker, sem $HOME do host, sem bind mount
# nenhum, sem segredos, capabilities derrubadas, no-new-privileges. Combinado
# com heavy.yml NÃO ter gatilho de pull_request e o runner ser --ephemeral, um
# fork não alcança esta máquina.
set -euo pipefail

repo_slug="${TRANSCRITOR_RUNNER_REPO:-petrinhu/transcritor}"
image="${TRANSCRITOR_RUNNER_IMAGE:-localhost/transcritor-runner:f44}"
container="${TRANSCRITOR_RUNNER_CONTAINER:-transcritor-heavy-runner}"
labels="${TRANSCRITOR_RUNNER_LABELS:-self-hosted,linux,x64,transcritor-heavy}"
memory="${TRANSCRITOR_RUNNER_MEMORY:-8g}"
cpus="${TRANSCRITOR_RUNNER_CPUS:-4}"

die() { echo "runner_up: $*" >&2; exit 1; }

command -v gh     >/dev/null || die "gh CLI not found in PATH"
command -v docker >/dev/null || die "docker not found in PATH"
docker image inspect "${image}" >/dev/null 2>&1 \
  || die "image ${image} not found -- run tools/ci/build_runner_image.sh first"

# Um antecessor que quebrou pode deixar o nome fixo ocupado; o --rm normalmente
# resolve, isto cobre o caso em que não resolveu.
docker rm -f "${container}" >/dev/null 2>&1 || true

# Token de registro novo, mintado agora, usado uma vez. Exige admin no
# repositório, o que o login `gh` guardado no keyring tem (escopo `repo`, dono
# do repositório -- `gh auth status` confirma conta petrinhu, mesma dona do
# repo).
token="$(gh api -X POST "repos/${repo_slug}/actions/runners/registration-token" --jq .token)" \
  || die "could not mint a registration token (is gh authenticated? is the keyring unlocked?)"
[ -n "${token}" ] || die "gh returned an empty registration token"

echo "==> starting ephemeral runner ${container} (${image}) for ${repo_slug}"
echo "    caps: memory=${memory} swap=0 cpus=${cpus} labels=${labels}"

printf '%s\n' "${token}" | docker run \
  --rm \
  --interactive \
  --name "${container}" \
  --memory="${memory}" \
  --memory-swap="${memory}" \
  --cpus="${cpus}" \
  --pids-limit=4096 \
  --cap-drop=ALL \
  --security-opt=no-new-privileges \
  --env "TRANSCRITOR_RUNNER_REPO_URL=https://github.com/${repo_slug}" \
  --env "TRANSCRITOR_RUNNER_LABELS=${labels}" \
  "${image}"

exit "${PIPESTATUS[1]}"
