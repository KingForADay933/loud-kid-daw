// LKA Campus top bar: logo, transport, position, play mode, tempo, key, snap (mockup round 1). AGPLv3.
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"
#include "Keymap.h"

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
    /** Recording chips run window commands (Ctrl+K, Alt+L, punch, metronome). */
    std::function<void (Command)> onCommand;
    void setMixerOpen (bool open) { mixerButton.setToggleState (open, juce::dontSendNotification); }

private:
    void editTempo();
    void pickKey();
    void pickRoll();
    void pickMidi();

    TimelineState& state;
    juce::String title { "Untitled" };
    bool dirty = false;
    ChipButton stopButton { {} }, playButton { {} }, recordButton { {}, lkc::T().pedal[1] }, loopButton { {} },
               patternButton { "Pattern" }, songButton { "Song" }, tempoButton { "140" }, keyButton { "C major" },
               stayButton { "Stay" }, snapButton { "Snap" },
               rollButton { "Roll 2|1" }, punchButton { "Punch", lkc::T().pedal[1] }, loopRecButton { "Loop rec", lkc::T().pedal[1] },
               clickButton { "Click" }, autoButton { "Auto" }, captureButton { "Capture" }, midiButton { "MIDI" }, mixerButton { "Mixer" }, boothButton { "Add vocal booth", lkc::T().pedal[1] };
    juce::Rectangle<int> lcdArea, statusArea;
    std::unique_ptr<juce::TextEditor> tempoEditor;
};
} // namespace campus
