# LKA Campus engine (Specs 3 and 4, driven by the session model of Specs 1 and 2). AGPLv3.
#
# CampusEngine is an INTERFACE library like CampusModel: its sources compile into whichever app or
# test links it. It needs no audio-device code; CampusEngineDevice adds the device host
# (juce_audio_devices: ASIO, WASAPI) for apps.

add_library(CampusEngine INTERFACE)
target_sources(CampusEngine INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/RtCheck.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/WavFile.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Snapshot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Streaming.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Recorder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Capture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Preview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Takes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Engine.cpp)
target_include_directories(CampusEngine INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(CampusEngine INTERFACE
    CampusModel
    juce::juce_audio_basics
    juce::juce_audio_formats)

add_library(CampusEngineDevice INTERFACE)
target_sources(CampusEngineDevice INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/DeviceHost.cpp)
target_link_libraries(CampusEngineDevice INTERFACE CampusEngine juce::juce_audio_devices)

if(CAMPUS_ENGINE_TESTS)
    juce_add_console_app(CampusEngineLibTests PRODUCT_NAME "Campus Engine Library Tests")
    target_sources(CampusEngineLibTests PRIVATE
        tests/EngineLibTests.cpp
        src/RtCheckAlloc.cpp)
    target_compile_definitions(CampusEngineLibTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0)
    target_link_libraries(CampusEngineLibTests
        PRIVATE
            CampusEngine
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME CampusEngineLibTests COMMAND CampusEngineLibTests)
endif()

if(CAMPUS_ENGINE_TESTS)
    # Builds the device host on every CI run; run it on a PC to list the drivers Campus can see.
    juce_add_console_app(CampusEngineDeviceCheck PRODUCT_NAME "Campus Engine Device Check")
    target_sources(CampusEngineDeviceCheck PRIVATE tests/DeviceCheck.cpp)
    target_compile_definitions(CampusEngineDeviceCheck PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0
        JUCE_ASIO=1          # bundled ASIO headers (Steinberg ASIO SDK, GPLv3 option), as in the spike
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=0)
    if(UNIX AND NOT APPLE)
        # Linux builds are for development only; no ALSA/JACK headers needed.
        target_compile_definitions(CampusEngineDeviceCheck PRIVATE JUCE_ALSA=0 JUCE_JACK=0)
    endif()
    target_link_libraries(CampusEngineDeviceCheck
        PRIVATE
            CampusEngineDevice
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
