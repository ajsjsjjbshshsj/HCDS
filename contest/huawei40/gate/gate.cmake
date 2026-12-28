# Duo Gate is a standalone translation unit. Test the same implementation shipped in the ZIP.
add_executable(hw40_gate_submission gate/Solution.cpp)
add_executable(hw40_gate_tests gate/test_gate.cpp)
add_test(NAME gate_prefix COMMAND hw40_gate_tests)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gate/huawei40-duo-gate.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/gate/package.py"
            "${CMAKE_CURRENT_BINARY_DIR}/gate"
    DEPENDS gate/Solution.cpp gate/package.py VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gate/huawei40-duo-gate5.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/gate/package.py"
            --keep-p5 "${CMAKE_CURRENT_BINARY_DIR}/gate"
    DEPENDS gate/Solution.cpp gate/package.py VERBATIM)
add_custom_target(hw40_gate_zip ALL DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/gate/huawei40-duo-gate.zip"
    "${CMAKE_CURRENT_BINARY_DIR}/gate/huawei40-duo-gate5.zip")
add_executable(hw40_gate5_tests gate/test_gate.cpp)
target_compile_definitions(hw40_gate5_tests PRIVATE GATE_FIVE=2)
add_test(NAME gate5_prefix COMMAND hw40_gate5_tests)
add_test(NAME gate5_invariants COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/fgd/check_invariants.py"
    --fgd "${CMAKE_CURRENT_BINARY_DIR}/gate/huawei40-duo-gate5.zip")
add_test(NAME gate_copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/special/copy.in"
    "$<TARGET_FILE:hw40_gate_submission>")
set_tests_properties(gate_copy PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "VALID sum_D=156 max_C=151 max_F=1 V=308")
foreach(script IN ITEMS transport timeout)
    add_test(NAME gate_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_gate_submission>" "HW40_SOLVER=hw40_gate_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(gate_${script} PROPERTIES TIMEOUT 30)
endforeach()

add_test(NAME gate_invariants COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/fgd/check_invariants.py"
    --fgd "${CMAKE_CURRENT_SOURCE_DIR}/gate/Solution.cpp")
