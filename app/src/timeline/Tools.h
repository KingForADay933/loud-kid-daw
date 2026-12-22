// LKA Campus timeline tools (Spec 9, "Tools" and "The Smart tool"). AGPLv3.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <optional>

namespace campus
{
/** FL Studio's tools on FL's letters, plus the Pro Tools-style Smart tool. Draw is the default. */
enum class Tool { draw, paint, slice, slip, mute, erase, select, playback, smart };

inline constexpr Tool allTools[] { Tool::draw, Tool::paint, Tool::slice, Tool::slip, Tool::mute,
                                   Tool::erase, Tool::select, Tool::playback, Tool::smart };

/** 'P', 'B', 'C', 'S', 'T', 'D', 'E', 'Y', 'W'. */
char keyFor (Tool);
std::optional<Tool> toolForKey (juce::juce_wchar key);
juce::String nameOf (Tool);
/** One line for the help strip. */
juce::String helpFor (Tool);

/** Tapping a tool's letter switches to it for good; holding it switches only while held
    (hold C, cut, let go). A press counts as a hold if the mouse was used while the key was
    down, or the key stayed down longer than holdMs. */
class ToolSwitcher
{
public:
    static constexpr int holdMs = 350;

    Tool getActive() const { return held ? *held : current; }
    Tool getCurrent() const { return current; }
    bool isHolding() const { return held.has_value(); }

    void setCurrent (Tool t) { current = t; held.reset(); }
    void keyDown (Tool t, juce::uint32 nowMs);
    void keyUp (Tool t, juce::uint32 nowMs);
    /** The mouse did something while a tool key was held: the press is a hold. */
    void noteMouseUsed() { if (held) usedWhileHeld = true; }

private:
    Tool current = Tool::draw;
    std::optional<Tool> held;
    juce::uint32 pressedAt = 0;
    bool usedWhileHeld = false;
};

/** Where on a clip the mouse is (Spec 9). Edges trim, and top corners and the ends of drawn fades
    fade, in every tool; the halves matter for the Smart tool only. */
enum class ClipZone { trimStart, trimEnd, fadeIn, fadeOut, upperHalf, lowerHalf };

struct ZoneSizes
{
    static constexpr float edgePx = 6.0f, cornerPx = 10.0f, narrowClipPx = 40.0f;
    /** The length handle at the end of a drawn fade: how far to each side, and how far down. */
    static constexpr float fadeHandleHalfWidthPx = 8.0f, fadeHandleDepthPx = 12.0f;
};

/** Zones shrink on clips narrower than 40 px so the move zone stays usable. Pattern clips have
    no fade corners. */
ClipZone zoneAt (juce::Rectangle<float> clip, juce::Point<float> mouse, bool hasFades);

/** How wide a clip's fades are on screen; 0 = no fade on that side. */
struct FadeWidths { float in = 0.0f, out = 0.0f; };

/** Where a fade's length handle sits: the top of the fade line, kept inside the clip. */
float fadeHandleX (juce::Rectangle<float> clip, bool fadeIn, float fadeWidth);
/** The fade whose length handle is under the mouse, if any. */
std::optional<ClipZone> fadeHandleAt (juce::Rectangle<float> clip, juce::Point<float> mouse, FadeWidths);
/** An audio clip's zones: a drawn fade is grabbed by its length handle wherever that is, and
    everything else is as above. */
ClipZone zoneAt (juce::Rectangle<float> clip, juce::Point<float> mouse, FadeWidths);

/** What a press on a clip does in the given tool, before modifiers that apply to every tool
    (Ctrl = range, Shift = copy) are considered. */
enum class ClipAction { none, move, trimStart, trimEnd, fadeIn, fadeOut, selectRange, slice, slip,
                        toggleMute, erase, audition, boxSelect, paint };

ClipAction actionOnClip (Tool, ClipZone);
/** What a press on an empty part of a lane does. */
ClipAction actionOnEmpty (Tool, bool shiftHeld);
} // namespace campus
