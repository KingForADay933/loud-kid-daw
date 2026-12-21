# LKA Campus session model and session file (Specs 1 and 2). AGPLv3.
#
# CampusModel is an INTERFACE library: its sources compile into whichever app or test links it,
# together with that target's JUCE modules, so JUCE is only built once per target.

add_library(CampusModel INTERFACE)
target_sources(CampusModel INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Ids.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Schema.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/TempoMap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/GainLine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Automation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Model.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SongDocument.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/UndoJournal.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Editor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/NewSong.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Migration.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SessionJson.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SongFolder.cpp)
target_include_directories(CampusModel INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(CampusModel INTERFACE
    juce::juce_core
    juce::juce_events
    juce::juce_data_structures
    juce::juce_cryptography)

if(CAMPUS_MODEL_TESTS)
    juce_add_console_app(CampusModelTests PRODUCT_NAME "Campus Model Tests")
    target_sources(CampusModelTests PRIVATE tests/ModelTests.cpp)
    target_compile_definitions(CampusModelTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0
        CAMPUS_MODEL_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(CampusModelTests
        PRIVATE
            CampusModel
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME CampusModelTests COMMAND CampusModelTests)
endif()
