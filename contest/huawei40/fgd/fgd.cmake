# Duo FGD is a standalone translation unit. Test the same implementation shipped in the ZIP.
add_executable(hw40_fgd_submission fgd/Solution.cpp)
add_executable(hw40_fgd_tests fgd/test_fgd.cpp)
add_test(NAME fgd_prefix COMMAND hw40_fgd_tests)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/fgd/huawei40-duo-fgd.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/fgd/package.py"
            "${CMAKE_CURRENT_BINARY_DIR}/fgd"
    DEPENDS fgd/Solution.cpp fgd/package.py VERBATIM)
add_custom_target(hw40_fgd_zip ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/fgd/huawei40-duo-fgd.zip")
add_test(NAME fgd_copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/special/copy.in"
    "$<TARGET_FILE:hw40_fgd_submission>")
set_tests_properties(fgd_copy PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "VALID sum_D=156 max_C=151 max_F=1 V=308")
foreach(script IN ITEMS transport timeout)
    add_test(NAME fgd_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_fgd_submission>" "HW40_SOLVER=hw40_fgd_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(fgd_${script} PROPERTIES TIMEOUT 30)
endforeach()

add_test(NAME fgd_invariants COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/fgd/check_invariants.py")
