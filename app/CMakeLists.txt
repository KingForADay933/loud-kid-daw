# LKA Campus app: the main window and the arrangement timeline (Spec 9). AGPLv3.
#
#   CampusTimeline       headless timeline logic (view, snap, tools, edits); INTERFACE library
#   Campus               the app (needs LoudKidCore for the Loud Kid look and fonts)
#   CampusTimelineTests  headless tests for CampusTimeline (no LoudKidCore needed)
#
# Playback goes through campus::Transport (src/transport/Transport.h). Until the engine
# library is joined up, the app uses StubTransport, which is silent.

add_library(CampusTimeline INTERFACE)
target_sources(CampusTimeline INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/TimelineView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/Tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline/TimelineEdits.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport/StubTransport.cpp)
target_include_directories(CampusTimeline INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/timeline
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport)
target_link_libraries(CampusTimeline INTERFACE CampusModel juce::juce_graphics)

set(CAMPUS_APP_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

if(CAMPUS_APP_TESTS)
    juce_add_console_app(CampusTimelineTests PRODUCT_NAME "Campus Timeline Tests")
    target_sources(CampusTimelineTests PRIVATE tests/TimelineTests.cpp)
    target_compile_definitions(CampusTimelineTests PRIVATE ${CAMPUS_APP_DEFS})
    target_link_libraries(CampusTimelineTests
        PRIVATE
            CampusTimeline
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
        src/ui/LaneCanvas.cpp
        src/ui/MainComponent.cpp
        src/ui/DemoSong.cpp)
    target_include_directories(Campus PRIVATE src/ui)

    target_compile_definitions(Campus PRIVATE
        ${CAMPUS_APP_DEFS}
        CAMPUS_VERSION="${PROJECT_VERSION}"
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Campus,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Campus,JUCE_VERSION>")

    target_link_libraries(Campus
        PRIVATE
            CampusTimeline
            LoudKidCore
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
