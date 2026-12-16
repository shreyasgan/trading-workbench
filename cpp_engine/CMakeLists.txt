cmake_minimum_required(VERSION 3.20)
project(jpmc_lob_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_compile_options(-O3)
endif()

add_library(lob_core INTERFACE)
target_include_directories(lob_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(lob_tests tests/test_engine.cpp)
target_link_libraries(lob_tests PRIVATE lob_core)

add_executable(lob_bench bench/benchmark.cpp)
target_link_libraries(lob_bench PRIVATE lob_core)

enable_testing()
add_test(NAME LobEngineUnitTests COMMAND lob_tests)
