# LoudKidAudio.cmake: brings LoudKidCore (and the plug-in repo's sources) into Campus.
#
# See docs/specs/05-shared-code.md. Usage, in any Campus CMake project, AFTER JUCE is added:
#
#   include("${CMAKE_CURRENT_LIST_DIR}/<path to>/cmake/LoudKidAudio.cmake")
#   target_link_libraries(<target> PRIVATE LoudKidCore)
#
# Sets:
#   CAMPUS_LKA_SOURCE_DIR   root of the loud-kid-audio checkout that was used
#   target LoudKidCore      the shared library (CMake INTERFACE library, namespace lkc)
#
# Options:
#   CAMPUS_LKA_DIR          path to a local loud-kid-audio clone; empty = download the pinned commit

include_guard(GLOBAL)

# The loud-kid-audio commit Campus builds against. Bump this in its own small PR
# after a LoudKidCore change has merged in loud-kid-audio.
set(CAMPUS_LKA_COMMIT "33f7cf36944b063751a5a5571af7db4f48fbb6cb") # PR 73: PluginEntry.cpp, VStrip live switch, Talent Show 0.3
set(CAMPUS_LKA_REPOSITORY "https://github.com/KingForADay933/loud-kid-audio.git")

set(CAMPUS_LKA_DIR "" CACHE PATH
    "Path to a local loud-kid-audio clone. Leave empty to download the pinned commit.")

if(NOT COMMAND juce_add_binary_data)
    message(FATAL_ERROR "LoudKidAudio.cmake: add JUCE before including this file (LoudKidCore needs it).")
endif()

if(CAMPUS_LKA_DIR)
    get_filename_component(CAMPUS_LKA_SOURCE_DIR "${CAMPUS_LKA_DIR}" ABSOLUTE)
    if(NOT EXISTS "${CAMPUS_LKA_SOURCE_DIR}/libs/LoudKidCore/CMakeLists.txt")
        message(FATAL_ERROR "CAMPUS_LKA_DIR=${CAMPUS_LKA_DIR} is not a loud-kid-audio clone "
                            "(no libs/LoudKidCore/CMakeLists.txt there).")
    endif()
    message(WARNING "Campus is using the LOCAL loud-kid-audio clone at ${CAMPUS_LKA_SOURCE_DIR}, "
                    "not the pinned commit ${CAMPUS_LKA_COMMIT}. Fine for development; "
                    "don't ship a build made this way.")
else()
    include(FetchContent)
    # loud-kid-audio has no top-level CMakeLists.txt, so this only downloads it.
    FetchContent_Declare(loud_kid_audio
        GIT_REPOSITORY "${CAMPUS_LKA_REPOSITORY}"
        GIT_TAG        "${CAMPUS_LKA_COMMIT}")
    FetchContent_MakeAvailable(loud_kid_audio)
    set(CAMPUS_LKA_SOURCE_DIR "${loud_kid_audio_SOURCE_DIR}")
    message(STATUS "Campus: loud-kid-audio at pinned commit ${CAMPUS_LKA_COMMIT}")
endif()

add_subdirectory("${CAMPUS_LKA_SOURCE_DIR}/libs/LoudKidCore" "${CMAKE_BINARY_DIR}/LoudKidCore")
