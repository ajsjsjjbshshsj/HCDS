cmake_minimum_required(VERSION 3.16)
project(HCDS LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(hcds_core cpp/src/dag.cpp)
target_include_directories(hcds_core PUBLIC cpp/include)

add_executable(hcds cpp/src/main.cpp)
target_link_libraries(hcds PRIVATE hcds_core)

enable_testing()
add_executable(hcds_tests cpp/tests/test_dag.cpp)
target_link_libraries(hcds_tests PRIVATE hcds_core)
add_test(NAME dag COMMAND hcds_tests)
add_test(NAME diamond_demo COMMAND hcds)
