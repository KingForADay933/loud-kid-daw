// LKA Campus timeline: what part of the song is on screen, and the snap grid (Spec 9). AGPLv3.
//
// Headless (no drawing), so zoom, scroll and snap can be tested without a window.
#pragma once
#include "Model.h"
#include <optional>

namespace campus
{
/** Where a clip sits on the timeline, in ticks, whatever its lock mode. */
struct ClipSpan
{
    juce::int64 start = 0, end = 0;
    juce::int64 length() const { return end - start; }
    bool contains (juce::int64 t) const { return t > start && t < end; }
    bool overlaps (juce::int64 s, juce::int64 e) const { return start < e && end > s; }
};

ClipSpan spanOf (const Clip&, const TempoMap&);

/** The visible window onto the song. x = 0 is the left edge of the lanes. */
class TimelineView
{
public:
    static constexpr double minPixelsPerTick = 0.0004; // about 1,000 bars across 1,500 px
    static constexpr double maxPixelsPerTick = 0.6;    // a 1/64 note is ~36 px

    double getPixelsPerTick() const { return ppt; }
    double getScrollTick() const { return scroll; }
    int getWidth() const { return width; }
    void setWidth (int w) { width = juce::jmax (1, w); }

    double tickToX (double tick) const { return (tick - scroll) * ppt; }
    double xToTick (double x) const { return scroll + x / ppt; }
    juce::int64 visibleStart() const { return (juce::int64) scroll; }
    juce::int64 visibleEnd() const { return (juce::int64) xToTick (width); }

    void setScrollTick (double t) { scroll = juce::jmax (0.0, t); }
    void scrollByPixels (double dx) { setScrollTick (scroll + dx / ppt); }
    void setPixelsPerTick (double p) { ppt = juce::jlimit (minPixelsPerTick, maxPixelsPerTick, p); }

    /** Zooms by a factor (>1 = in), keeping the tick under anchorX where it is. */
    void zoomAround (double factor, double anchorX);
    /** Shows [start, end) across the width, with a small margin. */
    void showRange (juce::int64 start, juce::int64 end);
    /** Shift+1..3: about `bars` bars across the window, keeping `anchorTick` on screen. */
    void showBars (int bars, juce::int64 ticksPerBar, juce::int64 anchorTick);

    /** Saved zoom for Ctrl+right-click "back". */
    struct State { double ppt, scroll; };
    State getState() const { return { ppt, scroll }; }
    void setState (State s) { setPixelsPerTick (s.ppt); setScrollTick (s.scroll); }

private:
    double ppt = 0.06, scroll = 0.0;
    int width = 1000;
};

/** Spec 9 quick zoom levels: Shift+1, Shift+2, Shift+3 show about 1, 4 and 16 bars. */
inline constexpr int quickZoomBars[] { 1, 4, 16 };

/** The snap grid follows zoom (Spec 9): bars when zoomed out, down to 1/16 notes when zoomed in.
    Returns the finest grid whose cells are at least minCellPx wide. */
juce::int64 autoGridTicks (double pixelsPerTick, juce::int64 ticksPerBar, double minCellPx = 14.0);

/** The snap setting in the toolbar: follow zoom, or one fixed size. */
struct SnapSetting
{
    bool enabled = true;          // Spec 9 default: on
    juce::int64 fixedTicks = 0;   // 0 = follow zoom

    juce::int64 gridTicks (double pixelsPerTick, juce::int64 ticksPerBar) const
    {
        return fixedTicks > 0 ? fixedTicks : autoGridTicks (pixelsPerTick, ticksPerBar);
    }
    /** Nearest grid line, unless snap is off or Alt is held. */
    juce::int64 snap (juce::int64 tick, juce::int64 grid, bool altHeld) const;
    /** Grid line at or before the tick. */
    static juce::int64 floorTo (juce::int64 tick, juce::int64 grid);
};

/** Names for the snap sizes in the toolbar ("1/16", "Bar"). */
juce::String gridName (juce::int64 ticks, juce::int64 ticksPerBar);

/** "3.2.1" (bar.beat.sixteenth, all from 1). */
juce::String formatBarsBeats (juce::int64 tick, const TempoMap&);
/** "0:07.5" (minutes:seconds.tenths). */
juce::String formatTime (juce::int64 samples, double sampleRate);
} // namespace campus
