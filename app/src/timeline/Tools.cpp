// LKA Campus timeline tools. AGPLv3.
#include "Tools.h"

namespace campus
{
namespace
{
struct ToolInfo { Tool tool; char key; const char* name; const char* help; };
const ToolInfo toolInfo[] {
    { Tool::draw,     'P', "Draw",     "Draw: click empty space to place the current clip, drag a clip to move it, right-click deletes. P" },
    { Tool::paint,    'B', "Paint",    "Paint: drag along a lane to lay copies of the current clip back to back. B" },
    { Tool::slice,    'C', "Slice",    "Slice: drag down across tracks to cut every clip under the line; Shift+click cuts one clip. C" },
    { Tool::slip,     'S', "Slip",     "Slip: drag inside a clip to slide its audio or notes while its edges stay put. S" },
    { Tool::mute,     'T', "Mute",     "Mute: click or drag across clips to mute or unmute them. T" },
    { Tool::erase,    'D', "Delete",   "Delete: click or drag across clips to delete them. D" },
    { Tool::select,   'E', "Select",   "Select: drag a box to select clips; Shift adds or removes. E" },
    { Tool::playback, 'Y', "Playback", "Playback: hold the mouse on a clip to hear the song from there. Y" },
    { Tool::smart,    'W', "Smart",    "Smart: edges trim, top corners fade, upper half selects a range, lower half moves. W" },
};

const ToolInfo& info (Tool t)
{
    for (auto& i : toolInfo)
        if (i.tool == t) return i;
    return toolInfo[0];
}
} // namespace

char keyFor (Tool t) { return info (t).key; }
juce::String nameOf (Tool t) { return info (t).name; }
juce::String helpFor (Tool t) { return info (t).help; }

std::optional<Tool> toolForKey (juce::juce_wchar key)
{
    const auto upper = juce::CharacterFunctions::toUpperCase (key);
    for (auto& i : toolInfo)
        if ((juce::juce_wchar) i.key == upper) return i.tool;
    return std::nullopt;
}

void ToolSwitcher::keyDown (Tool t, juce::uint32 nowMs)
{
    if (held == t) return; // key repeat
    held = t;
    pressedAt = nowMs;
    usedWhileHeld = false;
}

void ToolSwitcher::keyUp (Tool t, juce::uint32 nowMs)
{
    if (held != t) return;
    const bool wasHold = usedWhileHeld || nowMs - pressedAt > (juce::uint32) holdMs;
    held.reset();
    if (! wasHold)
        current = t;
}

ClipZone zoneAt (juce::Rectangle<float> clip, juce::Point<float> p, bool hasFades)
{
    const float scale = clip.getWidth() < ZoneSizes::narrowClipPx ? clip.getWidth() / ZoneSizes::narrowClipPx : 1.0f;
    const float edge = juce::jmax (2.0f, ZoneSizes::edgePx * scale);
    const float corner = juce::jmax (3.0f, ZoneSizes::cornerPx * scale);
    const float dx0 = p.x - clip.getX(), dx1 = clip.getRight() - p.x, dy = p.y - clip.getY();

    if (hasFades && dy <= corner)
    {
        if (dx0 <= corner) return ClipZone::fadeIn;
        if (dx1 <= corner) return ClipZone::fadeOut;
    }
    if (dx0 <= edge) return ClipZone::trimStart;
    if (dx1 <= edge) return ClipZone::trimEnd;
    return dy < clip.getHeight() * 0.5f ? ClipZone::upperHalf : ClipZone::lowerHalf;
}

float fadeHandleX (juce::Rectangle<float> clip, bool fadeIn, float fadeWidth)
{
    return juce::jlimit (clip.getX(), juce::jmax (clip.getX(), clip.getRight()),
                         fadeIn ? clip.getX() + fadeWidth : clip.getRight() - fadeWidth);
}

std::optional<ClipZone> fadeHandleAt (juce::Rectangle<float> clip, juce::Point<float> p, FadeWidths fades)
{
    // Low lanes keep their lower half for the body; narrow clips get narrower handles.
    const float depth = juce::jmin (ZoneSizes::fadeHandleDepthPx, clip.getHeight() * 0.5f);
    if (! clip.contains (p) || p.y - clip.getY() > depth) return std::nullopt;
    const float reach = ZoneSizes::fadeHandleHalfWidthPx * juce::jmin (1.0f, clip.getWidth() / ZoneSizes::narrowClipPx);

    const float inX = fadeHandleX (clip, true, fades.in), outX = fadeHandleX (clip, false, fades.out);
    const float toIn = std::abs (p.x - inX), toOut = std::abs (p.x - outX);
    const bool onIn = fades.in > 0.0f && toIn <= reach;
    const bool onOut = fades.out > 0.0f && toOut <= reach;
    if (onIn && onOut)
    {
        // The nearer one. Where the two meet exactly, each is grabbed from its own fade's side.
        if (juce::approximatelyEqual (toIn, toOut)) return p.x < inX ? ClipZone::fadeIn : ClipZone::fadeOut;
        return toIn < toOut ? ClipZone::fadeIn : ClipZone::fadeOut;
    }
    if (onIn) return ClipZone::fadeIn;
    if (onOut) return ClipZone::fadeOut;
    return std::nullopt;
}

ClipZone zoneAt (juce::Rectangle<float> clip, juce::Point<float> p, FadeWidths fades)
{
    if (auto handle = fadeHandleAt (clip, p, fades)) return *handle;
    return zoneAt (clip, p, true);
}

ClipAction actionOnClip (Tool t, ClipZone z)
{
    // Rules that hold in every tool: edges trim, top corners and fade handles fade.
    switch (z)
    {
        case ClipZone::trimStart: return ClipAction::trimStart;
        case ClipZone::trimEnd:   return ClipAction::trimEnd;
        case ClipZone::fadeIn:    return ClipAction::fadeIn;
        case ClipZone::fadeOut:   return ClipAction::fadeOut;
        case ClipZone::upperHalf:
        case ClipZone::lowerHalf: break;
    }
    switch (t)
    {
        case Tool::draw:     return ClipAction::move;
        case Tool::paint:    return ClipAction::paint;
        case Tool::slice:    return ClipAction::slice;
        case Tool::slip:     return ClipAction::slip;
        case Tool::mute:     return ClipAction::toggleMute;
        case Tool::erase:    return ClipAction::erase;
        case Tool::select:   return ClipAction::boxSelect;
        case Tool::playback: return ClipAction::audition;
        case Tool::smart:    return z == ClipZone::upperHalf ? ClipAction::selectRange : ClipAction::move;
    }
    return ClipAction::none;
}

ClipAction actionOnEmpty (Tool t, bool shiftHeld)
{
    switch (t)
    {
        case Tool::draw:     return shiftHeld ? ClipAction::paint : ClipAction::move; // move = place here
        case Tool::paint:    return ClipAction::paint;
        case Tool::slice:    return ClipAction::slice;
        case Tool::mute:     return ClipAction::toggleMute;
        case Tool::erase:    return ClipAction::erase;
        case Tool::select:   return ClipAction::boxSelect;
        case Tool::playback: return ClipAction::audition;
        case Tool::smart:    return ClipAction::selectRange;
        case Tool::slip:     return ClipAction::none;
    }
    return ClipAction::none;
}
} // namespace campus
