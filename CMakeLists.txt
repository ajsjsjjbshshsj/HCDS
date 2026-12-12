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

add_library(hcds_core cpp/src/dag.cpp cpp/src/processor_set.cpp cpp/src/network_topology.cpp)
target_include_directories(hcds_core PUBLIC cpp/include)

add_executable(hcds cpp/src/main.cpp)
target_link_libraries(hcds PRIVATE hcds_core)

enable_testing()
add_executable(hcds_tests cpp/tests/test_dag.cpp)
target_link_libraries(hcds_tests PRIVATE hcds_core)
add_test(NAME dag COMMAND hcds_tests)
add_test(NAME diamond_demo COMMAND hcds)

add_executable(hcds_processor_tests cpp/tests/test_processor.cpp)
target_link_libraries(hcds_processor_tests PRIVATE hcds_core)
add_test(NAME processor COMMAND hcds_processor_tests)

add_executable(hcds_network_tests cpp/tests/test_network_topology.cpp)
target_link_libraries(hcds_network_tests PRIVATE hcds_core)
add_test(NAME network_topology COMMAND hcds_network_tests)
