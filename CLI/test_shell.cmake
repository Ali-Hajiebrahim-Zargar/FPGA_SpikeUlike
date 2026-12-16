file(WRITE "${TEST_DIR}/cli_shell_test.txt" "status\ndiagnostics\nadc status\nadc quality voltage_generator.vb_dc\nadc signals voltage_generator.vb_dc\nexit\n")
execute_process(COMMAND "${CLI}" shell INPUT_FILE "${TEST_DIR}/cli_shell_test.txt"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 5)
if(NOT result STREQUAL "0" OR NOT output MATCHES "voltage_generator.vb_dc  ADC1 CH6"
    OR NOT output MATCHES "Connection: Disconnected" OR NOT output MATCHES "timestamp discontinuities"
    OR NOT output MATCHES "ADC1 TX queued=0 sent=0 failed=0 pending=0"
    OR NOT output MATCHES "ADC1 requested=0x0 pairs=unknown"
    OR NOT output MATCHES "Global V3/V4 telemetry: frames=0"
    OR NOT output MATCHES "voltage_generator.vb_dc samples=0 span=0 s")
    message(FATAL_ERROR "Offline shell failed: ${result}\n${output}\n${error}")
endif()
file(WRITE "${TEST_DIR}/cli_shell_invalid.txt" "adc start unknown\nadc signals\n")
execute_process(COMMAND "${CLI}" shell INPUT_FILE "${TEST_DIR}/cli_shell_invalid.txt"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 5)
if(result STREQUAL "0" OR NOT error MATCHES "Unknown ADC signal ID" OR output MATCHES "voltage_generator.vb_dc  ADC1 CH6")
    message(FATAL_ERROR "Shell did not fail fast: ${result}\n${output}\n${error}")
endif()

# Exercise descriptor notifications (a real pipe), not just redirected files.
# The final command deliberately has no newline; EOF must still dispatch it.
file(WRITE "${TEST_DIR}/cli_shell_pipe.txt" "\nstatus\nadc signals voltage_generator.vb_dc")
execute_process(COMMAND "${CMAKE_COMMAND}" -E cat "${TEST_DIR}/cli_shell_pipe.txt"
    COMMAND "${CLI}" shell RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 5)
if(NOT result STREQUAL "0" OR NOT output MATCHES "Connection: Disconnected"
    OR NOT output MATCHES "voltage_generator.vb_dc  ADC1 CH6")
    message(FATAL_ERROR "Piped shell/EOF failed: ${result}\n${output}\n${error}")
endif()
# Commands following exit must never run, even if they were read together.
file(WRITE "${TEST_DIR}/cli_shell_exit.txt" "exit\nadc start unknown\n")
execute_process(COMMAND "${CLI}" shell INPUT_FILE "${TEST_DIR}/cli_shell_exit.txt"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 5)
if(NOT result STREQUAL "0" OR error MATCHES "Unknown ADC signal ID")
    message(FATAL_ERROR "Shell exit failed: ${result}\n${output}\n${error}")
endif()
