#!/usr/bin/env bash
# Builda a localhost/transcritor-runner:f44 -- o runner self-hosted do GitHub
# Actions conteinerizado que hospeda o job pesado do Transcritor
# (.github/workflows/heavy.yml). É a localhost/transcritor-ci:f44 mais o
# actions/runner fixado, então este script builda a imagem base antes (esse
# build é um no-op quase instantâneo quando nada mudou). Espelha
# tools/ci/build_runner_image.sh da glintfx.
#
# Rode sempre que tools/ci/Containerfile.runner, tools/ci/Containerfile.f44 ou
# tools/ci/runner_entrypoint.sh mudar, e então reinicie o serviço pra nova
# imagem ser usada:
#
#   tools/ci/build_runner_image.sh
#   systemctl --user restart transcritor-heavy-runner
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
tag="localhost/transcritor-runner:f44"

echo "==> building the base image first (localhost/transcritor-ci:f44)"
"${here}/build_image.sh"

# Build context é tools/ci/ em si -- o único arquivo COPYado é o
# runner_entrypoint.sh, então não há motivo pra entregar o repositório inteiro
# ao docker.
echo "==> building ${tag} from tools/ci/Containerfile.runner"
docker build -f "${here}/Containerfile.runner" -t "${tag}" "${here}"

echo "==> sanity check"
docker run --rm --entrypoint cat "${tag}" /etc/transcritor-runner-image
docker run --rm --entrypoint bash "${tag}" -c \
  'id -un && ls config.sh run.sh >/dev/null && echo "runner payload present"'

echo "==> done: ${tag}"
