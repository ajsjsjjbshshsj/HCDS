# Duo Plus is a standalone translation unit. Test the same implementation shipped in the ZIP.
add_executable(hw40_duo_plus_submission duo_plus/Solution.cpp)
add_executable(hw40_duo_plus_tests duo_plus/test_duo_plus.cpp)
add_test(NAME duo_plus_search COMMAND hw40_duo_plus_tests)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/duo_plus/huawei40-duo-plus.zip"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/duo_plus/package.py"
            "${CMAKE_CURRENT_BINARY_DIR}/duo_plus"
    DEPENDS duo_plus/Solution.cpp duo_plus/package.py VERBATIM)
add_custom_target(hw40_duo_plus_zip ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/duo_plus/huawei40-duo-plus.zip")
add_test(NAME duo_plus_copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
    "$<TARGET_FILE:hw40_judge>" "${CMAKE_CURRENT_SOURCE_DIR}/fusion/special/copy.in"
    "$<TARGET_FILE:hw40_duo_plus_submission>")
set_tests_properties(duo_plus_copy PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "VALID sum_D=156 max_C=151 max_F=1 V=308")
foreach(script IN ITEMS transport timeout)
    add_test(NAME duo_plus_${script} COMMAND "${CMAKE_COMMAND}" -E env
        "HW40_BUILD=$<TARGET_FILE_DIR:hw40_duo_plus_submission>" "HW40_SOLVER=hw40_duo_plus_submission"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${script}.py")
    set_tests_properties(duo_plus_${script} PROPERTIES TIMEOUT 30)
endforeach()
add_test(NAME duo_plus_online_source COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/duo_plus/check_online.py"
    --plus "${CMAKE_CURRENT_BINARY_DIR}/duo_plus/huawei40-duo-plus.zip")
