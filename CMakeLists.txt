cmake_minimum_required(VERSION 3.20)
project(aura_core VERSION 0.1.0 LANGUAGES CXX)

add_library(aura_core INTERFACE)
target_include_directories(aura_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(aura_core INTERFACE cxx_std_20)

option(AURA_CORE_BUILD_TESTS "Build aura-core host unit tests" ON)
if(AURA_CORE_BUILD_TESTS)
    enable_testing()
    add_executable(aura_core_tests tests/aura_core_tests.cpp)
    target_link_libraries(aura_core_tests PRIVATE aura_core)
    target_compile_options(aura_core_tests PRIVATE -Wall -Wextra -Werror)
    add_test(NAME aura_core_tests COMMAND aura_core_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()
