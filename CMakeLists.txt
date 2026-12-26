cmake_minimum_required(VERSION 3.16)
project(KixSharp360 VERSION 0.1.0 LANGUAGES CXX)

option(KIXSHARP_BUILD_FRONTEND "Build the SDL2 desktop preview" ON)
option(KIXSHARP_BUILD_TESTS "Build the CPU and bus tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(kixsharp_core
    src/bus.cpp
    src/m68k.cpp
)
target_include_directories(kixsharp_core PUBLIC include)
if(MSVC)
    target_compile_options(kixsharp_core PRIVATE /W4)
else()
    target_compile_options(kixsharp_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(KIXSHARP_BUILD_FRONTEND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    add_executable(kixsharp360 src/main.cpp)
    target_link_libraries(kixsharp360 PRIVATE kixsharp_core PkgConfig::SDL2)
    target_compile_definitions(kixsharp360 PRIVATE SDL_MAIN_HANDLED)
endif()

if(KIXSHARP_BUILD_TESTS)
    enable_testing()
    add_executable(kixsharp_tests tests/core_tests.cpp)
    target_link_libraries(kixsharp_tests PRIVATE kixsharp_core)
    add_test(NAME kixsharp_core_tests COMMAND kixsharp_tests)
endif()
