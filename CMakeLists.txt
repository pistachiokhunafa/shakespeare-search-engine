cmake_minimum_required(VERSION 3.16)
project(shakespeare_search CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")
add_compile_options(-Wall -Wextra -Wpedantic)

add_library(core src/corpus.cpp src/matching.cpp)
target_include_directories(core PUBLIC include)

add_executable(search src/search_cli.cpp)
target_link_libraries(search core)

add_executable(bench src/bench.cpp)
target_link_libraries(bench core)

add_executable(tests tests/test_main.cpp)
target_link_libraries(tests core)

enable_testing()
add_test(NAME unit COMMAND tests)
