cmake_minimum_required(VERSION 3.16)
project(HCDS_WindowExtension LANGUAGES CXX)
enable_testing()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8 /W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
find_package(Python3 3.10 COMPONENTS Interpreter REQUIRED)

# Build an isolated copy of only the two files that need dispatch hooks. The archived
# reference and every other planner/queue/calendar implementation remain single-source.
set(overlay "${CMAKE_CURRENT_BINARY_DIR}/overlay")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${repo}/cpp/src/sp_tca_heft_scheduler.cpp"
  "${repo}/cpp/include/hcds/sp_tca_heft_scheduler.h" overlay.py)
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/overlay.py"
  "${overlay}" RESULT_VARIABLE status)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "Failed to install isolated study hooks")
endif()
file(GLOB sources CONFIGURE_DEPENDS "${repo}/cpp/src/*.cpp")
list(REMOVE_ITEM sources "${repo}/cpp/src/main.cpp" "${repo}/cpp/src/sp_tca_heft_scheduler.cpp")
add_library(window_core STATIC ${sources} "${overlay}/sp_tca_heft_scheduler.cpp")
target_include_directories(window_core PUBLIC "${overlay}" "${repo}/cpp/include"
    "${repo}/cpp/src" "${repo}/cpp/tests" "${repo}/examples" "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(window_study study.cpp)
target_link_libraries(window_study PRIVATE window_core)
add_executable(test_compact test_compact.cpp)
target_link_libraries(test_compact PRIVATE window_core)
add_test(NAME compact_scan COMMAND test_compact)
add_test(NAME extension_smoke COMMAND window_study smoke "${CMAKE_CURRENT_BINARY_DIR}/smoke")
