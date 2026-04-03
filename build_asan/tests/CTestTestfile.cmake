# CMake generated Testfile for 
# Source directory: /home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests
# Build directory: /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[acceptanceTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests/tests_acceptance")
set_tests_properties([=[acceptanceTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;41;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[utilsTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests/tests_utils")
set_tests_properties([=[utilsTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;42;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[middlewareTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests/tests_middleware")
set_tests_properties([=[middlewareTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;43;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[backendTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests/tests_backend")
set_tests_properties([=[backendTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;44;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
add_test([=[frontendTests]=] "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/build_asan/tests/tests_frontend")
set_tests_properties([=[frontendTests]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;45;add_test;/home/petrus/IDrive/Documentos/projetos_dev/transcritor/tests/CMakeLists.txt;0;")
