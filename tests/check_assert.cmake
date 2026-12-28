execute_process(COMMAND "${probe}" "${operation}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
string(REGEX REPLACE "-.*" "" function_name "${operation}")
if(result MATCHES "timeout" OR result STREQUAL "0" OR NOT "${error}${output}" MATCHES "gmv.*${function_name}")
    message(FATAL_ERROR "Expected ${operation} assertion, got ${result}: ${error}${output}")
endif()
