// LKA Campus top bar: logo, transport, position, play mode, tempo, key, snap (mockup round 1). AGPLv3.
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"

namespace campus
{
class TopBar final : public juce::Component
{
public:
    TopBar (TimelineState&);
    void setSongTitle (const juce::String& name, bool unsaved) { title = name; dirty = unsaved; repaint(); }
    /** Re-reads the song and transport (called on every change and ~30 times a second while playing). */
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onAddVocalBooth;
    std::function<void()> onToggleMixer;
    void setMixerOpen (bool open) { mixerButton.setToggleState (open, juce::dontSendNotification); }

private:
    void editTempo();
    void pickKey();

    TimelineState& state;
    juce::String title { "Untitled" };
    bool dirty = false;
    ChipButton stopButton { {} }, playButton { {} }, recordButton { {}, lkc::T().pedal[1] }, loopButton { {} },
               patternButton { "Pattern" }, songButton { "Song" }, tempoButton { "140" }, keyButton { "C major" },
               stayButton { "Stay" }, snapButton { "Snap" }, mixerButton { "Mixer" }, boothButton { "Add vocal booth", lkc::T().pedal[1] };
    juce::Rectangle<int> lcdArea, statusArea;
    std::unique_ptr<juce::TextEditor> tempoEditor;
};
} // namespace campus
