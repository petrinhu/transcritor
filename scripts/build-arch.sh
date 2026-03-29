#!/bin/bash
# Build script for Arch Linux / Manjaro
# voice-medical-transcriber

set -e

echo "=== Instalando dependências (Arch/Manjaro) ==="
sudo pacman -S --noconfirm \
    cmake \
    base-devel \
    qt6-base \
    qt6-multimedia \
    ffmpeg \
    pkgconf \
    glslang \
    vulkan-headers

# Optional CUDA (NVIDIA)
if pacman -Qi cuda &> /dev/null; then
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
