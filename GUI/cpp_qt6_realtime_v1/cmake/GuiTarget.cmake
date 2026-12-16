if(XU5_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)
    if(XU5_WEB_CHIP_EDITOR)
        find_package(Qt6 6.5 REQUIRED COMPONENTS WebEngineWidgets WebChannel)
        add_executable(Mercury_XU5_GUI WIN32 "${SPIKEULIKE_GUI_DIR}/src/main.cpp" "${SPIKEULIKE_GUI_DIR}/src/chip_editor_web.cpp" "${SPIKEULIKE_GUI_DIR}/web/chip_web.qrc")
        set_target_properties(Mercury_XU5_GUI PROPERTIES AUTOMOC ON AUTORCC ON)
        target_link_libraries(Mercury_XU5_GUI PRIVATE Qt6::WebEngineWidgets Qt6::WebChannel)
    else()
        add_executable(Mercury_XU5_GUI WIN32 "${SPIKEULIKE_GUI_DIR}/src/main.cpp" "${SPIKEULIKE_GUI_DIR}/src/chip_editor.cpp")
    endif()
    target_sources(Mercury_XU5_GUI PRIVATE
        "${SPIKEULIKE_GUI_DIR}/src/main_window.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/adc_page.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/adc_tab.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/dac_tab.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/hpu_tab.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/recording_tab.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/experiment_tab.cpp"
        "${SPIKEULIKE_GUI_DIR}/src/gui_arrows.qrc")
    # Optional original artwork. The application also accepts the PNG beside
    # the executable when it was not available at build time.
    set(XU5_LOGO_FILE "${SPIKEULIKE_GUI_DIR}/src/colored_spikeulike.png" CACHE FILEPATH "Path to the original colored SpikeUlike logo")
    if(EXISTS "${XU5_LOGO_FILE}")
        set_source_files_properties("${XU5_LOGO_FILE}" PROPERTIES QT_RESOURCE_ALIAS colored_spikeulike.png)
        qt_add_resources(Mercury_XU5_GUI spikeulike_logo PREFIX "/gui" FILES "${XU5_LOGO_FILE}")
    endif()
    set_target_properties(Mercury_XU5_GUI PROPERTIES AUTORCC ON)
    target_link_libraries(Mercury_XU5_GUI PRIVATE spikeulike_api Qt6::Widgets)
    target_compile_definitions(Mercury_XU5_GUI PRIVATE
        XU5_DEFAULT_CONFIG_DIR="${SPIKEULIKE_CHAIN_DIR}/configs")
    if(MSVC)
        target_compile_options(Mercury_XU5_GUI PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(Mercury_XU5_GUI PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(Mercury_XU5_GUI PROPERTIES
        WIN32_EXECUTABLE ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    if(WIN32)
        install(TARGETS Mercury_XU5_GUI RUNTIME DESTINATION .)
    endif()
endif()
