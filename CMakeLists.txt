cmake_minimum_required(VERSION 3.16)
project(KixSharp360 VERSION 0.2.0 LANGUAGES C CXX)

option(KIXSHARP_BUILD_FRONTEND "Build the SDL2 desktop preview" ON)
option(KIXSHARP_BUILD_TESTS "Build the CPU and bus tests" ON)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Musashi's opcode generator is a host tool. Compile it with the host compiler
# even when the main project is cross-compiled for Xbox 360 PowerPC.
set(MUSASHI_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/musashi)
set(MUSASHI_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/musashi)
file(MAKE_DIRECTORY ${MUSASHI_GENERATED_DIR})
find_program(KIXSHARP_HOST_C_COMPILER NAMES cc gcc clang)
if(NOT KIXSHARP_HOST_C_COMPILER AND NOT CMAKE_CROSSCOMPILING)
    set(KIXSHARP_HOST_C_COMPILER ${CMAKE_C_COMPILER})
endif()
if(NOT KIXSHARP_HOST_C_COMPILER)
    message(FATAL_ERROR "A host C compiler (cc/gcc/clang) is required to generate the Musashi opcode table")
endif()

execute_process(
    COMMAND ${KIXSHARP_HOST_C_COMPILER} -O2
            ${MUSASHI_SOURCE_DIR}/m68kmake.c
            -o ${MUSASHI_GENERATED_DIR}/m68kmake
    RESULT_VARIABLE MUSASHI_GENERATOR_BUILD_RESULT
    OUTPUT_VARIABLE MUSASHI_GENERATOR_BUILD_OUTPUT
    ERROR_VARIABLE MUSASHI_GENERATOR_BUILD_ERROR
)
if(NOT MUSASHI_GENERATOR_BUILD_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not build Musashi opcode generator:\n${MUSASHI_GENERATOR_BUILD_OUTPUT}\n${MUSASHI_GENERATOR_BUILD_ERROR}")
endif()

execute_process(
    COMMAND ${MUSASHI_GENERATED_DIR}/m68kmake
            ${MUSASHI_GENERATED_DIR}
            ${MUSASHI_SOURCE_DIR}/m68k_in.c
    RESULT_VARIABLE MUSASHI_GENERATOR_RESULT
    OUTPUT_VARIABLE MUSASHI_GENERATOR_OUTPUT
    ERROR_VARIABLE MUSASHI_GENERATOR_ERROR
)
if(NOT MUSASHI_GENERATOR_RESULT EQUAL 0 OR
   NOT EXISTS ${MUSASHI_GENERATED_DIR}/m68kops.c OR
   NOT EXISTS ${MUSASHI_GENERATED_DIR}/m68kops.h)
    message(FATAL_ERROR "Musashi opcode generation failed:\n${MUSASHI_GENERATOR_OUTPUT}\n${MUSASHI_GENERATOR_ERROR}")
endif()

add_library(kixsharp_musashi STATIC
    ${MUSASHI_SOURCE_DIR}/m68kcpu.c
    ${MUSASHI_SOURCE_DIR}/softfloat/softfloat.c
    ${MUSASHI_GENERATED_DIR}/m68kops.c
)
target_include_directories(kixsharp_musashi PUBLIC
    ${MUSASHI_SOURCE_DIR}
    ${MUSASHI_GENERATED_DIR}
)
target_compile_definitions(kixsharp_musashi PRIVATE
    MUSASHI_CNF="kixsharp_musashi_conf.h"
)

add_library(kixsharp_ymfm STATIC
    third_party/ymfm/ymfm_opm.cpp
)
target_include_directories(kixsharp_ymfm PUBLIC third_party/ymfm)

add_library(kixsharp_core
    src/bus.cpp
    src/m68k.cpp
    src/ppc_jit.cpp
    src/audio.cpp
    src/video.cpp
    src/disk.cpp
    src/fdc.cpp
)
target_include_directories(kixsharp_core PUBLIC include)
target_link_libraries(kixsharp_core PUBLIC kixsharp_musashi kixsharp_ymfm)
target_compile_definitions(kixsharp_core PRIVATE MUSASHI_CNF="kixsharp_musashi_conf.h")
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

    add_executable(kixsharp_audio_tests tests/audio_tests.cpp)
    target_link_libraries(kixsharp_audio_tests PRIVATE kixsharp_core)
    add_test(NAME kixsharp_audio_tests COMMAND kixsharp_audio_tests)

    add_executable(kixsharp_video_tests tests/video_tests.cpp)
    target_link_libraries(kixsharp_video_tests PRIVATE kixsharp_core)
    add_test(NAME kixsharp_video_tests COMMAND kixsharp_video_tests)

    add_executable(kixsharp_fdc_tests tests/fdc_tests.cpp)
    target_link_libraries(kixsharp_fdc_tests PRIVATE kixsharp_core)
    add_test(NAME kixsharp_fdc_tests COMMAND kixsharp_fdc_tests)
endif()
