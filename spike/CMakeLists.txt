# LKA Campus engine spike (Phase 0). AGPLv3.
# Throwaway app that proves Spec 3 (engine threading) and Spec 4 (recording path).

# Record which commit the results came from.
find_package(Git QUIET)
set(CAMPUS_GIT_COMMIT "unknown")
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE CAMPUS_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()

set(CAMPUS_ENGINE_SOURCES
    src/engine/RtCheck.cpp
    src/engine/WavFile.cpp
    src/engine/Processors.cpp
    src/engine/Sources.cpp
    src/engine/Graph.cpp
    src/engine/Recorder.cpp
    src/engine/Engine.cpp
    src/engine/Scene.cpp)

set(CAMPUS_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    CAMPUS_GIT_COMMIT="${CAMPUS_GIT_COMMIT}")

if(CAMPUS_SPIKE_APP)
    juce_add_gui_app(CampusSpike
        PRODUCT_NAME "Campus Engine Spike"
        COMPANY_NAME "Loud Kid Audio"
        BUNDLE_ID com.loudkidaudio.campusspike
        VERSION 0.0.1)

    target_sources(CampusSpike PRIVATE
        ${CAMPUS_ENGINE_SOURCES}
        src/app/Main.cpp
        src/app/SystemInfo.cpp
        src/app/DeviceHost.cpp
        src/app/TestMedia.cpp
        src/app/Checks.cpp
        src/app/Report.cpp
        src/app/MainComponent.cpp)

    target_include_directories(CampusSpike PRIVATE src/engine src/app)

    target_compile_definitions(CampusSpike PRIVATE
        ${CAMPUS_COMMON_DEFS}
        JUCE_ASIO=1          # bundled ASIO headers (Steinberg ASIO SDK, GPLv3 option)
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:CampusSpike,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:CampusSpike,JUCE_VERSION>")

    target_link_libraries(CampusSpike
        PRIVATE
            juce::juce_audio_basics
            juce::juce_audio_devices
            juce::juce_audio_formats
            juce::juce_audio_utils
            juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(WIN32)
        target_link_libraries(CampusSpike PRIVATE psapi)
    elseif(UNIX AND NOT APPLE)
        # Linux is only for development runs of the spike (JACK can patch Out 2 to In 2 in software).
        target_compile_definitions(CampusSpike PRIVATE JUCE_JACK=1)
    endif()
endif()

if(CAMPUS_SPIKE_TESTS)
    juce_add_console_app(CampusEngineTests PRODUCT_NAME "Campus Engine Tests")
    target_sources(CampusEngineTests PRIVATE ${CAMPUS_ENGINE_SOURCES} tests/EngineTests.cpp)
    target_include_directories(CampusEngineTests PRIVATE src/engine)
    target_compile_definitions(CampusEngineTests PRIVATE ${CAMPUS_COMMON_DEFS})
    target_link_libraries(CampusEngineTests
        PRIVATE
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_core
            juce::juce_events
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME CampusEngineTests COMMAND CampusEngineTests)
endif()
