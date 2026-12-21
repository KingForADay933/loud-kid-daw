// LKA Campus: the clip FX strip (Spec 17). AGPLv3.
//
// Right-click an audio clip (or a range of a Vocal track's comp) and pick "Clip FX...": this
// small strip opens with 4 insert slots, the same picker as a track insert (Spec 11), and the
// "Cut tail at clip end" switch. The slots use the mixer's insert menu and plug-in windows.
#pragma once
#include "MixerPanel.h"
#include "Tips.h"

namespace campus
{
class ClipFxStrip final : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    /** ownerId: an audio clip on an Audio track, or a comp FX range. */
    ClipFxStrip (MixerPanel&, const juce::String& ownerId);
    /** A comp range opened from the menu and closed with no effect in it is taken back. */
    ~ClipFxStrip() override;

    /** Opens the strip in a call-out pointing at `area` (screen coordinates). */
    static void show (MixerPanel&, const juce::String& ownerId, juce::Rectangle<int> screenArea);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    static constexpr int width = 260, rowHeight = 26;

private:
    void timerCallback() override;
    juce::Rectangle<int> slotArea (int slot) const;
    juce::Rectangle<int> tailArea() const;
    juce::Rectangle<int> removeArea() const;
    juce::ValueTree owner() const;

    MixerPanel& mixer;
    const juce::String ownerId;
    juce::String lastState;
    int hoverSlot = -1;
    juce::TooltipWindow tipWindow { this, tips::delayMs };   // the call-out is its own window
};
} // namespace campus
