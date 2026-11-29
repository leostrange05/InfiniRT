add_library(infinirt SHARED)
add_library(InfiniRT::infinirt ALIAS infinirt)

function(_infinirt_use_backend_runtime include_dirs link_libraries)
    add_library(InfiniRT::BackendRuntime INTERFACE IMPORTED GLOBAL)
    if(include_dirs)
        set_target_properties(InfiniRT::BackendRuntime PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${include_dirs}")
    endif()
    set_target_properties(InfiniRT::BackendRuntime PROPERTIES
        INTERFACE_LINK_LIBRARIES "${link_libraries}")
    target_link_libraries(infinirt PUBLIC InfiniRT::BackendRuntime)
endfunction()

file(GLOB BASE_SRCS CONFIGURE_DEPENDS "*.cc")
target_sources(infinirt PRIVATE
    ${BASE_SRCS}
    ${PROJECT_SOURCE_DIR}/generated/src/runtime_dispatch.cc)

# NVML is an optional, private runtime-loaded dependency. Its headers are
# needed only to compile the NVIDIA adapter; no NVML library is linked.
if(WITH_NVIDIA AND INFINI_RT_ENABLE_NVML AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_path(INFINI_RT_NVML_INCLUDE_DIR nvml.h
        HINTS ${CUDAToolkit_INCLUDE_DIRS})
    if(INFINI_RT_NVML_INCLUDE_DIR)
        target_sources(infinirt PRIVATE telemetry/nvidia.cc)
        target_include_directories(infinirt PRIVATE ${INFINI_RT_NVML_INCLUDE_DIR})
        target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_NVML=1)
        target_link_libraries(infinirt PRIVATE ${CMAKE_DL_LIBS})
        message(STATUS "InfiniRT telemetry: NVML adapter enabled")
    else()
        message(STATUS "InfiniRT telemetry: nvml.h not found; NVIDIA telemetry unavailable")
    endif()
endif()

if(WITH_CPU)
    target_compile_definitions(infinirt PUBLIC WITH_CPU=1)

    find_package(OpenMP REQUIRED)
    target_link_libraries(infinirt PRIVATE OpenMP::OpenMP_CXX)
endif()

if(WITH_NVIDIA)
    enable_language(CUDA)

    target_compile_definitions(infinirt PUBLIC WITH_NVIDIA=1)

    find_package(CUDAToolkit REQUIRED)
    target_link_libraries(infinirt PUBLIC CUDA::cudart)

    set_target_properties(infinirt PROPERTIES
        CUDA_STANDARD 17
        CUDA_STANDARD_REQUIRED ON
    )
endif()

if(WITH_ILUVATAR)
    enable_language(CUDA)

    target_compile_definitions(infinirt PUBLIC WITH_ILUVATAR=1)

    find_package(CUDAToolkit REQUIRED)
    target_link_libraries(infinirt PUBLIC CUDA::cudart)

    set_target_properties(infinirt PROPERTIES
        CUDA_STANDARD 17
        CUDA_STANDARD_REQUIRED ON
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # api.h is the header supplied by Deep-Spark/go-ixml. Do not search for
        # such a generic filename implicitly; users can pass this cache path.
        find_path(INFINI_RT_IXML_INCLUDE_DIR NAMES ixml.h
            HINTS ${CUDAToolkit_INCLUDE_DIRS})
        if(INFINI_RT_IXML_INCLUDE_DIR)
            include(CheckCXXSourceCompiles)
            set(_infinirt_saved_required_includes "${CMAKE_REQUIRED_INCLUDES}")
            set(CMAKE_REQUIRED_INCLUDES "${CUDAToolkit_INCLUDE_DIRS};${INFINI_RT_IXML_INCLUDE_DIR}")
            unset(INFINI_RT_IXML_SDK_COMPATIBLE CACHE)
            check_cxx_source_compiles("#include <cuda_runtime_api.h>
#if __has_include(<ixml.h>)
#include <ixml.h>
#else
#include <api.h>
#endif
int main() { cudaDeviceProp p{}; (void)p.uuid.bytes[0]; nvmlMemory_t m{}; (void)m.free;
using A=decltype(&nvmlInit_v2); using B=decltype(&nvmlDeviceGetHandleByPciBusId_v2);
using C=decltype(&nvmlDeviceGetMemoryInfo); using D=decltype(&nvmlDeviceGetUUID);
using E=decltype(&nvmlDeviceGetName); using F=decltype(&nvmlDeviceGetPowerUsage);
using G=decltype(&nvmlDeviceGetTemperature); using H=decltype(&nvmlDeviceGetClockInfo);
using I=decltype(&nvmlDeviceGetCurrPcieLinkGeneration); using J=decltype(&nvmlDeviceGetCurrPcieLinkWidth);
return sizeof(A)+sizeof(B)+sizeof(C)+sizeof(D)+sizeof(E)+sizeof(F)+sizeof(G)+sizeof(H)+sizeof(I)+sizeof(J)==0; }" INFINI_RT_IXML_SDK_COMPATIBLE)
            unset(INFINI_RT_IXML_HAS_UTILIZATION CACHE)
            check_cxx_source_compiles("#if __has_include(<ixml.h>)
#include <ixml.h>
#else
#include <api.h>
#endif
int main() { nvmlUtilization_t u{}; (void)u.gpu; (void)u.memory; using F=decltype(&nvmlDeviceGetUtilizationRates); return sizeof(F)==0; }" INFINI_RT_IXML_HAS_UTILIZATION)
            unset(INFINI_RT_IXML_HAS_PCIE_THROUGHPUT CACHE)
            check_cxx_source_compiles("#if __has_include(<ixml.h>)
#include <ixml.h>
#else
#include <api.h>
#endif
int main() { using F=decltype(&nvmlDeviceGetPcieThroughput); auto a=NVML_PCIE_UTIL_TX_BYTES; auto b=NVML_PCIE_UTIL_RX_BYTES; return sizeof(F)+a+b==0; }" INFINI_RT_IXML_HAS_PCIE_THROUGHPUT)
            set(CMAKE_REQUIRED_INCLUDES "${_infinirt_saved_required_includes}")
            if(INFINI_RT_IXML_SDK_COMPATIBLE)
                target_sources(infinirt PRIVATE telemetry/iluvatar.cc)
                target_include_directories(infinirt PRIVATE "${INFINI_RT_IXML_INCLUDE_DIR}")
                target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_IXML=1)
                if(INFINI_RT_IXML_HAS_UTILIZATION)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_IXML_HAS_UTILIZATION=1)
                endif()
                if(INFINI_RT_IXML_HAS_PCIE_THROUGHPUT)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_IXML_HAS_PCIE_THROUGHPUT=1)
                endif()
                if(INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED=1)
                endif()
                target_link_libraries(infinirt PRIVATE ${CMAKE_DL_LIBS})
                message(STATUS "InfiniRT telemetry: IXML adapter enabled (not hardware verified)")
                if(NOT INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED)
                    message(STATUS "InfiniRT telemetry: IXML queries fail closed until whole-device scope is confirmed")
                endif()
            else()
                message(STATUS "InfiniRT telemetry: IXML/CoreX declarations incomplete")
            endif()
        endif()
    endif()
endif()

if(WITH_HYGON)
    enable_language(CUDA)

    target_compile_definitions(infinirt PUBLIC WITH_HYGON=1)

    find_package(CUDAToolkit REQUIRED)
    target_link_libraries(infinirt PUBLIC CUDA::cudart)

    # The public Hygon driver header exposes cuModuleLoadData, cuLaunchKernel
    # and the other driver entry points, which live in the CUDA driver
    # library, not in cudart. FindCUDAToolkit does not provide CUDA::cuda for
    # every DTK layout, so locate the library here and carry it through
    # InfiniRT::BackendRuntime: the package config re-finds it on the
    # consumer's machine, and the install-consumer test links it by
    # referencing the driver entry points.
    find_library(HYGON_CUDA_DRIVER_LIBRARY
        NAMES cuda
        HINTS "${HYGON_CUDA_ROOT}/lib64/stubs" "${HYGON_CUDA_ROOT}/lib64")
    if(NOT HYGON_CUDA_DRIVER_LIBRARY)
        message(FATAL_ERROR
                "The Hygon CUDA driver library (libcuda) was not found under "
                "'${HYGON_CUDA_ROOT}'. It provides the driver entry points of "
                "the public Hygon driver header.")
    endif()
    _infinirt_use_backend_runtime("" "${HYGON_CUDA_DRIVER_LIBRARY}")

    set_target_properties(infinirt PROPERTIES
        CUDA_STANDARD 17
        CUDA_STANDARD_REQUIRED ON
    )
endif()

if(WITH_THEAD)
    enable_language(CUDA)

    target_compile_definitions(infinirt PUBLIC WITH_THEAD=1)

    find_package(CUDAToolkit REQUIRED)
    target_link_libraries(infinirt PUBLIC CUDA::cudart)

    set_target_properties(infinirt PROPERTIES
        CUDA_STANDARD 17
        CUDA_STANDARD_REQUIRED ON
    )
endif()

if(WITH_METAX)
    target_compile_definitions(infinirt PRIVATE WITH_METAX=1)
    _infinirt_use_backend_runtime(
        "${MACA_PATH}/include"
        "${MACA_RUNTIME_LIB}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_path(INFINI_RT_MXSML_INCLUDE_DIR MxSml.h HINTS "${MACA_PATH}/include" "/opt/mxdriver/include")
        find_path(INFINI_RT_MXSML_EX_INCLUDE_DIR MxSmlExtension.h HINTS "${MACA_PATH}/include" "/opt/mxdriver/include")
        if(INFINI_RT_MXSML_INCLUDE_DIR AND INFINI_RT_MXSML_EX_INCLUDE_DIR)
            include(CheckCXXSourceCompiles)
            set(_infinirt_saved_required_includes "${CMAKE_REQUIRED_INCLUDES}")
            set(CMAKE_REQUIRED_INCLUDES "${MACA_PATH}/include;${INFINI_RT_MXSML_INCLUDE_DIR};${INFINI_RT_MXSML_EX_INCLUDE_DIR}")
            unset(INFINI_RT_MXSML_SDK_COMPATIBLE CACHE)
            check_cxx_source_compiles("#include <mcr/mc_runtime.h>
#include <MxSml.h>
#include <MxSmlExtension.h>
int main() { mcDeviceProp_t p{}; (void)p.uuid.bytes[0]; mxSmlDeviceInfo_t info{}; (void)info.mode; mxSmlExMemory_t mem{}; (void)mem.free;
using A=decltype(&mcGetDeviceProperties); using B=decltype(&mxSmlInit); using C=decltype(&mxSmlGetDeviceCount); using D=decltype(&mxSmlGetDeviceInfo); using P=decltype(&mxSmlGetPcieInfo);
using E=decltype(&mxSmlExInit); using F=decltype(&mxSmlExDeviceGetHandleByUUID); using G=decltype(&mxSmlExDeviceGetUUID); using H=decltype(&mxSmlExDeviceGetMemoryInfo);
using I=decltype(&mxSmlExDeviceGetName); using J=decltype(&mxSmlExGetPowerUsage); using K=decltype(&mxSmlExDeviceGetTemperature);
using L=decltype(&mxSmlExDeviceGetClockInfo);
return sizeof(A)+sizeof(B)+sizeof(C)+sizeof(D)+sizeof(E)+sizeof(F)+sizeof(G)+sizeof(H)+sizeof(I)+sizeof(J)+sizeof(K)+sizeof(L)+sizeof(P)==0; }" INFINI_RT_MXSML_SDK_COMPATIBLE)
            unset(INFINI_RT_MXSML_HAS_UTILIZATION CACHE)
            check_cxx_source_compiles("#include <MxSmlExtension.h>
int main() { mxSmlExUtilization_t u{}; (void)u.gpu; using F=decltype(&mxSmlExDeviceGetUtilization); return sizeof(F)==0; }" INFINI_RT_MXSML_HAS_UTILIZATION)
            unset(INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT CACHE)
            check_cxx_source_compiles("#include <MxSmlExtension.h>
int main() { using F=decltype(&mxSmlExGetPcieThroughput); auto a=MXSMLEX_PCIE_UTIL_TX_BYTES; auto b=MXSMLEX_PCIE_UTIL_RX_BYTES; return sizeof(F)+a+b==0; }" INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT)
            set(CMAKE_REQUIRED_INCLUDES "${_infinirt_saved_required_includes}")
            if(INFINI_RT_MXSML_SDK_COMPATIBLE)
                target_sources(infinirt PRIVATE telemetry/metax.cc)
                target_include_directories(infinirt PRIVATE "${INFINI_RT_MXSML_INCLUDE_DIR}" "${INFINI_RT_MXSML_EX_INCLUDE_DIR}")
                target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_MXSML=1)
                if(INFINI_RT_MXSML_HAS_UTILIZATION)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_MXSML_HAS_UTILIZATION=1)
                endif()
                if(INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT=1)
                endif()
                target_link_libraries(infinirt PRIVATE ${CMAKE_DL_LIBS})
                message(STATUS "InfiniRT telemetry: MXSML adapter enabled (not hardware verified)")
            else()
                message(STATUS "InfiniRT telemetry: MACA/MXSML declarations incomplete")
            endif()
        endif()
    endif()
endif()

if(WITH_MARS)
    target_compile_definitions(infinirt PRIVATE WITH_MARS=1)
    _infinirt_use_backend_runtime(
        "${HPCC_PATH}/include"
        "${HPCC_RUNTIME_LIB}")
endif()

if(WITH_MOORE)
    target_compile_definitions(infinirt PRIVATE WITH_MOORE=1)
    _infinirt_use_backend_runtime(
        "${MUSA_ROOT}/include"
        "${MUSA_LIB};${MUSART_LIB}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_path(INFINI_RT_MTML_INCLUDE_DIR NAMES mtml.h mtml_2.2.0.h
            HINTS "${MUSA_ROOT}/include" "${MUSA_ROOT}/include/mtml")
        if(INFINI_RT_MTML_INCLUDE_DIR)
            include(CheckCXXSourceCompiles)
            set(_infinirt_saved_required_includes "${CMAKE_REQUIRED_INCLUDES}")
            set(CMAKE_REQUIRED_INCLUDES "${MUSA_ROOT}/include;${INFINI_RT_MTML_INCLUDE_DIR}")
            unset(INFINI_RT_MTML_SDK_COMPATIBLE CACHE)
            check_cxx_source_compiles("#include <musa_runtime.h>
#if __has_include(<mtml.h>)
#include <mtml.h>
#else
#include <mtml_2.2.0.h>
#endif
int main() { musaUuid_t u{}; (void)u.bytes[0]; MtmlPciInfo p{}; (void)p.pciCurGen;
using A=decltype(&musaDeviceGetUuid); using B=decltype(&musaDeviceGetPCIBusId); using C=decltype(&mtmlLibraryInit);
using D=decltype(&mtmlLibraryInitDeviceByUuid); using E=decltype(&mtmlDeviceGetUUID); using F=decltype(&mtmlDeviceGetPciInfo);
using G=decltype(&mtmlDeviceGetName); using H=decltype(&mtmlDeviceGetPowerUsage); using I=decltype(&mtmlDeviceInitGpu);
using J=decltype(&mtmlGpuGetTemperature); using K=decltype(&mtmlGpuGetClock); using L=decltype(&mtmlDeviceInitMemory);
using M=decltype(&mtmlMemoryGetTotal); using N=decltype(&mtmlMemoryGetUsed); using O=decltype(&mtmlMemoryGetClock);
using P=decltype(&mtmlDeviceCountActiveVirtDevices); using Q=decltype(&mtmlDeviceGetMpcMode);
return sizeof(A)+sizeof(B)+sizeof(C)+sizeof(D)+sizeof(E)+sizeof(F)+sizeof(G)+sizeof(H)+sizeof(I)+sizeof(J)+sizeof(K)+sizeof(L)+sizeof(M)+sizeof(N)+sizeof(O)+sizeof(P)+sizeof(Q)==0; }" INFINI_RT_MTML_SDK_COMPATIBLE)
            unset(INFINI_RT_MTML_HAS_UTILIZATION CACHE)
            check_cxx_source_compiles("#if __has_include(<mtml.h>)
#include <mtml.h>
#else
#include <mtml_2.2.0.h>
#endif
int main() { using F=decltype(&mtmlGpuGetUtilization); return sizeof(F)==0; }" INFINI_RT_MTML_HAS_UTILIZATION)
            set(CMAKE_REQUIRED_INCLUDES "${_infinirt_saved_required_includes}")
            if(INFINI_RT_MTML_SDK_COMPATIBLE)
                target_sources(infinirt PRIVATE telemetry/moore.cc)
                target_include_directories(infinirt PRIVATE "${INFINI_RT_MTML_INCLUDE_DIR}")
                target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_MTML=1)
                if(INFINI_RT_MTML_HAS_UTILIZATION)
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_MTML_HAS_UTILIZATION=1)
                endif()
                target_link_libraries(infinirt PRIVATE ${CMAKE_DL_LIBS})
                message(STATUS "InfiniRT telemetry: MTML adapter enabled (not hardware verified)")
            else()
                message(STATUS "InfiniRT telemetry: MTML or MUSA declarations incomplete")
            endif()
        endif()
    endif()
endif()

if(WITH_CAMBRICON)
    target_compile_definitions(infinirt PRIVATE WITH_CAMBRICON=1)
    _infinirt_use_backend_runtime(
        "${NEUWARE_HOME}/include"
        "${CAMBRICON_RUNTIME_LIB}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_path(INFINI_RT_CNDEV_INCLUDE_DIR cndev.h HINTS "${NEUWARE_HOME}/include")
        if(INFINI_RT_CNDEV_INCLUDE_DIR)
            message(STATUS "InfiniRT telemetry: CNDev header found; Cambricon adapter not implemented (device identity/scope unverified)")
        else()
            message(STATUS "InfiniRT telemetry: CNDev header not found; Cambricon adapter not implemented")
        endif()
    endif()
endif()

if(WITH_ASCEND)
    # ASCEND_HOME is set by the top-level CMakeLists.txt.
    target_compile_definitions(infinirt PUBLIC WITH_ASCEND=1)

    # Resolve the driver lib dir two levels above the toolkit root.
    get_filename_component(ASCEND_ROOT "${ASCEND_HOME}/../.." ABSOLUTE)

    # Prefer the real driver HAL; fall back to the toolkit stub for build-only
    # environments (e.g., Docker CI images without hardware drivers installed).
    # CANN <= 8.0: stub at runtime/lib64/stub/; CANN >= 8.5: devlib/<arch>-linux/devlib/.
    set(ASCEND_HAL_REAL   "${ASCEND_ROOT}/driver/lib64/driver/libascend_hal.so")
    set(ASCEND_HAL_STUB   "${ASCEND_HOME}/runtime/lib64/stub/libascend_hal.so")
    set(ASCEND_HAL_DEVLIB "${ASCEND_HOME}/${CMAKE_SYSTEM_PROCESSOR}-linux/devlib/libascend_hal.so")
    if(EXISTS "${ASCEND_HAL_REAL}")
        set(ASCEND_HAL_LIB "${ASCEND_HAL_REAL}")
    elseif(EXISTS "${ASCEND_HAL_STUB}")
        set(ASCEND_HAL_LIB "${ASCEND_HAL_STUB}")
        message(STATUS "ascend_hal: driver not found, using stub for linking")
    elseif(EXISTS "${ASCEND_HAL_DEVLIB}")
        set(ASCEND_HAL_LIB "${ASCEND_HAL_DEVLIB}")
        message(STATUS "ascend_hal: driver not found, using devlib for linking")
    else()
        message(FATAL_ERROR "libascend_hal.so not found (tried ${ASCEND_HAL_REAL}, ${ASCEND_HAL_STUB}, and ${ASCEND_HAL_DEVLIB})")
    endif()

    set(INFINI_RT_ASCEND_INCLUDE_DIRS "${ASCEND_HOME}/include")
    foreach(_include_subdir aclnn aclnnop)
        if(IS_DIRECTORY "${ASCEND_HOME}/include/${_include_subdir}")
            list(APPEND INFINI_RT_ASCEND_INCLUDE_DIRS
                "${ASCEND_HOME}/include/${_include_subdir}")
        endif()
    endforeach()
    _infinirt_use_backend_runtime(
        "${INFINI_RT_ASCEND_INCLUDE_DIRS}"
        "${ASCEND_HOME}/lib64/libascendcl.so;${ASCEND_HAL_LIB};${CMAKE_DL_LIBS}")

    # The management SDK is optional and loaded dynamically. Compile this
    # first adapter only when both installed SDK headers declare every mapping
    # and metric function we use; no manually reconstructed ABI or stub link.
    find_path(INFINI_RT_DCMI_INCLUDE_DIR dcmi_interface_api.h
        HINTS "${ASCEND_ROOT}/driver/include" "${ASCEND_HOME}/include" "/usr/local/dcmi")
    if(INFINI_RT_DCMI_INCLUDE_DIR)
        target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_ASCEND_DCMI_HEADER=1)
        include(CheckCXXSourceCompiles)
        set(_infinirt_saved_required_includes "${CMAKE_REQUIRED_INCLUDES}")
        set(CMAKE_REQUIRED_INCLUDES "${INFINI_RT_ASCEND_INCLUDE_DIRS};${INFINI_RT_DCMI_INCLUDE_DIR}")
        check_cxx_source_compiles("#include <acl/acl.h>
#include <dcmi_interface_api.h>
int main() {
  using A = decltype(&aclrtGetLogicDevIdByUserDevId);
  using B = decltype(&dcmi_init);
  using C = decltype(&dcmi_get_card_id_device_id_from_logicid);
  using D = decltype(&dcmi_get_device_logic_id);
  using E = decltype(&dcmi_get_device_temperature);
  using F = decltype(&dcmi_get_device_power_info);
  return sizeof(A)+sizeof(B)+sizeof(C)+sizeof(D)+sizeof(E)+sizeof(F) == 0;
}" INFINI_RT_ASCEND_TELEMETRY_SDK_COMPATIBLE)
        unset(INFINI_RT_DCMI_HAS_UTILIZATION CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { using F=decltype(&dcmi_get_device_utilization_rate); return sizeof(F)==0; }" INFINI_RT_DCMI_HAS_UTILIZATION)
        unset(INFINI_RT_DCMI_HAS_FREQUENCY CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { using F=decltype(&dcmi_get_device_frequency); auto t=static_cast<enum dcmi_freq_type>(7); (void)t; return sizeof(F)==0; }" INFINI_RT_DCMI_HAS_FREQUENCY)
        unset(INFINI_RT_DCMI_HAS_HBM CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { struct dcmi_hbm_info h{}; (void)h.freq; using F=decltype(&dcmi_get_device_hbm_info); return sizeof(F)==0; }" INFINI_RT_DCMI_HAS_HBM)
        unset(INFINI_RT_DCMI_HAS_HBM_CAPACITY CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { struct dcmi_hbm_info h{}; (void)h.memory_size; (void)h.memory_usage; return 0; }" INFINI_RT_DCMI_HAS_HBM_CAPACITY)
        unset(INFINI_RT_DCMI_HAS_CHIP_INFO CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { struct dcmi_chip_info c{}; (void)c.chip_name; using F=decltype(&dcmi_get_device_chip_info); return sizeof(F)==0; }" INFINI_RT_DCMI_HAS_CHIP_INFO)
        unset(INFINI_RT_DCMI_HAS_PCIE_INFO CACHE)
        check_cxx_source_compiles("#include <dcmi_interface_api.h>
int main() { struct dcmi_pcie_info_all p{}; (void)p.domain; (void)p.bdf_busid; (void)p.bdf_deviceid; (void)p.bdf_funcid; using F=decltype(&dcmi_get_device_pcie_info_v2); return sizeof(F)==0; }" INFINI_RT_DCMI_HAS_PCIE_INFO)
        set(CMAKE_REQUIRED_INCLUDES "${_infinirt_saved_required_includes}")
        if(INFINI_RT_ASCEND_TELEMETRY_SDK_COMPATIBLE)
            target_sources(infinirt PRIVATE telemetry/ascend.cc)
            target_include_directories(infinirt PRIVATE "${INFINI_RT_DCMI_INCLUDE_DIR}")
            target_compile_definitions(infinirt PRIVATE INFINI_RT_HAS_ASCEND_DCMI=1)
            if(INFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED)
                target_compile_definitions(infinirt PRIVATE INFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED=1)
            endif()
            if(INFINI_RT_ASCEND_HBM_BANDWIDTH_SCOPE_CONFIRMED)
                target_compile_definitions(infinirt PRIVATE INFINI_RT_ASCEND_HBM_BANDWIDTH_SCOPE_CONFIRMED=1)
            endif()
            foreach(_optional UTILIZATION FREQUENCY HBM HBM_CAPACITY CHIP_INFO PCIE_INFO)
                if(INFINI_RT_DCMI_HAS_${_optional})
                    target_compile_definitions(infinirt PRIVATE INFINI_RT_DCMI_HAS_${_optional}=1)
                endif()
            endforeach()
            message(STATUS "InfiniRT telemetry: Ascend DCMI adapter compiled (runtime support unverified)")
        else()
            message(STATUS "InfiniRT telemetry: installed Ascend SDK lacks required declarations")
        endif()
    else()
        message(STATUS "InfiniRT telemetry: DCMI headers not found; Ascend adapter unavailable")
    endif()
endif()

target_include_directories(infinirt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/generated/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_features(infinirt PUBLIC cxx_std_17)

install(TARGETS infinirt
    EXPORT InfiniRTTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(EXPORT InfiniRTTargets
    FILE InfiniRTTargets.cmake
    NAMESPACE InfiniRT::
    DESTINATION ${INFINI_RT_INSTALL_CMAKEDIR}
)

install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY ${PROJECT_SOURCE_DIR}/generated/include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
