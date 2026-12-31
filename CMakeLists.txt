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

add_library(hcds_core
    cpp/src/dag.cpp
    cpp/src/processor_set.cpp
    cpp/src/network_topology.cpp
    cpp/src/event_queue.cpp
    cpp/src/link_reservation_table.cpp
    cpp/src/simulation_runtime.cpp
    cpp/src/communication_engine.cpp
    cpp/src/simulator.cpp
    cpp/src/fcfs_scheduler.cpp
    cpp/src/strict_fcfs.cpp
    cpp/src/scheduling_cost.cpp
    cpp/src/task_rank.cpp
    cpp/src/interval_calendar.cpp
    cpp/src/heft_scheduler.cpp
    cpp/src/cpop_scheduler.cpp
    cpp/src/tca_heft_scheduler.cpp
    cpp/src/sp_tca_heft_scheduler.cpp
    cpp/src/joint_placement.cpp
    cpp/src/schedule_diagnostics.cpp
)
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

add_executable(simulation_demo examples/simulation_demo.cpp)
target_link_libraries(simulation_demo PRIVATE hcds_core)
add_test(NAME simulation_demo COMMAND simulation_demo)

add_executable(tca_heft_demo examples/tca_heft_demo.cpp)
target_link_libraries(tca_heft_demo PRIVATE hcds_core)
add_test(NAME tca_heft_demo COMMAND tca_heft_demo)
set_tests_properties(tca_heft_demo PROPERTIES
    PASS_REGULAR_EXPRESSION "full,replay,task,4,3,1,,,,,,,6,16,17,10")

add_executable(step45_diagnostics examples/step45_diagnostics.cpp)
target_link_libraries(step45_diagnostics PRIVATE hcds_core)
add_executable(step51_ablation examples/step51_ablation.cpp)
target_link_libraries(step51_ablation PRIVATE hcds_core)
add_executable(step52_ablation examples/step52_ablation.cpp)
target_link_libraries(step52_ablation PRIVATE hcds_core)
target_include_directories(step52_ablation PRIVATE cpp/tests)
add_executable(step6_inputs examples/step6_inputs.cpp)
target_link_libraries(step6_inputs PRIVATE hcds_core)
add_executable(step6_experiment examples/step6_experiment.cpp)
target_include_directories(step6_experiment PRIVATE cpp/tests)
target_link_libraries(step6_experiment PRIVATE hcds_core)
add_test(NAME step6_smoke COMMAND step6_experiment "${CMAKE_CURRENT_BINARY_DIR}/step6-smoke" smoke --verify-only)
set_tests_properties(step6_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 88 inputs")
add_executable(step82_experiment examples/step82_experiment.cpp)
target_include_directories(step82_experiment PRIVATE cpp/tests cpp/src)
target_link_libraries(step82_experiment PRIVATE hcds_core)
add_test(NAME step82_smoke COMMAND step82_experiment "${CMAKE_CURRENT_BINARY_DIR}/step82-smoke" smoke)
set_tests_properties(step82_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 inputs, 20 variants each")
add_test(NAME step83_smoke COMMAND step82_experiment "${CMAKE_CURRENT_BINARY_DIR}/step83-smoke" smoke --step83)
set_tests_properties(step83_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 inputs, 36 variants each")
add_executable(step86_experiment examples/step86_experiment.cpp)
target_include_directories(step86_experiment PRIVATE cpp/tests cpp/src)
target_link_libraries(step86_experiment PRIVATE hcds_core)
set(STEP86_PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/examples/step86/public")
add_test(NAME step86_smoke COMMAND step86_experiment "${STEP86_PUBLIC}" "${CMAKE_CURRENT_BINARY_DIR}/step86-smoke" smoke)
set_tests_properties(step86_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 inputs, 9 methods each")
add_executable(hcds_step86_cases_tests cpp/tests/test_step86_cases.cpp)
target_include_directories(hcds_step86_cases_tests PRIVATE cpp/tests examples)
target_link_libraries(hcds_step86_cases_tests PRIVATE hcds_core)
add_test(NAME step86_cases COMMAND hcds_step86_cases_tests "${STEP86_PUBLIC}")
add_executable(hcds_step86_controls_tests cpp/tests/test_step86_controls.cpp)
target_include_directories(hcds_step86_controls_tests PRIVATE cpp/tests cpp/src examples)
target_link_libraries(hcds_step86_controls_tests PRIVATE hcds_core)
add_test(NAME step86_controls COMMAND hcds_step86_controls_tests)
add_executable(step85_calibration examples/step85_calibration.cpp)
target_include_directories(step85_calibration PRIVATE cpp/tests cpp/src)
target_link_libraries(step85_calibration PRIVATE hcds_core)
add_test(NAME step85_smoke COMMAND step82_experiment "${CMAKE_CURRENT_BINARY_DIR}/step85-smoke" smoke --step85)
set_tests_properties(step85_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 inputs, 64 variants each")
add_test(NAME step84_smoke COMMAND step82_experiment "${CMAKE_CURRENT_BINARY_DIR}/step84-smoke" smoke --step84)
set_tests_properties(step84_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 inputs, 44 variants each")
add_executable(hcds_step84_tests cpp/tests/test_step84.cpp)
target_link_libraries(hcds_step84_tests PRIVATE hcds_core)
target_include_directories(hcds_step84_tests PRIVATE examples cpp/src cpp/tests)
add_test(NAME step84_records COMMAND ${CMAKE_COMMAND}
    "-DPROGRAM=$<TARGET_FILE:hcds_step84_tests>"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/step84-records"
    "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/examples/step84"
    "-DRECORDS=local;upstream"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/check_records.cmake")
add_test(NAME step45_records COMMAND ${CMAKE_COMMAND}
    "-DPROGRAM=$<TARGET_FILE:step45_diagnostics>"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/step45"
    "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/examples/step45"
    "-DRECORDS=cases;tasks;inputs;hops;calendar"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/check_records.cmake")
add_test(NAME step51_records COMMAND ${CMAKE_COMMAND}
    "-DPROGRAM=$<TARGET_FILE:step51_ablation>"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/step51"
    "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/examples/step51"
    "-DRECORDS=runs;steps;pairs"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/check_records.cmake")
add_test(NAME step52_records COMMAND ${CMAKE_COMMAND}
    "-DPROGRAM=$<TARGET_FILE:step52_ablation>"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/step52-check"
    "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/examples/step52"
    "-DOPTIONS=--verify-only"
    "-DRECORDS=cases;counts;proofs"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/check_records.cmake")

foreach(suite IN ITEMS event_queue link_reservation simulation_runtime simulator fcfs strict_fcfs
                       scheduling_cost task_rank interval_calendar heft cpop tca_heft
                       tca_differential schedule_diagnostics joint_placement sp_tca_heft step6
                       step82_modes step82_audit step82_design
                       route_safety step83_audit step83_errors step83_modes window_scan step84_audit step85_gate step85_audit)
    add_executable(hcds_${suite}_tests cpp/tests/test_${suite}.cpp)
    target_link_libraries(hcds_${suite}_tests PRIVATE hcds_core)
    add_test(NAME ${suite} COMMAND hcds_${suite}_tests)
endforeach()
target_include_directories(hcds_simulation_runtime_tests PRIVATE cpp/src)
target_include_directories(hcds_schedule_diagnostics_tests PRIVATE examples)
target_include_directories(hcds_joint_placement_tests PRIVATE examples)
target_include_directories(hcds_sp_tca_heft_tests PRIVATE examples)
target_include_directories(hcds_step6_tests PRIVATE examples)
foreach(suite IN ITEMS step82_modes step82_audit step82_design)
    target_include_directories(hcds_${suite}_tests PRIVATE examples cpp/tests)
endforeach()
foreach(suite IN ITEMS route_safety step83_audit step83_errors step83_modes window_scan step84_audit step85_gate step85_audit)
    target_include_directories(hcds_${suite}_tests PRIVATE examples cpp/tests cpp/src)
endforeach()
set_tests_properties(simulator strict_fcfs PROPERTIES TIMEOUT 30)

add_executable(step87_experiment examples/step87_experiment.cpp)
target_include_directories(step87_experiment PRIVATE cpp/tests cpp/src)
target_link_libraries(step87_experiment PRIVATE hcds_core)
add_test(NAME step87_smoke COMMAND step87_experiment "${STEP86_PUBLIC}" "${CMAKE_CURRENT_BINARY_DIR}/step87-smoke" smoke)
set_tests_properties(step87_smoke PROPERTIES PASS_REGULAR_EXPRESSION "verified 3 development inputs, 13 methods")
add_executable(hcds_step87_replay_tests cpp/tests/test_step87_replay.cpp)
target_include_directories(hcds_step87_replay_tests PRIVATE examples)
target_link_libraries(hcds_step87_replay_tests PRIVATE hcds_core)
add_test(NAME step87_replay COMMAND hcds_step87_replay_tests)
