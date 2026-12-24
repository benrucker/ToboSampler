cmake_minimum_required(VERSION 3.22)

# TOBO SAMPLER as a VST3: the JSFX's own code runs unchanged in an embedded EEL2 runtime (ysfx), the shell around it
# (parameters, MIDI, state, file decoding, the video monitor and the video export) is C++ (JUCE, FFmpeg).
project(ToboSamplerVST3 VERSION 0.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

set(TOBO_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/deps")
set(TOBO_REPO "${CMAKE_CURRENT_SOURCE_DIR}/..")

option(TOBO_BUILD_PLUGIN "Build the VST3 (needs deps/JUCE and deps/ffmpeg)" ON)

# ---- nasm (EEL2's x64 code generator is assembled with it) ----
find_program(NASM_PROGRAM "nasm" HINTS "${TOBO_DEPS}/nasm/nasm-2.16.03" NO_CACHE)
if(NOT NASM_PROGRAM)
    file(GLOB _nasm "${TOBO_DEPS}/nasm/*/nasm.exe")
    list(GET _nasm 0 NASM_PROGRAM)
endif()
set(NASM_PROGRAM "${NASM_PROGRAM}" CACHE FILEPATH "nasm" FORCE)

# ---- ysfx: the EEL2 runtime with REAPER's JSFX functions ----
set(YSFX_STATIC_CRT ON CACHE BOOL "" FORCE)
set(YSFX_PLUGIN OFF CACHE BOOL "" FORCE)
set(YSFX_GFX ON CACHE BOOL "" FORCE)
# (its check that the GNU assembler's copy of EEL2's code matches the NASM one: not used with MSVC, and it looks for
# the files from the top project's folder)
set(YSFX_SKIP_CHECKSUM ON CACHE BOOL "" FORCE)
add_subdirectory("${TOBO_DEPS}/ysfx" ysfx EXCLUDE_FROM_ALL)

# ---- FFmpeg (shared libraries, kept next to the plugin and loaded from there) ----
file(GLOB _ffroot "${TOBO_DEPS}/ffmpeg/*")
list(GET _ffroot 0 TOBO_FFMPEG_ROOT)
add_library(tobo_ffmpeg INTERFACE)
target_include_directories(tobo_ffmpeg INTERFACE "${TOBO_FFMPEG_ROOT}/include")
foreach(_l avformat avcodec avutil swscale swresample)
    if(MSVC)
        # The .lib files that come with the FFmpeg build are in the MinGW layout, and the Microsoft linker quietly
        # drops /DELAYLOAD for those, leaving ordinary imports. Import libraries made here from the .def files are
        # the kind it can delay-load.
        file(GLOB _def "${TOBO_FFMPEG_ROOT}/lib/${_l}-*.def")
        list(GET _def 0 _def)
        get_filename_component(_dll "${_def}" NAME_WE)     # (the .def names no library: avutil-60.def is for avutil-60.dll)
        set(_implib "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib/${_l}.lib")
        if(NOT EXISTS "${_implib}" OR "${_def}" IS_NEWER_THAN "${_implib}")
            file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg-implib")
            execute_process(
                COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${_def}" "/name:${_dll}.dll" "/out:${_implib}"
                RESULT_VARIABLE _rc OUTPUT_QUIET)
            if(NOT _rc EQUAL 0)
                message(FATAL_ERROR "could not make an import library from ${_def}")
            endif()
        endif()
        target_link_libraries(tobo_ffmpeg INTERFACE "${_implib}")
    else()
        target_link_libraries(tobo_ffmpeg INTERFACE "${TOBO_FFMPEG_ROOT}/lib/${_l}.lib")
    endif()
endforeach()
file(GLOB TOBO_FFMPEG_DLLS
    "${TOBO_FFMPEG_ROOT}/bin/avformat-*.dll" "${TOBO_FFMPEG_ROOT}/bin/avcodec-*.dll" "${TOBO_FFMPEG_ROOT}/bin/avutil-*.dll"
    "${TOBO_FFMPEG_ROOT}/bin/swscale-*.dll" "${TOBO_FFMPEG_ROOT}/bin/swresample-*.dll")

# ---- the engine: the JSFX in its runtime, and what the shell needs to reach inside it ----
add_library(tobo_engine STATIC
    "src/engine/Engine.cpp"
    "src/engine/Engine.h"
    "src/engine/MediaDecode.cpp"
    "src/engine/MediaDecode.h")
target_include_directories(tobo_engine PUBLIC "src")
target_link_libraries(tobo_engine PUBLIC ysfx-private ysfx tobo_ffmpeg)
target_compile_definitions(tobo_engine PUBLIC NOMINMAX _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    # the FFmpeg libraries are loaded on first use, from the plugin's own folder (see MediaDecode.cpp)
    target_link_options(tobo_engine INTERFACE
        "/DELAYLOAD:avformat-62.dll" "/DELAYLOAD:avcodec-62.dll" "/DELAYLOAD:avutil-60.dll"
        "/DELAYLOAD:swscale-9.dll" "/DELAYLOAD:swresample-6.dll")
    target_link_libraries(tobo_engine INTERFACE delayimp)
endif()

# ---- tests (no host needed) ----
add_executable(tobo_headless "tests/headless.cpp")
target_link_libraries(tobo_headless PRIVATE tobo_engine)
add_custom_command(TARGET tobo_headless POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${TOBO_FFMPEG_DLLS} "$<TARGET_FILE_DIR:tobo_headless>")

add_executable(tobo_shot "tests/shot.cpp")
target_link_libraries(tobo_shot PRIVATE tobo_engine)
target_include_directories(tobo_shot PRIVATE "${TOBO_DEPS}/ysfx/thirdparty/stb")
add_custom_command(TARGET tobo_shot POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${TOBO_FFMPEG_DLLS} "$<TARGET_FILE_DIR:tobo_shot>")

add_executable(tobo_bench "tests/bench.cpp")
target_link_libraries(tobo_bench PRIVATE tobo_engine)

# the sample view: the pointer moved as a hand would, and what the view and the markers do checked
add_executable(tobo_viewtest "tests/viewtest.cpp")
target_link_libraries(tobo_viewtest PRIVATE tobo_engine)

# MPE: the MIDI an MPE host sends, and the pitches that come out
add_executable(tobo_mpetest "tests/mpetest.cpp")
target_link_libraries(tobo_mpetest PRIVATE tobo_engine)

if(TOBO_BUILD_PLUGIN)
    include("plugin.cmake")
endif()
