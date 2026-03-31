#!/bin/bash
# Build script for Debian / Ubuntu
# voice-medical-transcriber

set -e

echo "=== Instalando dependências (Debian/Ubuntu) ==="
sudo apt-get update
sudo apt-get install -y \
    cmake \
    g++ \
    make \
    qt6-base-dev \
    qt6-base-dev-tools \
    qt6-multimedia-dev \
    libffmpeg-dev \
    pkg-config \
    libglslang-dev \
    libvulkan-dev

# Optional CUDA
if command -v nvidia-smi &> /dev/null; then
    echo "CUDA detectada!"
else
    echo "CUDA não encontrada"
fi

echo ""
echo "=== Criando diretório de build ==="
mkdir -p build
cd build

echo ""
echo "=== Configurando CMake ==="
cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"

echo ""
echo "=== Compilando ==="
cmake --build . --parallel $(nproc)

echo ""
echo "=== Build concluído! ==="
