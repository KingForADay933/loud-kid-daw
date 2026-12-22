// LKA Campus: the window every single-module effect shares (Spec 25). AGPLv3.
//
// Top row: On switch, name, preset menu, Save, A/B, Compare, Simple/Advanced, output meters.
// Then the Mode buttons, always visible, then the knobs of the view that is open.
#pragma once
#include "ModuleEffect.h"
#include <LoudKidCore/ui/ModuleControls.h>

namespace campus
{
class EffectEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EffectEditor (ModuleEffect&);
    ~EffectEditor() override;

    /** The insert slot's bypass; the mixer sets these. */
    std::function<bool()> isBypassed;
    std::function<void (bool)> setBypassed;

    void setAdvanced (bool);
    /** Follows the parameters, undo and the insert slot (also runs on a timer). */
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Control { juce::String name; std::unique_ptr<lkc::ParamControl> view; };

    void timerCallback() override;
    void showPresetMenu();
    void askToSave();
    void save (const juce::String& name);
    std::vector<Control*> shownControls();
    int heightFor (bool advanced) const;

    ModuleEffect& fx;
    lkc::LkaLookAndFeel look;
    juce::RangedAudioParameter& mode;
    juce::Label title;
    juce::ToggleButton on { "On" }, wetOnly { "Wet only" };
    juce::TextButton preset, saveButton { "Save" }, slotA { "A" }, slotB { "B" }, compare { "Compare" }, view;
    std::vector<std::unique_ptr<juce::TextButton>> modes;
    std::vector<Control> controls;
    juce::AudioProcessorValueTreeState::ButtonAttachment wetAttachment;
    lkc::LevelMeter left { "L" }, right { "R" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectEditor)
};
} // namespace campus
