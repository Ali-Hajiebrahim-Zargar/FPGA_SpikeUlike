add_executable(spikeulike_cli main.cpp command_dispatcher.cpp interactive_shell.cpp)
target_link_libraries(spikeulike_cli PRIVATE spikeulike_api)
set_target_properties(spikeulike_cli PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(BUILD_TESTING)
    add_executable(xu5_cli_argument_tests test_command_arguments.cpp)
    target_include_directories(xu5_cli_argument_tests PRIVATE "${SPIKEULIKE_ROOT}/SpikeUlike_API")
    add_test(NAME cli_arguments COMMAND xu5_cli_argument_tests)
    add_test(NAME cli_signal_registry COMMAND spikeulike_cli adc signals voltage_generator.vb_dc)
    set_tests_properties(cli_signal_registry PROPERTIES PASS_REGULAR_EXPRESSION "voltage_generator.vb_dc  ADC1 CH6")
    if(UNIX)
        add_test(NAME cli_shell_offline COMMAND "${CMAKE_COMMAND}"
            "-DCLI=$<TARGET_FILE:spikeulike_cli>" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/test_shell.cmake")
        set_tests_properties(cli_shell_offline PROPERTIES TIMEOUT 10)
    endif()
endif()
