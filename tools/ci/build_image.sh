#!/usr/bin/env bash
# Builds localhost/transcritor-ci:f44, the image to reproduce the heavy build by hand (usage in
# tools/ci/Containerfile.f44). Run it again when that file changes.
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
