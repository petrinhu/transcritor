#!/bin/bash
# Build script for Fedora 43+
# voice-medical-transcriber

set -e

echo "=== Instalando dependências (Fedora) ==="
sudo dnf install -y \
    cmake \
    gcc-c++ \
    make \
    qt6-qtbase \
    qt6-qtbase-devel \
    qt6-qtmultimedia \
    qt6-qtmultimedia-devel \
    pkg-config \
    ffmpeg-libs \
    ffmpeg-devel \
    libavcodec \
    libavformat \
    libavutil \
    glslang \
    vulkan-headers

echo ""
echo "=== Verificando CUDA (opcional) ==="
if command -v nvidia-smi &> /dev/null; then
    echo "CUDA detectada!"
    nvidia-smi --query-gpu=name --format=csv,noheader
else
    echo "CUDA não encontrada - será usado CPU ou Vulkan"
fi

echo ""
echo "=== Verificando Vulkan (opcional) ==="
if command -v vulkaninfo &> /dev/null; then
    echo "Vulkan disponível!"
else
    echo "Vulkan não encontrado"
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
echo "=== Compilando (USAR TODOS OS NÚCLEOS) ==="
cmake --build . --parallel $(nproc)

echo ""
echo "=== Instalando ==="
sudo cmake --install .

echo ""
echo "=== Build concluído! ==="
echo "Executável: build/transcritor"
echo "Instalado em: /usr/local/bin/transcritor"
