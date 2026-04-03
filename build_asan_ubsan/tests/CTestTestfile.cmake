# CMake generated Testfile for 
# Source directory: /home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests
# Build directory: /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[backendTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/tests/tests_backend")
set_tests_properties([=[backendTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;37;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[middlewareTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/tests/tests_middleware")
set_tests_properties([=[middlewareTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;38;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[frontendTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/tests/tests_frontend")
set_tests_properties([=[frontendTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;39;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[utilsTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan_ubsan/tests/tests_utils")
set_tests_properties([=[utilsTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;40;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
