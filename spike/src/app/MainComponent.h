// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Checks.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace campus
{
/** The spike's only window: device picker, transport, counters, and the six checks. */
class MainComponent : public juce::Component, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshStatus();
    void refreshChecks();
    void togglePlay();
    void toggleRecord();
    bool fullLength() const { return fullToggle.getToggleState(); }

    AppCore core;
    CheckRunner runner { core };

    juce::AudioDeviceSelectorComponent selector { core.device->manager(), 0, 2, 0, 2, false, false, false, false };

    juce::TextButton prepareButton { "Prepare test clips" }, playButton { "Play 16 tracks" }, recordButton { "Record In 1 + In 2" };
    juce::ToggleButton fullToggle { "Full gate length (30 min runs)" };
    juce::TextButton runAllButton { "Run all (except crash)" }, stopButton { "Stop check" };
    juce::TextButton killButton { "Kill the app now" };
    juce::TextButton yesButton, noButton, showTakeButton { "Show take folder" };
    juce::TextButton saveButton { "Save report" }, copyButton { "Copy report" }, openResultsButton { "Open results folder" };

    struct Row
    {
        juce::TextButton run { "Run" };
        juce::Label title, status;
    };
    std::array<Row, numChecks> rows;

    juce::Label liveLabel, questionLabel, footer;
    juce::TextEditor statusBox;
    juce::TooltipWindow tooltips { this };
    std::optional<CheckId> askingFor;
    // Unattended development run: CAMPUS_SPIKE_AUTORUN=quick | crash | report (see spike/README.md)
    void autorunTick();
    int autorunStage = -1, autorunKillDelay = 0;
    juce::String autorunMode;
    bool manualRecording = false;
};
}
