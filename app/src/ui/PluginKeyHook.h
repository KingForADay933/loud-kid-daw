// LKA Campus: Campus shortcuts while a plug-in window has focus ("Keys: Campus"). AGPLv3.
//
// A VST3's editor is a native child window, so its keys never pass through JUCE. On Windows a
// message hook on the UI thread sees each key before the plug-in does: if the key was pressed in
// a plug-in window and Campus has a shortcut for it, Campus runs it and the plug-in never sees it.
// Elsewhere (Linux development builds) the plug-in window's own keyPressed does the same for keys
// the editor leaves unused; the hook is a no-op there.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace campus
{
class PluginKeyHook
{
public:
    struct Callbacks
    {
        /** True if this native top-level window is a plug-in window. */
        std::function<bool (void* nativeHandle)> isPluginWindow;
        /** A key pressed in a plug-in window; true = Campus used it (the plug-in does not get it). */
        std::function<bool (const juce::KeyPress&)> onKey;
        /** A key Campus used was released. */
        std::function<void()> onKeyUp;
    };
    explicit PluginKeyHook (Callbacks);
    ~PluginKeyHook();
    /** True where the hook does anything (Windows). */
    static bool isSupported();

    struct Impl;
private:
    std::unique_ptr<Impl> impl;
};
} // namespace campus
