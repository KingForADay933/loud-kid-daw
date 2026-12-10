# LKA Campus. AGPLv3.
cmake_minimum_required(VERSION 3.22)
project(LKACampus VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CAMPUS_SPIKE_APP "Build the engine spike app (needs the GUI modules)" ON)
option(CAMPUS_SPIKE_TESTS "Build the headless engine tests" ON)

include(FetchContent)
# JUCE 9.0.6, the version Loud Kid Audio builds on. Point FETCHCONTENT_SOURCE_DIR_JUCE
# at a local checkout to skip the download.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(spike)
