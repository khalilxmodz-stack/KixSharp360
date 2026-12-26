cmake_minimum_required(VERSION 3.25)
project(KixSharp360 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

add_executable(KixSharp360
    main.cpp
    ../src/bus.cpp
    ../src/m68k.cpp
    ../src/audio.cpp
    ../src/video.cpp
    ../third_party/ymfm/ymfm_opm.cpp
)
target_include_directories(KixSharp360 PRIVATE ../include ../third_party/ymfm)
target_compile_options(KixSharp360 PRIVATE -Wall -Wextra -Werror)

xsdk_add_shaders(KixSharp360 crt.vert crt.frag)
xsdk_add_xex(KixSharp360
    TITLE_ID 0x4B583336
    NAME "KixSharp360"
    VERSION 1.0.0.0
)
