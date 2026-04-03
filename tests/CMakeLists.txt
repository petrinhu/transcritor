cmake_minimum_required(VERSION 3.20)
project(transcritor_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Test Widgets Multimedia Sql Network DBus)

include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/backend
    ${CMAKE_SOURCE_DIR}/include/middleware
    ${CMAKE_SOURCE_DIR}/include/frontend
    ${CMAKE_SOURCE_DIR}/include/utils
    ${CMAKE_SOURCE_DIR}/include/foundation
    ${whisper_SOURCE_DIR}
)

# Teste de Aceitação (ATDD)
add_executable(tests_acceptance test_acceptance.cpp)
target_link_libraries(tests_acceptance PRIVATE transcritor_core Qt6::Test)

# Teste de Utils (Criptografia, Log, Formatadores)
add_executable(tests_utils test_utils.cpp)
target_link_libraries(tests_utils PRIVATE transcritor_core Qt6::Test)

# Teste de Middleware (Sanitizador, Comandos, VAD)
add_executable(tests_middleware test_middleware.cpp)
target_link_libraries(tests_middleware PRIVATE transcritor_core Qt6::Test)

# Teste de Motores (Whisper, Diarização)
add_executable(tests_backend test_backend.cpp)
target_link_libraries(tests_backend PRIVATE transcritor_core Qt6::Test)

# Teste de Frontend (SetupWizard, etc)
add_executable(tests_frontend test_frontend.cpp)
target_link_libraries(tests_frontend PRIVATE transcritor_core Qt6::Test)

enable_testing()
add_test(NAME acceptanceTests COMMAND tests_acceptance)
add_test(NAME utilsTests COMMAND tests_utils)
add_test(NAME middlewareTests COMMAND tests_middleware)
add_test(NAME backendTests COMMAND tests_backend)
add_test(NAME frontendTests COMMAND tests_frontend)
