#!/usr/bin/env bash
# Builda/atualiza a localhost/transcritor-ci:f44, a imagem local usada pra
# reproduzir À MÃO o build pesado do Transcritor (FetchContent whisper.cpp+
# Vulkan, Qt6, ffmpeg) sobre uma base Fedora 44. Usa `docker` (== podman-docker
# nesta máquina, confirmado: `docker images`/`docker ps` mostram o mesmo estado
# que `podman images`/`podman ps`) pra imagem cair no armazenamento local sob o
# prefixo `localhost/`, mesma convenção da glintfx (tools/ci/build_image.sh
# dela). Re-execute sempre que tools/ci/Containerfile.f44 mudar; o cache de
# build faz um no-op re-run quase instantâneo.
#
# Uso típico depois de buildar:
#   docker run --rm -v "$PWD":/src -w /src localhost/transcritor-ci:f44 bash -c '<cmd>'
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
tag="localhost/transcritor-ci:f44"

echo "==> building ${tag} from tools/ci/Containerfile.f44"
docker build -f "${repo_root}/tools/ci/Containerfile.f44" -t "${tag}" "${repo_root}"

echo "==> sanity check"
docker run --rm "${tag}" cat /etc/transcritor-ci-image
docker run --rm "${tag}" bash -c \
  "cmake --version | head -1 && ninja --version && pkg-config --modversion libonnxruntime && glslc --version | head -1"

echo "==> done: ${tag}"
