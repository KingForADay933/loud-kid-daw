# lkc-smoke: proves LoudKidCore builds and runs inside Campus's build, outside the
# plug-in repo (docs/specs/05-shared-code.md). Console app; no UI, no audio device.
#
#   cmake -B build -G "Visual Studio 18 2026" -A x64      (Windows)
#   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release    (Linux)
#   cmake --build build --config Release
#   then run lkc-smoke from build/lkc-smoke_artefacts/Release/  -> prints "LKC SMOKE PASSED"
#
# Add -DCAMPUS_LKA_DIR=<path to loud-kid-audio clone> to build against a local clone.
cmake_minimum_required(VERSION 3.22)
project(LkcSmoke VERSION 0.1.0 LANGUAGES C CXX)

# Same runtime and language settings as the plug-ins.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CAMPUS_JUCE_DIR "" CACHE PATH "Path to a local JUCE 9.0.6 checkout. Leave empty to download JUCE automatically.")
if(CAMPUS_JUCE_DIR)
    add_subdirectory("${CAMPUS_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/LoudKidAudio.cmake")

# LoudKidCore must stay free of plug-in code (spec 5): no JucePlugin_* macros and
# no includes that reach into plugins/. Checked at configure time.
file(GLOB_RECURSE _lkc_files "${CAMPUS_LKA_SOURCE_DIR}/libs/LoudKidCore/include/*.h"
                             "${CAMPUS_LKA_SOURCE_DIR}/libs/LoudKidCore/src/*.cpp")
foreach(_f IN LISTS _lkc_files)
    file(STRINGS "${_f}" _bad REGEX "JucePlugin_|#include[ \t]*[\"<][^\">]*plugins/|JuceHeader\\.h")
    if(_bad)
        message(FATAL_ERROR "LoudKidCore must not depend on plug-in code: ${_f}: ${_bad}")
    endif()
endforeach()

juce_add_console_app(lkc-smoke PRODUCT_NAME "lkc-smoke")
target_sources(lkc-smoke PRIVATE main.cpp)
target_compile_definitions(lkc-smoke PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(lkc-smoke PRIVATE
    LoudKidCore
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
