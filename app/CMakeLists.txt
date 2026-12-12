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
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mixer/PluginWindowLogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/export/ExportLogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vocal/VocalLogic.cpp)
target_include_directories(CampusTimeline INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patterns
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mixer
    ${CMAKE_CURRENT_SOURCE_DIR}/src/export
    ${CMAKE_CURRENT_SOURCE_DIR}/src/vocal
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport)
target_link_libraries(CampusTimeline INTERFACE CampusModel juce::juce_graphics juce::juce_gui_basics)   # gui_basics: KeyPress (plug-in window keys)

set(CAMPUS_APP_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

if(CAMPUS_APP_TESTS)
    juce_add_console_app(CampusTimelineTests PRODUCT_NAME "Campus Timeline Tests")
    target_sources(CampusTimelineTests PRIVATE tests/TimelineTests.cpp tests/PatternTests.cpp tests/MixerTests.cpp tests/ExportTests.cpp tests/VocalTests.cpp tests/ImportTests.cpp
        src/audio/Ducker.cpp src/audio/AudioImport.cpp src/ui/Keymap.cpp)
    target_include_directories(CampusTimelineTests PRIVATE src/audio ${CMAKE_SOURCE_DIR}/engine/src)
    target_compile_definitions(CampusTimelineTests PRIVATE ${CAMPUS_APP_DEFS}
        CAMPUS_APP_TEST_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(CampusTimelineTests
        PRIVATE
            CampusTimeline
            juce::juce_audio_basics
            juce::juce_audio_formats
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
        src/ui/PluginKeyHook.cpp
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
        src/audio/AudioImport.cpp
        src/audio/EngineTransport.cpp
        src/audio/Exporter.cpp
        src/ui/ExportPanel.cpp
        src/ui/PluginPicker.cpp
        src/ui/PluginsWindow.cpp
        src/plugins/PluginCatalog.cpp
        src/plugins/CrashMarker.cpp
        src/plugins/PluginHost.cpp
        src/plugins/Vst3Insert.cpp)
    target_include_directories(Campus PRIVATE src/ui src/audio src/plugins)

    # VST3 hosting (Spec 11). Plug-ins are scanned in CampusScan, a helper next to Campus.exe,
    # so a plug-in that crashes while being scanned takes down the helper, not Campus.
    juce_add_console_app(CampusScan PRODUCT_NAME "CampusScan")
    target_sources(CampusScan PRIVATE scan/ScanMain.cpp src/plugins/PluginCatalog.cpp)
    target_include_directories(CampusScan PRIVATE src/plugins ${CMAKE_SOURCE_DIR}/model/src)
    target_compile_definitions(CampusScan PRIVATE ${CAMPUS_APP_DEFS} JUCE_PLUGINHOST_VST3=1)
    target_link_libraries(CampusScan
        PRIVATE
            CampusModel
            juce::juce_audio_processors_headless
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_dependencies(Campus CampusScan)
    add_custom_command(TARGET Campus POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:CampusScan>" "$<TARGET_FILE_DIR:Campus>/"
        VERBATIM)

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
        JUCE_PLUGINHOST_VST3=1   # Spec 11 (the VST3 SDK is MIT-licensed)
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

# Plug-in hosting and export tests (Specs 11, 12): two tiny VST3s built here (an effect and an
# instrument), scanned through the real CampusScan helper, loaded into the real engine, and
# rendered through the real exporter.
if(CAMPUS_APP AND CAMPUS_APP_TESTS)
    foreach(kind Fx Synth)
        set(t CampusTest${kind})
        if(kind STREQUAL "Synth")
            set(code CtSy)
            set(synth TRUE)
            set(synthFlag 1)
        else()
            set(code CtFx)
            set(synth FALSE)
            set(synthFlag 0)
        endif()
        juce_add_plugin(${t}
            PRODUCT_NAME "Campus Test ${kind}"
            COMPANY_NAME "Campus Tests"
            BUNDLE_ID com.loudkidaudio.campus.test${kind}
            PLUGIN_MANUFACTURER_CODE Cmps
            PLUGIN_CODE ${code}
            FORMATS VST3
            IS_SYNTH ${synth}
            NEEDS_MIDI_INPUT ${synth}
            COPY_PLUGIN_AFTER_BUILD FALSE)
        target_sources(${t} PRIVATE tests/plugins/TestPlugin.cpp)
        target_compile_definitions(${t} PUBLIC ${CAMPUS_APP_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0
            CAMPUS_TEST_SYNTH=${synthFlag})
        target_link_libraries(${t} PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    endforeach()

    juce_add_console_app(CampusPluginTests PRODUCT_NAME "Campus Plug-in Tests")
    target_sources(CampusPluginTests PRIVATE
        tests/PluginTests.cpp
        src/plugins/PluginCatalog.cpp
        src/plugins/CrashMarker.cpp
        src/plugins/Vst3Insert.cpp
        src/audio/Exporter.cpp)
    target_include_directories(CampusPluginTests PRIVATE src/plugins src/audio)
    target_compile_definitions(CampusPluginTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1
        CAMPUS_SCAN_EXE="$<TARGET_FILE:CampusScan>"
        CAMPUS_TEST_FX="$<TARGET_FILE_DIR:CampusTestFx_VST3>"
        CAMPUS_TEST_SYNTH_PLUGIN="$<TARGET_FILE_DIR:CampusTestSynth_VST3>")
    target_link_libraries(CampusPluginTests
        PRIVATE
            CampusTimeline
            CampusEngine
            LoudKidCore
            juce::juce_audio_processors
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_dependencies(CampusPluginTests CampusScan CampusTestFx_VST3 CampusTestSynth_VST3)
    add_test(NAME CampusPluginTests COMMAND CampusPluginTests)
endif()
