if(NOT INFINI_RT_TEST_EXECUTABLE OR NOT INFINI_RT_TEST_LIBRARY_DIR)
    message(FATAL_ERROR "A test executable and InfiniRT library directory are required")
endif()

# RUNPATH is searched after LD_LIBRARY_PATH on Linux. Prefer the library under
# test while retaining the caller's paths for CUDA and other vendor libraries.
if(DEFINED ENV{LD_LIBRARY_PATH} AND NOT "$ENV{LD_LIBRARY_PATH}" STREQUAL "")
    set(ENV{LD_LIBRARY_PATH} "${INFINI_RT_TEST_LIBRARY_DIR}:$ENV{LD_LIBRARY_PATH}")
else()
    set(ENV{LD_LIBRARY_PATH} "${INFINI_RT_TEST_LIBRARY_DIR}")
endif()

execute_process(COMMAND "${INFINI_RT_TEST_EXECUTABLE}"
    RESULT_VARIABLE INFINI_RT_TEST_RESULT)
if(NOT "${INFINI_RT_TEST_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "${INFINI_RT_TEST_EXECUTABLE} failed: ${INFINI_RT_TEST_RESULT}")
endif()
