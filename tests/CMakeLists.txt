cmake_minimum_required(VERSION 3.20)

# Tests for voice-medical-transcriber
project(transcritor_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find Qt6 (for some tests that need it)
find_package(Qt6 REQUIRED COMPONENTS Core)

# Test executables
add_executable(tests_backend
    test_backend.cpp
)

add_executable(tests_middleware
    test_middleware.cpp
)

add_executable(tests_frontend
    test_frontend.cpp
)

add_executable(tests_utils
    test_utils.cpp
)

# Link
target_link_libraries(tests_backend PRIVATE Qt6::Core)
target_link_libraries(tests_middleware PRIVATE Qt6::Core)
target_link_libraries(tests_frontend PRIVATE Qt6::Core)
target_link_libraries(tests_utils PRIVATE Qt6::Core)

# Register with ctest
enable_testing()
add_test(NAME backendTests COMMAND tests_backend)
add_test(NAME middlewareTests COMMAND tests_middleware)
add_test(NAME frontendTests COMMAND tests_frontend)
add_test(NAME utilsTests COMMAND tests_utils)
