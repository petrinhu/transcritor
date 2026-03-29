cmake_minimum_required(VERSION 3.20)
project(transcritor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# Find Qt6
find_package(Qt6 COMPONENTS Core Gui Widgets Multimedia Sql REQUIRED)

# Find OpenSSL
find_package(OpenSSL REQUIRED)

# Find dependencies
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavformat libavutil)

# Optional: CUDA / Vulkan / ONNX
find_package(CUDA QUIET)
if(CUDA_FOUND)
    add_definitions(-DHAS_CUDA)
endif()

find_package(Vulkan QUIET)
if(Vulkan_FOUND)
    add_definitions(-DHAS_VULKAN)
endif()

# ============================================================
# whisper.cpp FetchContent
# ============================================================
include(FetchContent)
FetchContent_Declare(
    whisper
    GIT_REPOSITORY https://github.com/ggerganov/whisper.cpp.git
    GIT_TAG v1.7.2
)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(whisper)

# ============================================================
# OpenBLAS
# ============================================================
find_package(BLAS QUIET)
if(NOT BLAS_FOUND)
    find_library(BLAS_LIBRARY NAMES openblas PATHS /usr/lib /usr/lib64)
endif()

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${whisper_SOURCE_DIR}
)

# Source files
set(SOURCES
    src/main.cpp
    
    # Backend
    src/backend/capturador_audio.cpp
    src/backend/motor_whisper.cpp
    src/backend/motor_diarizacao.cpp
    src/backend/gerenciador_modelos.cpp
    src/backend/leitor_escritor_arquivos.cpp
    src/backend/gerenciador_banco.cpp
    
    # Middleware
    src/middleware/processador_vad.cpp
    src/middleware/normalizador_audio.cpp
    src/middleware/gerenciador_embeddings.cpp
    src/middleware/thread_pool.cpp
    src/middleware/detector_gpu.cpp
    
    # Frontend
    src/frontend/janela_principal.cpp
    src/frontend/painel_configuracoes.cpp
    src/frontend/preview_audio.cpp
    src/frontend/lista_falantes.cpp
    
    # Utils
    src/utils/formatador_markdown.cpp
    src/utils/formatador_txt.cpp
    src/utils/formatador_srt.cpp
    src/utils/formatador_json.cpp
    src/utils/formatador_pdf.cpp
    src/utils/theme_manager.cpp
    src/utils/logger.cpp
)

# Header files
set(HEADERS
    include/backend/capturador_audio.hpp
    include/backend/motor_whisper.hpp
    include/backend/motor_diarizacao.hpp
    include/backend/gerenciador_modelos.hpp
    include/backend/leitor_escritor_arquivos.hpp

    include/middleware/processador_vad.hpp
    include/middleware/normalizador_audio.hpp
    include/middleware/gerenciador_embeddings.hpp
    include/middleware/thread_pool.hpp
    include/middleware/detector_gpu.hpp

    include/frontend/janela_principal.hpp
    include/frontend/painel_configuracoes.hpp
    include/frontend/preview_audio.hpp
    include/frontend/lista_falantes.hpp

    # Utils
    include/utils/iformatador.hpp
    include/utils/formatador_markdown.hpp
    include/utils/formatador_txt.hpp
    include/utils/formatador_srt.hpp
    include/utils/formatador_json.hpp
    include/utils/formatador_pdf.hpp
    include/utils/theme_manager.hpp
    include/utils/logger.hpp
)

# Resources
set(RESOURCES
    resources/resources.qrc
)

# Create executable
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS} ${RESOURCES})

# Link libraries
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Multimedia
    whisper
)

if(BLAS_LIBRARY)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${BLAS_LIBRARY})
endif()

if(Vulkan_FOUND)
    target_link_libraries(${PROJECT_NAME} PRIVATE Vulkan::Vulkan)
endif()

# Install rules
install(TARGETS ${PROJECT_NAME} DESTINATION bin)
install(DIRECTORY resources/ DESTINATION share/${PROJECT_NAME}/resources)

# Tests
enable_testing()
add_subdirectory(tests)

# CPack
set(CPACK_PACKAGE_NAME "voice-medical-transcriber")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_VENDOR "Dr. Petrus Silva Costa")
include(CPack)
ck)
