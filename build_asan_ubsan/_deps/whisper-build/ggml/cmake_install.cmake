# Install script for directory: /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml

# Set the install prefix
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "/usr/local")
endif()
string(REGEX REPLACE "/$" "" CMAKE_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

# Set the install configuration name.
if(NOT DEFINED CMAKE_INSTALL_CONFIG_NAME)
  if(BUILD_TYPE)
    string(REGEX REPLACE "^[^A-Za-z0-9_]+" ""
           CMAKE_INSTALL_CONFIG_NAME "${BUILD_TYPE}")
  else()
    set(CMAKE_INSTALL_CONFIG_NAME "Debug")
  endif()
  message(STATUS "Install configuration: \"${CMAKE_INSTALL_CONFIG_NAME}\"")
endif()

# Set the component getting installed.
if(NOT CMAKE_INSTALL_COMPONENT)
  if(COMPONENT)
    message(STATUS "Install component: \"${COMPONENT}\"")
    set(CMAKE_INSTALL_COMPONENT "${COMPONENT}")
  else()
    set(CMAKE_INSTALL_COMPONENT)
  endif()
endif()

# Install shared libraries without execute permission?
if(NOT DEFINED CMAKE_INSTALL_SO_NO_EXE)
  set(CMAKE_INSTALL_SO_NO_EXE "0")
endif()

# Is this installation the result of a crosscompile?
if(NOT DEFINED CMAKE_CROSSCOMPILING)
  set(CMAKE_CROSSCOMPILING "FALSE")
endif()

# Set path to fallback-tool for dependency-resolution.
if(NOT DEFINED CMAKE_OBJDUMP)
  set(CMAKE_OBJDUMP "/usr/bin/objdump")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-build/ggml/src/cmake_install.cmake")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so" AND
     NOT IS_SYMLINK "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    file(RPATH_CHECK
         FILE "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so"
         RPATH "")
  endif()
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib64" TYPE SHARED_LIBRARY FILES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-build/ggml/src/libggml.so")
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so" AND
     NOT IS_SYMLINK "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    if(CMAKE_INSTALL_DO_STRIP)
      execute_process(COMMAND "/usr/bin/strip" "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    endif()
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/include" TYPE FILE FILES
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cpu.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-alloc.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-backend.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-blas.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cann.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cuda.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-kompute.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-metal.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-rpc.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-sycl.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-vulkan.h"
    )
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so" AND
     NOT IS_SYMLINK "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    file(RPATH_CHECK
         FILE "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so"
         RPATH "")
  endif()
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib64" TYPE SHARED_LIBRARY FILES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-build/ggml/src/libggml.so")
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so" AND
     NOT IS_SYMLINK "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    if(CMAKE_INSTALL_DO_STRIP)
      execute_process(COMMAND "/usr/bin/strip" "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib64/libggml.so")
    endif()
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/include" TYPE FILE FILES
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cpu.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-alloc.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-backend.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-blas.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cann.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-cuda.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-kompute.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-metal.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-rpc.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-sycl.h"
    "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-src/ggml/include/ggml-vulkan.h"
    )
endif()

string(REPLACE ";" "\n" CMAKE_INSTALL_MANIFEST_CONTENT
       "${CMAKE_INSTALL_MANIFEST_FILES}")
if(CMAKE_INSTALL_LOCAL_ONLY)
  file(WRITE "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/_deps/whisper-build/ggml/install_local_manifest.txt"
     "${CMAKE_INSTALL_MANIFEST_CONTENT}")
endif()
