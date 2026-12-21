// LKA Campus hover tooltips. AGPLv3.
//
// Every control that is only an icon, a letter or a word gets a short tip: what it is and the
// keys that do the same thing (read from the keymap, so they never drift). The help strip at the
// bottom of the window keeps the longer explanation; a tip is the one-line answer to "what's this?".
//
// JUCE widgets (ChipButton, TextButton, ComboBox, Slider, TextEditor) take a tip with setTooltip.
// Hand-drawn areas (track headers, mixer strips, the ruler) are TooltipClients whose getTooltip()
// looks at where the mouse is.
#pragma once
#include "Keymap.h"

namespace campus::tips
{
/** How long the mouse rests on a control before its tip appears, in ms (JUCE's default is 700). */
constexpr int delayMs = 700;

/** "Record (Ctrl+Space, F12, numpad 3)". No brackets when the command has no key. */
inline juce::String withKeys (const juce::String& label, const juce::String& keyText)
{
    return keyText.isEmpty() ? label : label + " (" + keyText + ")";
}
inline juce::String withKeys (const juce::String& label, Command c) { return withKeys (label, bindingFor (c).keyText); }

/** True if a TooltipWindow already serves this component's window (an LKA plug-in editor brings one). */
inline bool hasTipWindow (juce::Component& c)
{
    if (dynamic_cast<juce::TooltipWindow*> (&c) != nullptr) return true;
    for (auto* child : c.getChildren())
        if (hasTipWindow (*child)) return true;
    return false;
}

/** A tip window for one top-level window or call-out (its own peer). Hold it for as long as the
    component lives. Returns null when the component already has one, so tips never show twice. */
inline std::unique_ptr<juce::TooltipWindow> windowFor (juce::Component& c)
{
    if (hasTipWindow (c)) return {};
    return std::make_unique<juce::TooltipWindow> (&c, delayMs);
}
} // namespace campus::tips
