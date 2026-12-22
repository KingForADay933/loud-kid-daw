// LKA Campus plug-in window rules (Spec 11 addendum, Dec 2026): click-away closing, the pin,
// and where keys go while a plug-in window has focus. Headless so the tests can check them. AGPLv3.
//
// Owner feedback (12 Dec 2026): plug-in windows should close when you click outside them, and a
// plug-in window should not swallow every key; there should be a toggle, as in FL Studio.
//
// - Click-away: a mouse press anywhere on the Campus main window closes every plug-in window that
//   is not pinned. Clicks on another plug-in window, a pop-up menu or another app do not.
//   Pressing the slot of a window that is open closes it (and does not open it again).
// - Pin: the pin button in a window's header keeps that window open through click-aways. It is
//   remembered per insert for this run of Campus, like the window position.
// - On load: choosing a plug-in for a slot opens its window as soon as it has loaded (owner,
//   22 Dec 2026). Opening a song, undo, copies and an automatic Duck open nothing.
// - Keys: "Campus" (default) gives Campus the keys it has a shortcut for (Space plays, Ctrl+S
//   saves, tool letters...) and the plug-in everything else. "Plug-in" gives the plug-in every key,
//   for typing preset names. One setting for all plug-in windows, kept in Campus.settings.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <set>

namespace campus::pluginwindow
{
enum class KeyTarget { campus, plugin };

juce::String toString (KeyTarget);
KeyTarget keyTargetFromString (const juce::String&);   // anything unknown = campus
/** Header button text: "Keys: Campus" / "Keys: Plug-in". */
juce::String keyButtonText (KeyTarget);
juce::String keyButtonTooltip (KeyTarget);
/** Campus gets a key only in Campus mode, and only if it has a use for it. */
inline bool campusTakesKey (KeyTarget t, bool campusHasShortcut) { return t == KeyTarget::campus && campusHasShortcut; }

/** A press on the main window closes a window unless it is pinned, or it was opened by this very
    press (an instrument slot opens on mouse-down, and the click-away check runs just after it). */
inline bool closesOnClickAway (bool pinned, bool openedByThisPress) { return ! pinned && ! openedByThisPress; }

/** What to do about the window of a plug-in that was just put in a slot. It loads when the engine
    takes the edit, so its window has to wait for that. */
enum class AfterLoad { open, wait, forget };
/** inSlot: it is still the plug-in in that slot (not undone, removed or replaced meanwhile);
    canLoad: it is built in, or installed on this PC. When it can't load or the tries run out the
    answer is open: opening is what tells the user why there is no window. */
inline AfterLoad afterLoad (bool inSlot, bool canLoad, bool loaded, int triesLeft)
{
    if (! inSlot) return AfterLoad::forget;
    return loaded || ! canLoad || triesLeft <= 0 ? AfterLoad::open : AfterLoad::wait;
}

/** Remembers the windows one press closed, so the slot's own click (on mouse-up) does not open
    the window it just closed: a click on the slot of an open window closes it. */
class ClickAway
{
public:
    void beginPress() { closed.clear(); }
    void closedByPress (const juce::String& id) { closed.insert (id); }
    /** True (once) if `id` was closed by the press that is still going on. */
    bool swallowReopen (const juce::String& id) { return closed.erase (id) > 0; }
    void endPress() { closed.clear(); }

private:
    std::set<juce::String> closed;
};

/** Windows virtual-key codes used by keyFromVirtualKey (numbers so the tests run anywhere). */
namespace vk
{
enum : int
{
    back = 0x08, tab = 0x09, returnKey = 0x0D, escape = 0x1B, space = 0x20, pageUp = 0x21, pageDown = 0x22,
    end = 0x23, home = 0x24, left = 0x25, up = 0x26, right = 0x27, down = 0x28, insert = 0x2D, del = 0x2E,
    key0 = 0x30, key9 = 0x39, keyA = 0x41, keyZ = 0x5A, numpad0 = 0x60, numpad9 = 0x69, multiply = 0x6A,
    add = 0x6B, separator = 0x6C, subtract = 0x6D, decimal = 0x6E, divide = 0x6F, f1 = 0x70, f24 = 0x87,
    shift = 0x10, control = 0x11, menu = 0x12, lshift = 0xA0, rmenu = 0xA5, lwin = 0x5B, rwin = 0x5C,
};
}

/** The JUCE key press a Windows WM_KEYDOWN would give the main window. `mappedChar` is
    MapVirtualKey (vk, MAPVK_VK_TO_CHAR) for punctuation keys (",", "."); `extended` is bit 24
    of lParam (Enter on the number pad). Modifier keys alone give nothing. */
std::optional<juce::KeyPress> keyFromVirtualKey (int virtualKey, juce::ModifierKeys mods, juce::juce_wchar mappedChar, bool extended);
} // namespace campus::pluginwindow
