cmake_minimum_required(VERSION 3.16)
project(spikeulike_config LANGUAGES CXX)

find_package(Boost 1.83 REQUIRED CONFIG)
add_library(spikeulike_config programming_chain.cpp configuration_editor.cpp)
target_compile_features(spikeulike_config PUBLIC cxx_std_17)
target_include_directories(spikeulike_config PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" ${Boost_INCLUDE_DIRS})

add_executable(spikeulike_chain main.cpp)
target_link_libraries(spikeulike_chain PRIVATE spikeulike_config)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME python_cpp_equivalence
             COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_equivalence.py"
                     $<TARGET_FILE:spikeulike_chain>)
endif()
