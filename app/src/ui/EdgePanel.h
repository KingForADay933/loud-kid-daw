// LKA Campus auto-hiding side panel: when it opens and when it goes away. AGPLv3.
//
// The sound browser can hide at the left edge of the window (View > Auto-hide sound browser).
// Resting the mouse on the edge opens it over the timeline; moving away closes it. This is only
// the decision, with no components in it, so it is tested headless; MainComponent feeds it the
// mouse 60 times a second and moves the panel.
#pragma once
#include <cstdint>

namespace campus
{
class EdgePanel
{
public:
    /** How long the mouse rests on the edge before the panel opens, so passing over it doesn't. */
    static constexpr std::uint32_t openDelayMs = 150;
    /** How long the mouse may be off the panel before it closes, so a slip past the side doesn't. */
    static constexpr std::uint32_t closeDelayMs = 350;

    struct Input
    {
        bool overEdge = false;    // on the strip at the window's edge
        bool overPanel = false;   // on the open panel
        bool mouseDown = false;   // any button
        int clicks = 0;           // presses so far: a quick click can fall between two calls
        bool dragging = false;    // something is being dragged and dropped (a sound, a clip)
        bool menuOpen = false;    // a menu or dialog is up
        bool typing = false;      // the panel's text box has the keyboard
        std::uint32_t nowMs = 0;
    };

    bool isOpen() const { return open; }

    /** Opens it now. stay = until a click elsewhere or hide(), wherever the mouse is (F8, Ctrl+F). */
    void show (bool stay)
    {
        open = true;
        staying = staying || stay;
        timing = false;
    }

    /** Closes it now; the edge opens it again only after the mouse has left the edge. */
    void hide()
    {
        open = staying = timing = false;
        edgeReady = false;
    }

    /** Call regularly. Returns true if the panel opened or closed. */
    bool update (const Input& in)
    {
        const bool pressed = in.clicks != lastClicks;
        const bool menuWasOpen = lastMenuOpen;
        lastClicks = in.clicks;
        lastMenuOpen = in.menuOpen;
        if (pressed) pressedInside = in.overPanel || in.overEdge;

        if (! open)
        {
            if (! in.overEdge) edgeReady = true;
            // A button held down is a clip being trimmed or a selection dragged to the edge.
            if (! in.overEdge || ! edgeReady || in.mouseDown || in.dragging || in.menuOpen) { timing = false; return false; }
            if (! elapsed (in.nowMs, openDelayMs)) return false;
            show (false);
            return true;
        }

        // A sound dragged off the panel needs the timeline underneath it.
        if (in.dragging && ! in.overPanel) { hide(); return true; }
        if (in.menuOpen) { timing = false; return false; }
        // The click that picks from one of its menus, or dismisses it, isn't a click elsewhere.
        if (pressed && ! pressedInside && ! menuWasOpen) { hide(); return true; }
        if (in.typing) staying = true;
        const bool pressHeld = in.mouseDown && pressedInside;
        if (staying || pressHeld || in.overPanel || in.overEdge) { timing = false; return false; }
        if (! elapsed (in.nowMs, closeDelayMs)) return false;
        hide();
        return true;
    }

private:
    /** Starts the clock on the first call; true once `ms` have passed. */
    bool elapsed (std::uint32_t now, std::uint32_t ms)
    {
        if (! timing) { timing = true; since = now; }
        return now - since >= ms;
    }

    bool open = false, staying = false, timing = false, edgeReady = true;
    bool lastMenuOpen = false, pressedInside = false;
    int lastClicks = 0;
    std::uint32_t since = 0;
};
} // namespace campus
