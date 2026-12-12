# LKA Campus app: the main window and the arrangement timeline (Spec 9). AGPLv3.
#
#   CampusTimeline       headless timeline logic (view, snap, tools, edits); INTERFACE library
#   Campus               the app (needs LoudKidCore for the Loud Kid look and fonts)
#   CampusTimelineTests  headless tests for CampusTimeline (no LoudKidCore needed)
#
# Playback goes through campus::Transport (src/transport/Transport.h). The app plays it with
# EngineTransport (src/audio: the engine/ library and the audio device). Talent Show is compiled
# in from loud-kid-audio as the built-in instrument, and the starter kit (resources/starter-kit,
# CC0) is copied next to the app as "StarterKit".

add_library(CampusTimeline INTERFACE)
target_sources(CampusTimeline INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/TimelineView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/Tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/TimelineEdits.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patterns/PatternLogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport/StubTransport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mixer/MixerLogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vocal/VocalLogic.cpp)
target_include_directories(CampusTimeline INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patterns
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mixer
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vocal
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport)
target_link_libraries(CampusTimeline INTERFACE CampusModel juce::juce_graphics)

set(CAMPUS_APP_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

if(CAMPUS_APP_TESTS)
    juce_add_console_app(CampusTimelineTests PRODUCT_NAME "Campus Timeline Tests")
    target_sources(CampusTimelineTests PRIVATE tests/TimelineTests.cpp tests/PatternTests.cpp tests/MixerTests.cpp tests/VocalTests.cpp src/audio/Ducker.cpp)
    target_include_directories(CampusTimelineTests PRIVATE src/audio ${CMAKE_SOURCE_DIR}/engine/src)
    target_compile_definitions(CampusTimelineTests PRIVATE ${CAMPUS_APP_DEFS})
    target_link_libraries(CampusTimelineTests
        PRIVATE
            CampusTimeline
            juce::juce_audio_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME CampusTimelineTests COMMAND CampusTimelineTests)
endif()

if(CAMPUS_APP)
    include("${CMAKE_SOURCE_DIR}/cmake/LoudKidAudio.cmake")

    juce_add_gui_app(Campus
        PRODUCT_NAME "Campus"
        COMPANY_NAME "Loud Kid Audio"
        BUNDLE_ID com.loudkidaudio.campus
        VERSION ${PROJECT_VERSION})

    target_sources(Campus PRIVATE
        src/ui/Main.cpp
        src/ui/CampusLook.cpp
        src/ui/Keymap.cpp
        src/ui/SongSession.cpp
        src/ui/WaveformCache.cpp
        src/ui/TimelineState.cpp
        src/ui/TopBar.cpp
        src/ui/BrowserPanel.cpp
        src/ui/TimelinePanel.cpp
        src/ui/MixerPanel.cpp
        src/ui/LaneCanvas.cpp
        src/ui/LaneCanvasComp.cpp
        src/ui/MainComponent.cpp
        src/ui/DemoSong.cpp
        src/ui/BottomPanel.cpp
        src/ui/StepGridPanel.cpp
        src/ui/PianoRollPanel.cpp
        src/ui/VocalBoothPanel.cpp
        src/audio/StarterKit.cpp
        src/audio/BuiltinInstruments.cpp
        src/audio/BuiltinInserts.cpp
        src/audio/Ducker.cpp
        src/audio/EngineTransport.cpp)
    target_include_directories(Campus PRIVATE src/ui src/audio)

    # Talent Show, compiled in (Spec 7). Its entry point stays out: Campus defines
    # lkc::productSettingsName() itself and needs no createPluginFilter().
    set(CAMPUS_TALENTSHOW_DIR "${CAMPUS_LKA_SOURCE_DIR}/plugins/TalentShow")
    foreach(src ChopMap PadSettings SampleSource PitchShifter SamplerEngine Parameters PluginProcessor WaveformView PluginEditor)
        target_sources(Campus PRIVATE "${CAMPUS_TALENTSHOW_DIR}/Source/${src}.cpp")
    endforeach()
    target_include_directories(Campus PRIVATE
        "${CAMPUS_TALENTSHOW_DIR}/Source"
        "${CAMPUS_LKA_SOURCE_DIR}/libs/third_party/signalsmith")

    # VStrip, Assembly and Honor Roll, compiled in the same way (Spec 10): each plug-in's
    # <NAME>_SOURCES list, without its PluginEntry.cpp. Their headers are included by path
    # ("VStrip/Source/PluginProcessor.h"), so the four products' same-named files never mix.
    # Versions are read from each plug-in's own CMakeLists.txt, so a pin bump carries them.
    function(campus_lka_version plugin out)
        file(STRINGS "${CAMPUS_LKA_SOURCE_DIR}/plugins/${plugin}/CMakeLists.txt" line
             REGEX "^project\\(${plugin} VERSION [0-9.]+")
        string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" v "${line}")
        set(${out} "${v}" PARENT_SCOPE)
    endfunction()
    campus_lka_version(VStrip CAMPUS_VSTRIP_VERSION)
    campus_lka_version(Assembly CAMPUS_ASSEMBLY_VERSION)
    campus_lka_version(HonorRoll CAMPUS_HONORROLL_VERSION)
    campus_lka_version(TalentShow CAMPUS_TALENTSHOW_VERSION)
    foreach(src FactoryPresets Parameters PluginProcessor PluginEditor)
        target_sources(Campus PRIVATE "${CAMPUS_LKA_SOURCE_DIR}/plugins/VStrip/Source/${src}.cpp")
    endforeach()
    foreach(src BusModules FactoryPresets VocalDetector Parameters PluginProcessor PluginEditor)
        target_sources(Campus PRIVATE "${CAMPUS_LKA_SOURCE_DIR}/plugins/Assembly/Source/${src}.cpp")
    endforeach()
    foreach(src FactoryPresets MasterModules Parameters PluginProcessor PluginEditor)
        target_sources(Campus PRIVATE "${CAMPUS_LKA_SOURCE_DIR}/plugins/HonorRoll/Source/${src}.cpp")
    endforeach()
    target_include_directories(Campus PRIVATE "${CAMPUS_LKA_SOURCE_DIR}/plugins")

    # The starter kit: copied next to the app after each build; developer builds can also read
    # it straight from the source tree.
    set(CAMPUS_KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/starter-kit")
    add_custom_command(TARGET Campus POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CAMPUS_KIT_DIR}" "$<TARGET_FILE_DIR:Campus>/StarterKit"
        VERBATIM)

    target_compile_definitions(Campus PRIVATE
        ${CAMPUS_APP_DEFS}
        CAMPUS_VERSION="${PROJECT_VERSION}"
        CAMPUS_STARTER_KIT_SOURCE="${CAMPUS_KIT_DIR}"
        TALENTSHOW_VERSION_STRING="${CAMPUS_TALENTSHOW_VERSION}"
        VSTRIP_VERSION_STRING="${CAMPUS_VSTRIP_VERSION}"
        VSTRIP_RELEASE_LABEL="Beta 1"
        ASSEMBLY_VERSION_STRING="${CAMPUS_ASSEMBLY_VERSION}"
        ASSEMBLY_RELEASE_LABEL="Beta 1"
        HONORROLL_VERSION_STRING="${CAMPUS_HONORROLL_VERSION}"
        JUCE_ASIO=1          # bundled ASIO headers (GPLv3 option), as in the spike and the engine
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Campus,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Campus,JUCE_VERSION>")

    target_link_libraries(Campus
        PRIVATE
            CampusTimeline
            CampusEngineDevice
            LoudKidCore
            juce::juce_audio_devices
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_audio_processors
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_gui_basics
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
