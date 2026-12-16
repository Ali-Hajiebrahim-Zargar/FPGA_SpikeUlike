# Shared entry point; the historical GUI source directory remains a compatible
# configure entry for existing build directories and the Windows launcher.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Real-time packet processing needs optimization. Preserve explicit Debug,
# RelWithDebInfo, and multi-configuration generator choices.
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

option(XU5_BUILD_GUI "Build Qt6 GUI" ON)
option(XU5_BUILD_CLI "Build headless CLI" ${XU5_BUILD_GUI})
option(XU5_BUILD_API "Build hardware APIs without applications" OFF)
option(XU5_WEB_CHIP_EDITOR "Use optional original web frontend for comparison" OFF)
include(CTest)
option(XU5_BUILD_BENCHMARKS "Build standalone benchmarks" ${BUILD_TESTING})

get_filename_component(SPIKEULIKE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(SPIKEULIKE_GUI_DIR "${SPIKEULIKE_ROOT}/GUI/cpp_qt6_realtime_v1")
set(SPIKEULIKE_CHAIN_DIR "" CACHE PATH "Override the bundled spikeulike_data_chain directory")
if(NOT SPIKEULIKE_CHAIN_DIR)
    set(SPIKEULIKE_CHAIN_DIR "${SPIKEULIKE_ROOT}/spikeulike_data_chain")
endif()
get_filename_component(SPIKEULIKE_CHAIN_DIR "${SPIKEULIKE_CHAIN_DIR}" ABSOLUTE)

function(add_spikeulike_encoder)
    set(BUILD_TESTING OFF)
    add_subdirectory("${SPIKEULIKE_CHAIN_DIR}/cpp"
                     "${CMAKE_CURRENT_BINARY_DIR}/spikeulike_config" EXCLUDE_FROM_ALL)
endfunction()

if(XU5_BUILD_API OR XU5_BUILD_GUI OR XU5_BUILD_CLI)
    if(NOT EXISTS "${SPIKEULIKE_CHAIN_DIR}/cpp/programming_chain.hpp")
        message(FATAL_ERROR "SPIKEULIKE_CHAIN_DIR must point to the C++ encoder checkout")
    endif()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Network)
    add_spikeulike_encoder()
endif()
add_subdirectory("${SPIKEULIKE_ROOT}/FPGA_API" "${CMAKE_CURRENT_BINARY_DIR}/fpga_api")
add_subdirectory("${SPIKEULIKE_ROOT}/SpikeUlike_API" "${CMAKE_CURRENT_BINARY_DIR}/spikeulike_api")
if(XU5_BUILD_CLI)
    add_subdirectory("${SPIKEULIKE_ROOT}/CLI" "${CMAKE_CURRENT_BINARY_DIR}/cli")
endif()
if(XU5_BUILD_GUI)
    # Use the same target definition for root and legacy standalone builds.
    include("${SPIKEULIKE_GUI_DIR}/cmake/GuiTarget.cmake")
endif()
if(BUILD_TESTING OR XU5_BUILD_BENCHMARKS)
    add_subdirectory("${SPIKEULIKE_GUI_DIR}/tests" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
