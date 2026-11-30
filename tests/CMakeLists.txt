if(INFINI_RT_BUILD_TESTING)

function(add_infini_rt_test target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE infinirt)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME ${target} COMMAND "${CMAKE_COMMAND}"
            "-DINFINI_RT_TEST_EXECUTABLE=$<TARGET_FILE:${target}>"
            "-DINFINI_RT_TEST_LIBRARY_DIR=$<TARGET_FILE_DIR:infinirt>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/run_with_infinirt.cmake")
    else()
        add_test(NAME ${target} COMMAND ${target})
    endif()
endfunction()

function(add_infini_rt_backend_runtime_test backend device_type runtime_header
         expect_async_memcpy_success supports_host_memory supports_async_memory
         supports_mem_get_info supports_memset_async supports_stream_wait_event
         supports_event supports_event_elapsed_time)
    string(TOLOWER "${backend}" backend_lower)
    set(target "test_${backend_lower}_runtime")
    add_infini_rt_test(${target} test_native_runtime.cc)
    target_compile_definitions(${target}
        PRIVATE
            "INFINI_RT_TEST_BACKEND_NAME=\"${backend}\""
            "INFINI_RT_TEST_DEVICE_TYPE=${device_type}"
            "INFINI_RT_TEST_RUNTIME_HEADER=\"${runtime_header}\""
            "INFINI_RT_TEST_EXPECT_ASYNC_MEMCPY_SUCCESS=${expect_async_memcpy_success}"
            "INFINI_RT_TEST_SUPPORTS_HOST_MEMORY=${supports_host_memory}"
            "INFINI_RT_TEST_SUPPORTS_ASYNC_MEMORY=${supports_async_memory}"
            "INFINI_RT_TEST_SUPPORTS_MEM_GET_INFO=${supports_mem_get_info}"
            "INFINI_RT_TEST_SUPPORTS_MEMSET_ASYNC=${supports_memset_async}"
            "INFINI_RT_TEST_SUPPORTS_STREAM_WAIT_EVENT=${supports_stream_wait_event}"
            "INFINI_RT_TEST_SUPPORTS_EVENT=${supports_event}"
            "INFINI_RT_TEST_SUPPORTS_EVENT_ELAPSED_TIME=${supports_event_elapsed_time}")
endfunction()

function(add_infini_rt_backend_graph_test backend device_type supports_graph_capture)
    string(TOLOWER "${backend}" backend_lower)
    set(target "test_${backend_lower}_graph")
    add_infini_rt_test(${target} test_native_graph.cc)
    target_compile_definitions(${target}
        PRIVATE
            "INFINI_RT_TEST_BACKEND_NAME=\"${backend}\""
            "INFINI_RT_TEST_DEVICE_TYPE=${device_type}"
            "INFINI_RT_TEST_SUPPORTS_GRAPH_CAPTURE=${supports_graph_capture}")
endfunction()

# Standalone telemetry fixtures compile telemetry.cc directly. The root build
# supplies global WITH_* definitions for the real backend, so remove every
# backend that is not explicitly requested by the fixture.
function(isolate_telemetry_mock_backends target)
    foreach(_backend CPU NVIDIA ILUVATAR HYGON THEAD METAX MARS CAMBRICON MOORE ASCEND)
        if(NOT _backend IN_LIST ARGN)
            if(MSVC)
                target_compile_options(${target} PRIVATE "/UWITH_${_backend}")
            else()
                target_compile_options(${target} PRIVATE "-UWITH_${_backend}")
            endif()
        endif()
    endforeach()
endfunction()

add_infini_rt_test(test_smoke test_smoke.cc)
add_infini_rt_test(test_telemetry test_telemetry.cc)
find_package(Threads REQUIRED)
if(WITH_HYGON AND INFINI_RT_RSMI_SDK_COMPATIBLE)
  foreach(_scope mock scope)
    add_executable(test_telemetry_hygon_${_scope} test_telemetry_hygon_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/hygon.cc)
    target_include_directories(test_telemetry_hygon_${_scope} BEFORE PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_mock ${INFINI_RT_RSMI_INCLUDE_DIR}
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    isolate_telemetry_mock_backends(test_telemetry_hygon_${_scope} HYGON)
    target_compile_definitions(test_telemetry_hygon_${_scope} PRIVATE WITH_HYGON=1 INFINI_RT_HAS_HYGON_RSMI=1)
    foreach(_feature NAME MEMORY_TOTAL MEMORY_USAGE COMPUTE MEMORY_BUSY CLOCK POWER POWER_CAP TEMPERATURE PCIE)
      if(INFINI_RT_RSMI_HAS_${_feature})
        target_compile_definitions(test_telemetry_hygon_${_scope} PRIVATE INFINI_RT_RSMI_HAS_${_feature}=1)
      endif()
    endforeach()
    if(_scope STREQUAL "mock")
      target_compile_definitions(test_telemetry_hygon_${_scope} PRIVATE INFINI_RT_HYGON_WHOLE_DEVICE_CONFIRMED=1)
    endif()
    target_compile_options(test_telemetry_hygon_${_scope} PRIVATE -UNDEBUG)
    target_link_libraries(test_telemetry_hygon_${_scope} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    add_test(NAME test_telemetry_hygon_${_scope} COMMAND test_telemetry_hygon_${_scope})
  endforeach()
  foreach(_case missing-library partition duplicate duplicate-runtime unmapped bad-memory bad-util missing-compute denied bad-pcie bad-clock bad-temperature)
    add_test(NAME test_telemetry_hygon_${_case} COMMAND test_telemetry_hygon_mock ${_case})
  endforeach()
endif()
if(_gpu_backend_count EQUAL 0)
  add_executable(test_telemetry_vendor_unavailable test_telemetry_vendor_unavailable.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry.cc)
  target_include_directories(test_telemetry_vendor_unavailable PRIVATE
    ${PROJECT_SOURCE_DIR}/tests ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
  isolate_telemetry_mock_backends(test_telemetry_vendor_unavailable MOORE METAX ILUVATAR)
  target_compile_definitions(test_telemetry_vendor_unavailable PRIVATE WITH_MOORE=1 WITH_METAX=1 WITH_ILUVATAR=1)
  target_compile_features(test_telemetry_vendor_unavailable PRIVATE cxx_std_17)
  add_test(NAME test_telemetry_vendor_unavailable COMMAND test_telemetry_vendor_unavailable)
endif()
if(WITH_MOORE AND INFINI_RT_MTML_SDK_COMPATIBLE)
    add_executable(test_telemetry_moore_mock test_telemetry_moore_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/moore.cc)
    target_include_directories(test_telemetry_moore_mock BEFORE PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_moore_mock ${INFINI_RT_MTML_INCLUDE_DIR}
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    isolate_telemetry_mock_backends(test_telemetry_moore_mock MOORE)
    target_compile_definitions(test_telemetry_moore_mock PRIVATE WITH_MOORE=1 INFINI_RT_HAS_MTML=1)
    if(INFINI_RT_MTML_HAS_UTILIZATION)
        target_compile_definitions(test_telemetry_moore_mock PRIVATE INFINI_RT_MTML_HAS_UTILIZATION=1)
    endif()
    target_link_libraries(test_telemetry_moore_mock PRIVATE Threads::Threads)
    target_compile_features(test_telemetry_moore_mock PRIVATE cxx_std_17)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(test_telemetry_moore_mock PRIVATE -UNDEBUG)
    endif()
    add_test(NAME test_telemetry_moore_mock COMMAND test_telemetry_moore_mock)
    add_test(NAME test_telemetry_moore_uuid_mismatch COMMAND test_telemetry_moore_mock mismatch)
    add_test(NAME test_telemetry_moore_missing_library COMMAND test_telemetry_moore_mock missing)
    add_test(NAME test_telemetry_moore_virtual COMMAND test_telemetry_moore_mock virtual)
    add_test(NAME test_telemetry_moore_mpc COMMAND test_telemetry_moore_mock mpc)
    add_test(NAME test_telemetry_moore_mpc_unknown COMMAND test_telemetry_moore_mock mpc-unknown)
    add_test(NAME test_telemetry_moore_bad_memory COMMAND test_telemetry_moore_mock bad-memory)
    add_test(NAME test_telemetry_moore_bad_link COMMAND test_telemetry_moore_mock bad-link)
    if(INFINI_RT_MTML_HAS_UTILIZATION)
        add_test(NAME test_telemetry_moore_bad_util COMMAND test_telemetry_moore_mock bad-util)
        add_test(NAME test_telemetry_moore_missing_util COMMAND test_telemetry_moore_mock missing-util)
    endif()
endif()
if(WITH_METAX AND INFINI_RT_MXSML_SDK_COMPATIBLE)
    add_executable(test_telemetry_metax_mock test_telemetry_metax_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/metax.cc)
    target_include_directories(test_telemetry_metax_mock BEFORE PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_metax_mock ${PROJECT_SOURCE_DIR}/tests/telemetry_moore_mock
        ${INFINI_RT_MXSML_INCLUDE_DIR} ${INFINI_RT_MXSML_EX_INCLUDE_DIR}
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    isolate_telemetry_mock_backends(test_telemetry_metax_mock METAX)
    target_compile_definitions(test_telemetry_metax_mock PRIVATE WITH_METAX=1 INFINI_RT_HAS_MXSML=1)
    if(INFINI_RT_MXSML_HAS_UTILIZATION)
        target_compile_definitions(test_telemetry_metax_mock PRIVATE INFINI_RT_MXSML_HAS_UTILIZATION=1)
    endif()
    if(INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT)
        target_compile_definitions(test_telemetry_metax_mock PRIVATE INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT=1)
        add_test(NAME test_telemetry_metax_missing_pcie COMMAND test_telemetry_metax_mock missing-pcie)
        add_test(NAME test_telemetry_metax_denied_pcie COMMAND test_telemetry_metax_mock denied-pcie)
    endif()
    target_link_libraries(test_telemetry_metax_mock PRIVATE Threads::Threads)
    target_compile_options(test_telemetry_metax_mock PRIVATE -UNDEBUG)
    add_test(NAME test_telemetry_metax_mock COMMAND test_telemetry_metax_mock)
    add_test(NAME test_telemetry_metax_virtual COMMAND test_telemetry_metax_mock virtual)
    add_test(NAME test_telemetry_metax_missing_library COMMAND test_telemetry_metax_mock missing)
    add_test(NAME test_telemetry_metax_bad_memory COMMAND test_telemetry_metax_mock bad-memory)
    add_test(NAME test_telemetry_metax_bad_link COMMAND test_telemetry_metax_mock bad-link)
    if(INFINI_RT_MXSML_HAS_UTILIZATION)
        add_test(NAME test_telemetry_metax_bad_util COMMAND test_telemetry_metax_mock bad-util)
        add_test(NAME test_telemetry_metax_missing_util COMMAND test_telemetry_metax_mock missing-util)
    endif()
endif()
if(WITH_ILUVATAR AND INFINI_RT_IXML_SDK_COMPATIBLE)
    add_executable(test_telemetry_iluvatar_mock test_telemetry_iluvatar_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/iluvatar.cc)
    target_include_directories(test_telemetry_iluvatar_mock BEFORE PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_mock ${INFINI_RT_IXML_INCLUDE_DIR}
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    isolate_telemetry_mock_backends(test_telemetry_iluvatar_mock ILUVATAR)
    target_compile_definitions(test_telemetry_iluvatar_mock PRIVATE WITH_ILUVATAR=1 INFINI_RT_HAS_IXML=1 INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED=1)
    if(INFINI_RT_IXML_HAS_UTILIZATION)
        target_compile_definitions(test_telemetry_iluvatar_mock PRIVATE INFINI_RT_IXML_HAS_UTILIZATION=1)
    endif()
    if(INFINI_RT_IXML_HAS_PCIE_THROUGHPUT)
        target_compile_definitions(test_telemetry_iluvatar_mock PRIVATE INFINI_RT_IXML_HAS_PCIE_THROUGHPUT=1)
        add_test(NAME test_telemetry_iluvatar_missing_pcie COMMAND test_telemetry_iluvatar_mock missing-pcie)
        add_test(NAME test_telemetry_iluvatar_denied_pcie COMMAND test_telemetry_iluvatar_mock denied-pcie)
    endif()
    target_link_libraries(test_telemetry_iluvatar_mock PRIVATE Threads::Threads)
    target_compile_options(test_telemetry_iluvatar_mock PRIVATE -UNDEBUG)
    add_test(NAME test_telemetry_iluvatar_mock COMMAND test_telemetry_iluvatar_mock)
    add_test(NAME test_telemetry_iluvatar_uuid_mismatch COMMAND test_telemetry_iluvatar_mock mismatch)
    add_test(NAME test_telemetry_iluvatar_missing_library COMMAND test_telemetry_iluvatar_mock missing)
    add_test(NAME test_telemetry_iluvatar_bad_memory COMMAND test_telemetry_iluvatar_mock bad-memory)
    add_test(NAME test_telemetry_iluvatar_bad_link COMMAND test_telemetry_iluvatar_mock bad-link)
    if(INFINI_RT_IXML_HAS_UTILIZATION)
        add_test(NAME test_telemetry_iluvatar_bad_util COMMAND test_telemetry_iluvatar_mock bad-util)
        add_test(NAME test_telemetry_iluvatar_missing_util COMMAND test_telemetry_iluvatar_mock missing-util)
    endif()
    add_executable(test_telemetry_iluvatar_scope test_telemetry_iluvatar_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/iluvatar.cc)
    target_include_directories(test_telemetry_iluvatar_scope BEFORE PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_mock ${INFINI_RT_IXML_INCLUDE_DIR}
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    isolate_telemetry_mock_backends(test_telemetry_iluvatar_scope ILUVATAR)
    target_compile_definitions(test_telemetry_iluvatar_scope PRIVATE WITH_ILUVATAR=1 INFINI_RT_HAS_IXML=1)
    target_link_libraries(test_telemetry_iluvatar_scope PRIVATE Threads::Threads)
    target_compile_options(test_telemetry_iluvatar_scope PRIVATE -UNDEBUG)
    add_test(NAME test_telemetry_iluvatar_scope COMMAND test_telemetry_iluvatar_scope)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The old-library fixture shadows libinfinirt via LD_LIBRARY_PATH. This
    # regression test verifies the test runner still loads the build's library.
    add_library(test_telemetry_old_infinirt SHARED telemetry_old_infinirt.cc)
    set_target_properties(test_telemetry_old_infinirt PROPERTIES
        OUTPUT_NAME infinirt
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/telemetry_old")
    add_test(NAME test_telemetry_library_selection COMMAND "${CMAKE_COMMAND}"
        "-DINFINI_RT_TEST_EXECUTABLE=$<TARGET_FILE:test_telemetry>"
        "-DINFINI_RT_TEST_LIBRARY_DIR=$<TARGET_FILE_DIR:infinirt>"
        "-DINFINI_RT_TEST_OLD_LIBRARY_DIR=$<TARGET_FILE_DIR:test_telemetry_old_infinirt>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/test_library_selection.cmake")
endif()
if(WITH_CPU)
    target_compile_definitions(test_telemetry PRIVATE INFINI_RT_TEST_WITH_CPU=1)
endif()
if(WITH_ASCEND)
    target_compile_definitions(test_telemetry PRIVATE INFINI_RT_TEST_WITH_ASCEND=1)
endif()

# Compile the production adapter against a small controlled SDK/loader fixture.
# The fixture is test-only and never participates in the installed library.
add_executable(test_telemetry_mock test_telemetry_mock.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry/nvidia.cc)
target_include_directories(test_telemetry_mock PRIVATE
    ${PROJECT_SOURCE_DIR}/tests/telemetry_mock ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
isolate_telemetry_mock_backends(test_telemetry_mock NVIDIA)
target_compile_definitions(test_telemetry_mock PRIVATE
    WITH_NVIDIA=1 INFINI_RT_HAS_NVML=1)
target_compile_features(test_telemetry_mock PRIVATE cxx_std_17)
target_link_libraries(test_telemetry_mock PRIVATE Threads::Threads)
add_test(NAME test_telemetry_mock COMMAND test_telemetry_mock)
add_test(NAME test_telemetry_missing_library COMMAND test_telemetry_mock missing)
add_test(NAME test_telemetry_init_failure COMMAND test_telemetry_mock init-failure)
add_test(NAME test_telemetry_uuid_mismatch COMMAND test_telemetry_mock mismatch)
add_test(NAME test_telemetry_power_limit COMMAND test_telemetry_mock power-limit)
add_test(NAME test_telemetry_concurrent_first COMMAND test_telemetry_mock concurrent-first)
add_test(NAME test_telemetry_bad_util COMMAND test_telemetry_mock bad-util)
add_test(NAME test_telemetry_bad_memory COMMAND test_telemetry_mock bad-memory)
foreach(_case non-mig non-mig-mismatch mig-permission link-missing link-permission link-gen1 link-gen2 link-gen3 link-gen5 link-gen6 link-zero pcie-missing pcie-permission pcie-zero)
    add_test(NAME test_telemetry_${_case} COMMAND test_telemetry_mock ${_case})
endforeach()
add_executable(test_telemetry_no_nvml test_telemetry_no_nvml.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry.cc)
target_include_directories(test_telemetry_no_nvml PRIVATE ${PROJECT_SOURCE_DIR}/tests/telemetry_mock ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
isolate_telemetry_mock_backends(test_telemetry_no_nvml NVIDIA)
target_compile_definitions(test_telemetry_no_nvml PRIVATE WITH_NVIDIA=1)
target_compile_features(test_telemetry_no_nvml PRIVATE cxx_std_17)
add_test(NAME test_telemetry_no_nvml COMMAND test_telemetry_no_nvml)
# Test the Ascend adapter's mapping and per-metric failure logic with a small
# fixture. Real SDK types are checked separately by the Ascend CMake probe.
add_executable(test_telemetry_ascend_mock test_telemetry_ascend_mock.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry.cc
    ${PROJECT_SOURCE_DIR}/src/telemetry/ascend.cc)
target_include_directories(test_telemetry_ascend_mock PRIVATE
    ${PROJECT_SOURCE_DIR}/tests/telemetry_ascend_mock
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
isolate_telemetry_mock_backends(test_telemetry_ascend_mock ASCEND)
target_compile_definitions(test_telemetry_ascend_mock PRIVATE
    WITH_ASCEND=1 INFINI_RT_HAS_ASCEND_DCMI=1 INFINI_RT_DCMI_HAS_UTILIZATION=1
    INFINI_RT_DCMI_HAS_HBM=1 INFINI_RT_DCMI_HAS_HBM_CAPACITY=1 INFINI_RT_DCMI_HAS_CHIP_INFO=1 INFINI_RT_DCMI_HAS_PCIE_INFO=1 INFINI_RT_DCMI_HAS_FREQUENCY=1
    INFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED=1 INFINI_RT_ASCEND_HBM_BANDWIDTH_SCOPE_CONFIRMED=1)
target_compile_features(test_telemetry_ascend_mock PRIVATE cxx_std_17)
add_test(NAME test_telemetry_ascend_mock COMMAND test_telemetry_ascend_mock)
foreach(_case missing mismatch missing_power tempfail bad_util missing_hbm hbm_zero hbm_overused hbm_overflow hbm_full hbm_failure)
    add_test(NAME test_telemetry_ascend_${_case} COMMAND test_telemetry_ascend_mock ${_case})
endforeach()
foreach(_gate whole bandwidth)
    add_executable(test_telemetry_ascend_${_gate}_scope test_telemetry_ascend_mock.cc
        ${PROJECT_SOURCE_DIR}/src/telemetry.cc ${PROJECT_SOURCE_DIR}/src/telemetry/ascend.cc)
    target_include_directories(test_telemetry_ascend_${_gate}_scope PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/telemetry_ascend_mock
        ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/generated/include)
    target_compile_features(test_telemetry_ascend_${_gate}_scope PRIVATE cxx_std_17)
    isolate_telemetry_mock_backends(test_telemetry_ascend_${_gate}_scope ASCEND)
    target_compile_definitions(test_telemetry_ascend_${_gate}_scope PRIVATE
        WITH_ASCEND=1 INFINI_RT_HAS_ASCEND_DCMI=1 INFINI_RT_DCMI_HAS_UTILIZATION=1
        INFINI_RT_DCMI_HAS_HBM=1 INFINI_RT_DCMI_HAS_HBM_CAPACITY=1 INFINI_RT_DCMI_HAS_CHIP_INFO=1 INFINI_RT_DCMI_HAS_PCIE_INFO=1
        INFINI_RT_DCMI_HAS_FREQUENCY=1)
    if(_gate STREQUAL "bandwidth")
        target_compile_definitions(test_telemetry_ascend_${_gate}_scope PRIVATE INFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED=1)
        add_test(NAME test_telemetry_ascend_bandwidth_scope COMMAND test_telemetry_ascend_${_gate}_scope bandwidth_scope)
    else()
        add_test(NAME test_telemetry_ascend_whole_scope COMMAND test_telemetry_ascend_${_gate}_scope scope)
    endif()
endforeach()
add_infini_rt_test(test_core test_core.cc)
add_infini_rt_test(test_device_guard test_device_guard.cc)
add_infini_rt_test(test_small_vector test_small_vector.cc)
add_infini_rt_test(test_metadata_view test_metadata_view.cc)
add_infini_rt_test(test_shape_strides_storage test_shape_strides_storage.cc)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_infini_rt_test(test_tensor_view_allocations
                       test_tensor_view_allocations.cc)
endif()

set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND OFF)

if(WITH_CPU)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        CPU infini::rt::Device::Type::kCpu infini/rt/cpu/runtime_.h
        0 1 0 1 0 1 1 1)
endif()

if(WITH_NVIDIA)
    add_infini_rt_test(test_telemetry_current_device
                       test_telemetry_current_device.cc)
    set_tests_properties(test_telemetry_current_device PROPERTIES
                         SKIP_REGULAR_EXPRESSION "SKIP:")
    if(NOT INFINI_RT_ENABLE_NVML OR NOT INFINI_RT_NVML_INCLUDE_DIR OR
       NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_infini_rt_test(test_telemetry_no_nvml_integration
                           test_telemetry_no_nvml_integration.cc)
        set_tests_properties(test_telemetry_no_nvml_integration PROPERTIES
                             SKIP_REGULAR_EXPRESSION "SKIP:")
    endif()
    add_infini_rt_test(test_reusable_memory_pool_capture
                      test_reusable_memory_pool_capture.cc)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        NVIDIA infini::rt::Device::Type::kNvidia
        infini/rt/nvidia/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        NVIDIA infini::rt::Device::Type::kNvidia 1)
endif()

if(WITH_ILUVATAR)
    add_infini_rt_test(test_telemetry_iluvatar_current_device test_telemetry_current_device.cc)
    target_compile_definitions(test_telemetry_iluvatar_current_device PRIVATE INFINI_RT_TELEMETRY_DEVICE_TYPE=infini::rt::Device::Type::kIluvatar)
    set_tests_properties(test_telemetry_iluvatar_current_device PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        ILUVATAR infini::rt::Device::Type::kIluvatar
        infini/rt/iluvatar/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        ILUVATAR infini::rt::Device::Type::kIluvatar 1)
endif()

if(WITH_HYGON)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        HYGON infini::rt::Device::Type::kHygon
        infini/rt/hygon/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        HYGON infini::rt::Device::Type::kHygon 1)
endif()

if(WITH_THEAD)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        THEAD infini::rt::Device::Type::kThead
        infini/rt/thead/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        THEAD infini::rt::Device::Type::kThead 1)
endif()

if(WITH_METAX)
    add_infini_rt_test(test_telemetry_metax_current_device test_telemetry_current_device.cc)
    target_compile_definitions(test_telemetry_metax_current_device PRIVATE INFINI_RT_TELEMETRY_DEVICE_TYPE=infini::rt::Device::Type::kMetax)
    set_tests_properties(test_telemetry_metax_current_device PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        METAX infini::rt::Device::Type::kMetax
        infini/rt/metax/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        METAX infini::rt::Device::Type::kMetax 1)
endif()

if(WITH_MARS)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        MARS infini::rt::Device::Type::kMars
        infini/rt/mars/runtime_.h
        1 1 1 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        MARS infini::rt::Device::Type::kMars 1)
endif()

if(WITH_MOORE)
    add_infini_rt_test(test_telemetry_moore_current_device test_telemetry_current_device.cc)
    target_compile_definitions(test_telemetry_moore_current_device PRIVATE INFINI_RT_TELEMETRY_DEVICE_TYPE=infini::rt::Device::Type::kMoore)
    set_tests_properties(test_telemetry_moore_current_device PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        MOORE infini::rt::Device::Type::kMoore
        infini/rt/moore/runtime_.h
        1 1 0 1 1 1 1 1)
    add_infini_rt_backend_graph_test(
        MOORE infini::rt::Device::Type::kMoore 1)
endif()

if(WITH_CAMBRICON)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        CAMBRICON infini::rt::Device::Type::kCambricon
        infini/rt/cambricon/runtime_.h
        1 0 0 0 1 0 0 0)
    add_infini_rt_backend_graph_test(
        CAMBRICON infini::rt::Device::Type::kCambricon 1)
endif()

if(WITH_ASCEND)
    set(INFINI_RT_TEST_HAS_RUNTIME_BACKEND ON)
    add_infini_rt_backend_runtime_test(
        ASCEND infini::rt::Device::Type::kAscend
        infini/rt/ascend/runtime_.h
        1 0 0 0 1 0 0 0)
    add_infini_rt_backend_graph_test(
        ASCEND infini::rt::Device::Type::kAscend 1)
endif()

if(INFINI_RT_TEST_HAS_RUNTIME_BACKEND)
    add_infini_rt_test(test_runtime_dispatch test_runtime_dispatch.cc)

    if(WITH_CPU)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_CPU=1)
    endif()
    if(WITH_NVIDIA)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_NVIDIA=1)
    endif()
    if(WITH_ILUVATAR)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_ILUVATAR=1)
    endif()
    if(WITH_HYGON)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_HYGON=1)
    endif()
    if(WITH_THEAD)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_THEAD=1)
    endif()
    if(WITH_METAX)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_METAX=1)
    endif()
    if(WITH_MARS)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_MARS=1)
    endif()
    if(WITH_MOORE)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_MOORE=1)
    endif()
    if(WITH_CAMBRICON)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_CAMBRICON=1)
    endif()
    if(WITH_ASCEND)
        target_compile_definitions(test_runtime_dispatch
                                   PRIVATE INFINI_RT_TEST_WITH_ASCEND=1)
    endif()
endif()

set(INFINI_RT_TEST_INSTALL_PREFIX
    "${CMAKE_CURRENT_BINARY_DIR}/install_consumer_prefix")
set(INFINI_RT_TEST_CONSUMER_BINARY
    "${CMAKE_CURRENT_BINARY_DIR}/install_consumer_build")
string(JOIN "," INFINI_RT_TEST_EXPECTED_BACKENDS
       ${INFINI_RT_PUBLIC_HEADER_DEVICES})
set(INFINI_RT_TEST_CONSUMER_BACKEND NONE)
set(INFINI_RT_TEST_CUDATOOLKIT_ROOT "${CUDAToolkit_ROOT}")
set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE "")
set(INFINI_RT_TEST_BACKEND_ROOT "")

if(NOT INFINI_RT_TEST_CUDATOOLKIT_ROOT AND CUDAToolkit_ROOT_DIR)
    set(INFINI_RT_TEST_CUDATOOLKIT_ROOT "${CUDAToolkit_ROOT_DIR}")
endif()

if(WITH_NVIDIA)
    set(INFINI_RT_TEST_CONSUMER_BACKEND NVIDIA)
elseif(WITH_ILUVATAR)
    set(INFINI_RT_TEST_CONSUMER_BACKEND ILUVATAR)
elseif(WITH_HYGON)
    set(INFINI_RT_TEST_CONSUMER_BACKEND HYGON)
    if(NOT INFINI_RT_TEST_CUDATOOLKIT_ROOT)
        set(INFINI_RT_TEST_CUDATOOLKIT_ROOT "${HYGON_CUDA_ROOT}")
    endif()
elseif(WITH_THEAD)
    set(INFINI_RT_TEST_CONSUMER_BACKEND THEAD)
    if(NOT INFINI_RT_TEST_CUDATOOLKIT_ROOT)
        set(INFINI_RT_TEST_CUDATOOLKIT_ROOT "${THEAD_CUDA_ROOT}")
    endif()
elseif(WITH_METAX)
    set(INFINI_RT_TEST_CONSUMER_BACKEND METAX)
    set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE InfiniRT_METAX_ROOT)
    set(INFINI_RT_TEST_BACKEND_ROOT "${MACA_PATH}")
elseif(WITH_MARS)
    set(INFINI_RT_TEST_CONSUMER_BACKEND MARS)
    set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE InfiniRT_MARS_ROOT)
    set(INFINI_RT_TEST_BACKEND_ROOT "${HPCC_PATH}")
elseif(WITH_MOORE)
    set(INFINI_RT_TEST_CONSUMER_BACKEND MOORE)
    set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE InfiniRT_MOORE_ROOT)
    set(INFINI_RT_TEST_BACKEND_ROOT "${MUSA_ROOT}")
elseif(WITH_CAMBRICON)
    set(INFINI_RT_TEST_CONSUMER_BACKEND CAMBRICON)
    set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE InfiniRT_CAMBRICON_ROOT)
    set(INFINI_RT_TEST_BACKEND_ROOT "${NEUWARE_HOME}")
elseif(WITH_ASCEND)
    set(INFINI_RT_TEST_CONSUMER_BACKEND ASCEND)
    set(INFINI_RT_TEST_BACKEND_ROOT_VARIABLE InfiniRT_ASCEND_ROOT)
    set(INFINI_RT_TEST_BACKEND_ROOT "${ASCEND_HOME}")
elseif(WITH_CPU)
    set(INFINI_RT_TEST_CONSUMER_BACKEND CPU)
endif()

set(INFINI_RT_TEST_INSTALL_COMMAND
    "${CMAKE_COMMAND}" --install "${CMAKE_BINARY_DIR}"
    --prefix "${INFINI_RT_TEST_INSTALL_PREFIX}")
if(CMAKE_CONFIGURATION_TYPES)
    list(APPEND INFINI_RT_TEST_INSTALL_COMMAND --config "$<CONFIG>")
endif()
add_test(NAME test_install COMMAND ${INFINI_RT_TEST_INSTALL_COMMAND})
set_tests_properties(test_install PROPERTIES FIXTURES_SETUP infini_rt_install)

add_test(
    NAME test_install_consumer
    COMMAND "${CMAKE_COMMAND}"
            "-DINFINI_RT_INSTALL_PREFIX=${INFINI_RT_TEST_INSTALL_PREFIX}"
            "-DINFINI_RT_REQUIRED_VERSION=${PROJECT_VERSION}"
            "-DINFINI_RT_EXPECTED_BACKENDS=${INFINI_RT_TEST_EXPECTED_BACKENDS}"
            "-DINFINI_RT_CONSUMER_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/install_consumer"
            "-DINFINI_RT_CONSUMER_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/install_consumer_smoke.cc"
            "-DINFINI_RT_CONSUMER_BINARY=${INFINI_RT_TEST_CONSUMER_BINARY}"
            "-DINFINI_RT_CMAKE_GENERATOR=${CMAKE_GENERATOR}"
            "-DINFINI_RT_CMAKE_GENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"
            "-DINFINI_RT_CMAKE_GENERATOR_TOOLSET=${CMAKE_GENERATOR_TOOLSET}"
            "-DINFINI_RT_CMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
            "-DINFINI_RT_BUILD_CONFIG=$<CONFIG>"
            "-DINFINI_RT_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DINFINI_RT_CMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
            "-DINFINI_RT_CTEST_COMMAND=${CMAKE_CTEST_COMMAND}"
            "-DINFINI_RT_CUDATOOLKIT_ROOT=${INFINI_RT_TEST_CUDATOOLKIT_ROOT}"
            "-DINFINI_RT_BACKEND_ROOT_VARIABLE=${INFINI_RT_TEST_BACKEND_ROOT_VARIABLE}"
            "-DINFINI_RT_BACKEND_ROOT=${INFINI_RT_TEST_BACKEND_ROOT}"
            "-DINFINI_RT_CONSUMER_BACKEND=${INFINI_RT_TEST_CONSUMER_BACKEND}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/compile_install_consumer.cmake")
set_tests_properties(test_install_consumer PROPERTIES
    FIXTURES_REQUIRED infini_rt_install)

endif()

if(INFINI_RT_BUILD_PERFORMANCE_TESTING)
    add_subdirectory(performance)
endif()
