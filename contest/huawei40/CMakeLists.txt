cmake_minimum_required(VERSION 3.16)
project(Huawei40 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(hw40_core src/problem.cpp src/baseline.cpp)
target_include_directories(hw40_core PUBLIC src)
add_executable(hw40_solver src/solver.cpp)
target_link_libraries(hw40_solver PRIVATE hw40_core)
add_library(hw40_checks src/judge.cpp)
target_link_libraries(hw40_checks PUBLIC hw40_core)
add_executable(hw40_judge src/local.cpp)
target_link_libraries(hw40_judge PRIVATE hw40_checks)

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(solution "${CMAKE_CURRENT_BINARY_DIR}/Solution.cpp")
set(archive "${CMAKE_CURRENT_BINARY_DIR}/huawei40-p0.zip")
add_custom_command(OUTPUT "${solution}" "${archive}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS package_solution.py src/problem.hpp src/problem.cpp src/baseline.hpp
            src/baseline.cpp src/solver.cpp
    VERBATIM)
# Build the exact translation unit in the ZIP, without local includes or libraries.
add_executable(hw40_submission "${solution}")

# The original executables and P0 archive remain usable for paired comparisons.
add_executable(hw40_io_control src/io_control.cpp)
target_link_libraries(hw40_io_control PRIVATE hw40_core)
add_executable(hw40_p1 src/p1.cpp src/balanced.cpp)
target_link_libraries(hw40_p1 PRIVATE hw40_core)
set(p1_dir "${CMAKE_CURRENT_BINARY_DIR}/p1-1")
add_custom_command(OUTPUT "${p1_dir}/Solution.cpp" "${p1_dir}/huawei40-p1-1.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${p1_dir}" p1-1
    DEPENDS package_solution.py src/problem.hpp src/problem.cpp src/balanced.hpp
            src/balanced.cpp src/live.hpp src/submission.cpp
    VERBATIM)
add_executable(hw40_p1_submission "${p1_dir}/Solution.cpp")

add_library(hw40_search src/balanced.cpp src/p2.cpp)
target_link_libraries(hw40_search PUBLIC hw40_core)
add_executable(hw40_p2 src/p2_cli.cpp)
target_link_libraries(hw40_p2 PRIVATE hw40_search)
set(p2_dir "${CMAKE_CURRENT_BINARY_DIR}/p2")
add_custom_command(OUTPUT "${p2_dir}/Solution.cpp" "${p2_dir}/huawei40-p2.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${p2_dir}" p2
    DEPENDS package_solution.py src/problem.hpp src/problem.cpp src/balanced.hpp
            src/balanced.cpp src/live.hpp src/path_bound.hpp src/p2.hpp src/p2.cpp
            src/p2_submission.cpp
    VERBATIM)
add_executable(hw40_p2_submission "${p2_dir}/Solution.cpp")

add_library(hw40_cross src/p3.cpp)
target_link_libraries(hw40_cross PUBLIC hw40_search)
add_executable(hw40_p3 src/p3_cli.cpp)
target_link_libraries(hw40_p3 PRIVATE hw40_cross)
set(p3_dir "${CMAKE_CURRENT_BINARY_DIR}/p3")
add_custom_command(OUTPUT "${p3_dir}/Solution.cpp" "${p3_dir}/huawei40-p3.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${p3_dir}" p3
    DEPENDS package_solution.py src/problem.hpp src/problem.cpp src/balanced.hpp
            src/balanced.cpp src/live.hpp src/path_bound.hpp src/p2.hpp src/p2.cpp
            src/p3.hpp src/p3.cpp src/p3_submission.cpp
    VERBATIM)
add_executable(hw40_p3_submission "${p3_dir}/Solution.cpp")

set(fast_dir "${CMAKE_CURRENT_BINARY_DIR}/fast")
add_custom_command(OUTPUT "${fast_dir}/Solution.cpp" "${fast_dir}/huawei40-fast.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${fast_dir}" fast
    DEPENDS package_solution.py src/problem.hpp src/balanced.hpp src/balanced.cpp
            src/fast_submission.cpp
    VERBATIM)
add_executable(hw40_fast_submission "${fast_dir}/Solution.cpp")

set(wire_dir "${CMAKE_CURRENT_BINARY_DIR}/wire")
add_custom_command(OUTPUT "${wire_dir}/Solution.cpp" "${wire_dir}/huawei40-wire.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${wire_dir}" wire
    DEPENDS package_solution.py src/problem.hpp src/balanced.hpp src/balanced.cpp
            src/wire_submission.cpp
    VERBATIM)
add_executable(hw40_wire_submission "${wire_dir}/Solution.cpp")

set(p4_dir "${CMAKE_CURRENT_BINARY_DIR}/p4-0")
add_custom_command(OUTPUT "${p4_dir}/Solution.cpp" "${p4_dir}/huawei40-p4-0.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package_solution.py"
            "${p4_dir}" p4-0
    DEPENDS package_solution.py src/problem.hpp src/balanced.hpp src/balanced.cpp
            src/path_bound.hpp src/p2.hpp src/p2.cpp src/p3.hpp src/p3.cpp
            src/p4.hpp src/wire_submission.cpp
    VERBATIM)
add_executable(hw40_p4_submission "${p4_dir}/Solution.cpp")

enable_testing()
add_executable(hw40_p3_tests tests/test_p3.cpp)
target_link_libraries(hw40_p3_tests PRIVATE hw40_cross hw40_checks)
add_test(NAME p3_model COMMAND hw40_p3_tests)
add_executable(hw40_bound_tests tests/test_path_bound.cpp)
target_include_directories(hw40_bound_tests PRIVATE src)
add_test(NAME path_bound COMMAND hw40_bound_tests)
add_executable(hw40_p2_tests tests/test_p2.cpp)
target_link_libraries(hw40_p2_tests PRIVATE hw40_search hw40_checks)
add_test(NAME p2_model COMMAND hw40_p2_tests)
add_executable(hw40_p1_tests tests/test_p1.cpp src/balanced.cpp)
target_link_libraries(hw40_p1_tests PRIVATE hw40_checks)
add_test(NAME p1_model COMMAND hw40_p1_tests)
add_executable(hw40_tests tests/test_p0.cpp)
target_link_libraries(hw40_tests PRIVATE hw40_checks)
add_test(NAME model COMMAND hw40_tests)
add_test(NAME pdf_example COMMAND hw40_judge
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.in"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.out")
set_tests_properties(pdf_example PROPERTIES PASS_REGULAR_EXPRESSION "sum_D=8 max_C=5 max_F=2 V=15")
add_test(NAME live_sample COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.in"
    "$<TARGET_FILE:hw40_submission>")
set_tests_properties(live_sample PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "V_safe=15 score_vs_safe=1")
add_test(NAME protocol COMMAND "${CMAKE_COMMAND}" -E env
    "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}"
    "HW40_BUILD=$<TARGET_FILE_DIR:hw40_solver>" "HW40_ARCHIVE=${CMAKE_CURRENT_BINARY_DIR}"
    "${Python3_EXECUTABLE}" -B -m pytest -p no:cacheprovider --tb=short -q
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_p1.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_p2.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_p3.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fast.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wire.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_p4.py")
set_tests_properties(protocol PROPERTIES TIMEOUT 90)
add_test(NAME transport COMMAND "${CMAKE_COMMAND}" -E env
    "HW40_BUILD=$<TARGET_FILE_DIR:hw40_p1_submission>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_transport.py")
set_tests_properties(transport PROPERTIES TIMEOUT 20)
add_test(NAME p2_transport COMMAND "${CMAKE_COMMAND}" -E env
    "HW40_BUILD=$<TARGET_FILE_DIR:hw40_p2_submission>" "HW40_SOLVER=hw40_p2_submission"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_transport.py")
set_tests_properties(p2_transport PROPERTIES TIMEOUT 20)
add_test(NAME p3_transport COMMAND "${CMAKE_COMMAND}" -E env
    "HW40_BUILD=$<TARGET_FILE_DIR:hw40_p3_submission>" "HW40_SOLVER=hw40_p3_submission"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_transport.py")
set_tests_properties(p3_transport PROPERTIES TIMEOUT 20)
foreach(script IN ITEMS transport timeout)
    add_test(NAME fast_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_fast_submission>" "HW40_SOLVER=hw40_fast_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(fast_${script} PROPERTIES TIMEOUT 30)
    add_test(NAME wire_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_wire_submission>" "HW40_SOLVER=hw40_wire_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(wire_${script} PROPERTIES TIMEOUT 30)
    add_test(NAME p4_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_p4_submission>" "HW40_SOLVER=hw40_p4_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(p4_${script} PROPERTIES TIMEOUT 30)
endforeach()

# Fusion is a standalone translation unit. Test the same implementation shipped in the ZIP.
add_executable(hw40_fusion_submission fusion/Solution.cpp)
add_executable(hw40_fusion_tests fusion/test_fusion.cpp)
add_test(NAME fusion_prefix COMMAND hw40_fusion_tests)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/fusion/huawei40-fusion.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/package.py"
            "${CMAKE_CURRENT_BINARY_DIR}/fusion"
    DEPENDS fusion/Solution.cpp fusion/package.py VERBATIM)
add_custom_target(hw40_fusion_zip ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/fusion/huawei40-fusion.zip")
add_test(NAME fusion_copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/special/copy.in"
    "$<TARGET_FILE:hw40_fusion_submission>")
set_tests_properties(fusion_copy PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "VALID sum_D=156 max_C=151 max_F=1 V=308")
foreach(script IN ITEMS transport timeout)
    add_test(NAME fusion_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_fusion_submission>" "HW40_SOLVER=hw40_fusion_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(fusion_${script} PROPERTIES TIMEOUT 30)
endforeach()

include(duo/duo.cmake)
include(nova/nova.cmake)
include(duo_plus/duo_plus.cmake)
include(fgd/fgd.cmake)
include(gate/gate.cmake)
