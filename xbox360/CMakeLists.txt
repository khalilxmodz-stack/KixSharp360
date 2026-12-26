cmake_minimum_required(VERSION 3.25)
project(KixSharp360 LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

# Musashi's opcode generator must run on the Linux build host, not on the
# cross-compiled PowerPC target.
set(MUSASHI_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/../third_party/musashi)
set(MUSASHI_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/musashi)
file(MAKE_DIRECTORY ${MUSASHI_GENERATED_DIR})
find_program(KIXSHARP_HOST_C_COMPILER NAMES cc gcc clang)
if(NOT KIXSHARP_HOST_C_COMPILER)
    message(FATAL_ERROR "A host C compiler is required to generate the MC68000 opcode table")
endif()

execute_process(
    COMMAND ${KIXSHARP_HOST_C_COMPILER} -O2
            ${MUSASHI_SOURCE_DIR}/m68kmake.c
            -o ${MUSASHI_GENERATED_DIR}/m68kmake
    RESULT_VARIABLE MUSASHI_GENERATOR_BUILD_RESULT
    ERROR_VARIABLE MUSASHI_GENERATOR_BUILD_ERROR
)
if(NOT MUSASHI_GENERATOR_BUILD_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not build Musashi generator: ${MUSASHI_GENERATOR_BUILD_ERROR}")
endif()
execute_process(
    COMMAND ${MUSASHI_GENERATED_DIR}/m68kmake
            ${MUSASHI_GENERATED_DIR}
            ${MUSASHI_SOURCE_DIR}/m68k_in.c
    RESULT_VARIABLE MUSASHI_GENERATOR_RESULT
    ERROR_VARIABLE MUSASHI_GENERATOR_ERROR
)
if(NOT MUSASHI_GENERATOR_RESULT EQUAL 0 OR
   NOT EXISTS ${MUSASHI_GENERATED_DIR}/m68kops.c OR
   NOT EXISTS ${MUSASHI_GENERATED_DIR}/m68kops.h)
    message(FATAL_ERROR "Musashi opcode generation failed: ${MUSASHI_GENERATOR_ERROR}")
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
target_compile_definitions(kixsharp_musashi PRIVATE MUSASHI_CNF="kixsharp_musashi_conf.h")

add_executable(KixSharp360
    main.cpp
    jit_pool.S
    ../src/bus.cpp
    ../src/m68k.cpp
    ../src/ppc_jit.cpp
    ../src/audio.cpp
    ../src/video.cpp
    ../src/disk.cpp
    ../src/fdc.cpp
    ../third_party/ymfm/ymfm_opm.cpp
)
target_include_directories(KixSharp360 PRIVATE
    ../include
    ../third_party/ymfm
    ../third_party/musashi
    ${MUSASHI_GENERATED_DIR}
)
target_link_libraries(KixSharp360 PRIVATE kixsharp_musashi)
target_compile_definitions(KixSharp360 PRIVATE MUSASHI_CNF="kixsharp_musashi_conf.h")
target_compile_options(KixSharp360 PRIVATE -Wall -Wextra -Werror)

xsdk_add_shaders(KixSharp360 crt.vert crt.frag)
xsdk_add_xex(KixSharp360
    TITLE_ID 0x4B583336
    NAME "KixSharp360"
    VERSION 1.0.0.0
)
