execute_process(COMMAND "${probe}" "${operation}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
if(result MATCHES "timeout" OR result STREQUAL "0" OR NOT "${error}${output}" MATCHES "gmv.*${operation}")
    message(FATAL_ERROR "Expected ${operation} assertion, got ${result}: ${error}${output}")
endif()
