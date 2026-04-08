cmake_minimum_required(VERSION 3.20)
project(tinykv LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(tinykv
    src/main.cpp
    src/app.cpp
    src/command.cpp
    src/parser.cpp
    src/storage.cpp
)

target_include_directories(tinykv PRIVATE include)

if (MSVC)
    target_compile_options(tinykv PRIVATE /W4 /permissive-)
else()
    target_compile_options(tinykv PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_executable(tinykv_storage_tests
    tests/storage_tests.cpp
    src/storage.cpp
)

target_include_directories(tinykv_storage_tests PRIVATE include)

if (MSVC)
    target_compile_options(tinykv_storage_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(tinykv_storage_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_test(NAME tinykv_storage_tests COMMAND tinykv_storage_tests)
