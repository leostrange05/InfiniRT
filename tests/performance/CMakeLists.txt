set(INFINI_RT_PERF_BACKEND_NAME "cpu")
if(WITH_NVIDIA)
    set(INFINI_RT_PERF_BACKEND_NAME "nvidia")
elseif(WITH_ILUVATAR)
    set(INFINI_RT_PERF_BACKEND_NAME "iluvatar")
elseif(WITH_HYGON)
    set(INFINI_RT_PERF_BACKEND_NAME "hygon")
elseif(WITH_METAX)
    set(INFINI_RT_PERF_BACKEND_NAME "metax")
elseif(WITH_MARS)
    set(INFINI_RT_PERF_BACKEND_NAME "mars")
elseif(WITH_MOORE)
    set(INFINI_RT_PERF_BACKEND_NAME "moore")
elseif(WITH_CAMBRICON)
    set(INFINI_RT_PERF_BACKEND_NAME "cambricon")
elseif(WITH_ASCEND)
    set(INFINI_RT_PERF_BACKEND_NAME "ascend")
endif()

# Exercise percentile reporting without requiring a GPU or management SDK.
add_executable(test_telemetry_perf_smoke perf_telemetry.cc perf_telemetry_stub.cc)
target_include_directories(test_telemetry_perf_smoke PRIVATE
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
target_compile_features(test_telemetry_perf_smoke PRIVATE cxx_std_17)
add_test(NAME test_telemetry_perf_smoke COMMAND test_telemetry_perf_smoke 3)
set_tests_properties(test_telemetry_perf_smoke PROPERTIES
    PASS_REGULAR_EXPRESSION "dual_device_sequential_batch count=3 p50_us=.* p95_us=.* p99_us=")

function(add_infini_rt_performance_test target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE infinirt)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target}
        PRIVATE "INFINI_RT_PERF_BACKEND_NAME=\"${INFINI_RT_PERF_BACKEND_NAME}\"")
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES LABELS performance)
endfunction()

add_infini_rt_performance_test(perf_runtime_dispatch perf_runtime_dispatch.cc)
add_infini_rt_performance_test(perf_memory perf_memory.cc)
add_infini_rt_performance_test(perf_tensor_view perf_tensor_view.cc)
add_infini_rt_performance_test(perf_tensor_view_footprint
                               perf_tensor_view_footprint.cc)

if(WITH_NVIDIA)
    add_executable(perf_telemetry perf_telemetry.cc)
    target_link_libraries(perf_telemetry PRIVATE infinirt)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME perf_telemetry COMMAND "${CMAKE_COMMAND}"
            "-DINFINI_RT_TEST_EXECUTABLE=$<TARGET_FILE:perf_telemetry>"
            "-DINFINI_RT_TEST_LIBRARY_DIR=$<TARGET_FILE_DIR:infinirt>"
            -P "${PROJECT_SOURCE_DIR}/tests/run_with_infinirt.cmake")
    else()
        add_test(NAME perf_telemetry COMMAND perf_telemetry)
    endif()
    set_tests_properties(perf_telemetry PROPERTIES LABELS performance)
endif()
