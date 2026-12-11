// LKA Campus timeline view and snap grid. AGPLv3.
#include "TimelineView.h"
#include <cmath>

namespace campus
{
ClipSpan spanOf (const Clip& c, const TempoMap& map)
{
    ClipSpan s;
    if (c.getKind() == ClipKind::pattern)
    {
        s.start = c.getStart();
        s.end = s.start + c.getLength();
        return s;
    }
    const auto startSamples = c.getStartSamples (map);
    s.start = c.getLock() == LockMode::beat ? c.getStart() : map.samplesToTicks (startSamples);
    s.end = map.samplesToTicks (startSamples + c.getLength());
    return s;
}

void TimelineView::zoomAround (double factor, double anchorX)
{
    const auto anchorTick = xToTick (anchorX);
    setPixelsPerTick (ppt * factor);
    setScrollTick (anchorTick - anchorX / ppt);
}

void TimelineView::showRange (juce::int64 start, juce::int64 end)
{
    if (end <= start) return;
    const double span = (double) (end - start);
    setPixelsPerTick ((double) width / (span * 1.04));
    setScrollTick ((double) start - span * 0.02);
}

void TimelineView::showBars (int bars, juce::int64 ticksPerBar, juce::int64 anchorTick)
{
    const double span = (double) bars * (double) ticksPerBar;
    setPixelsPerTick ((double) width / span);
    // Keep the anchor where it is if it is on screen; otherwise put it a quarter in.
    const double x = tickToX ((double) anchorTick);
    if (x < 0 || x > width)
        setScrollTick ((double) anchorTick - span * 0.25);
    else
        setScrollTick ((double) anchorTick - x / ppt);
    // Start on a bar line so the ruler reads cleanly.
    setScrollTick (std::floor (scroll / (double) ticksPerBar) * (double) ticksPerBar);
}

juce::int64 autoGridTicks (double ppt, juce::int64 ticksPerBar, double minCellPx)
{
    const juce::int64 q = ticksPerQuarter;
    const juce::int64 candidates[] { q / 4, q / 2, q, ticksPerBar, ticksPerBar * 2, ticksPerBar * 4,
                                     ticksPerBar * 8, ticksPerBar * 16, ticksPerBar * 64 };
    for (auto c : candidates)
        if ((double) c * ppt >= minCellPx)
            return c;
    return candidates[std::size (candidates) - 1];
}

juce::int64 SnapSetting::snap (juce::int64 tick, juce::int64 grid, bool altHeld) const
{
    if (! enabled || altHeld || grid <= 1) return juce::jmax<juce::int64> (0, tick);
    const auto down = floorTo (tick, grid);
    const auto snapped = tick - down >= grid / 2 ? down + grid : down;
    return juce::jmax<juce::int64> (0, snapped);
}

juce::int64 SnapSetting::floorTo (juce::int64 tick, juce::int64 grid)
{
    if (grid <= 1) return tick;
    auto r = tick % grid;
    if (r < 0) r += grid;
    return tick - r;
}

juce::String gridName (juce::int64 ticks, juce::int64 ticksPerBar)
{
    if (ticks >= ticksPerBar && ticks % ticksPerBar == 0)
    {
        const auto bars = ticks / ticksPerBar;
        return bars == 1 ? juce::String ("Bar") : juce::String (bars) + " bars";
    }
    const auto denom = (ticksPerQuarter * 4) / juce::jmax<juce::int64> (1, ticks);
    return "1/" + juce::String (denom);
}

juce::String formatBarsBeats (juce::int64 tick, const TempoMap& map)
{
    tick = juce::jmax<juce::int64> (0, tick);
    const auto bar = map.ticksPerBar();
    const auto sixteenth = ticksPerQuarter / 4;
    const auto b = tick / bar;
    const auto inBar = tick % bar;
    return juce::String (b + 1) + "." + juce::String (inBar / ticksPerQuarter + 1) + "."
         + juce::String ((inBar % ticksPerQuarter) / sixteenth + 1);
}

juce::String formatTime (juce::int64 samples, double sampleRate)
{
    const double secs = juce::jmax (0.0, (double) samples / juce::jmax (1.0, sampleRate));
    const int mins = (int) (secs / 60.0);
    const double rest = secs - mins * 60.0;
    return juce::String (mins) + ":" + juce::String (rest, 1).paddedLeft ('0', 4);
}
} // namespace campus
