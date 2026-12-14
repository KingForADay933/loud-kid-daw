# LKA Campus. AGPLv3.
cmake_minimum_required(VERSION 3.22)
project(LKACampus VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CAMPUS_SPIKE_APP "Build the engine spike app (needs the GUI modules)" ON)
option(CAMPUS_SPIKE_TESTS "Build the headless engine tests" ON)
option(CAMPUS_MODEL_TESTS "Build the session model and file format tests" ON)
option(CAMPUS_APP "Build the Campus app (downloads loud-kid-audio for the Loud Kid look)" ON)
option(CAMPUS_APP_TESTS "Build the headless timeline tests" ON)
option(CAMPUS_ENGINE_TESTS "Build the engine library tests" ON)

if(WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "This is a 32-bit compiler. Campus builds 64-bit only. Delete the build folder, then "
        "open the x64 developer shell (see spike/README.md, step 3) and configure again.")
endif()

include(FetchContent)
# JUCE 9.0.6, the version Loud Kid Audio builds on. Point FETCHCONTENT_SOURCE_DIR_JUCE
# at a local checkout to skip the download.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

enable_testing()
add_subdirectory(third_party/sqlite)
add_subdirectory(model)
add_subdirectory(engine)
add_subdirectory(spike)
add_subdirectory(app)
