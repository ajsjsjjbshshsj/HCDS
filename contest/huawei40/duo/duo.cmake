# Duo is a standalone translation unit. Test the same implementation shipped in the ZIP.
add_executable(hw40_duo_submission duo/Solution.cpp)
add_executable(hw40_duo_tests duo/test_duo.cpp)
add_test(NAME duo_prefix COMMAND hw40_duo_tests)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/duo/huawei40-duo.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/duo/package.py"
            "${CMAKE_CURRENT_BINARY_DIR}/duo"
    DEPENDS duo/Solution.cpp duo/package.py VERBATIM)
add_custom_target(hw40_duo_zip ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/duo/huawei40-duo.zip")
add_test(NAME duo_copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/special/copy.in"
    "$<TARGET_FILE:hw40_duo_submission>")
set_tests_properties(duo_copy PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "VALID sum_D=156 max_C=151 max_F=1 V=308")
foreach(script IN ITEMS transport timeout)
    add_test(NAME duo_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_duo_submission>" "HW40_SOLVER=hw40_duo_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(duo_${script} PROPERTIES TIMEOUT 30)
endforeach()
