// LKA Campus session model: comp segment rules (Spec 1, "Takes and comps"). AGPLv3.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace campus
{
/** One piece of a comp: a time range (samples) and the take it plays. An empty take id is silence. */
struct CompSegment
{
    juce::int64 start = 0, length = 0;
    juce::String take;
    /** Length of the crossfade at this segment's start, in samples; -1 = the default (10 ms,
        Spec 8). Set by dragging the boundary's fade handle (behavior study X2, up to 1 s). */
    juce::int64 fade = -1;

    juce::int64 end() const { return start + length; }
    bool operator== (const CompSegment& o) const { return start == o.start && length == o.length && take == o.take && fade == o.fade; }
};

namespace Comp
{
    /** Puts `take` (or silence, if empty) over [start, start + length), cutting whatever was
        there. This is both a swipe and the "new pass wins its range" rule. */
    std::vector<CompSegment> assign (std::vector<CompSegment> segments, juce::int64 start, juce::int64 length,
                                     const juce::String& take);

    /** Turns every range that plays `take` into silence (deleting a take). */
    std::vector<CompSegment> silenceTake (std::vector<CompSegment> segments, const juce::String& take);

    /** Sorts, fills inner gaps with silence, joins touching segments that play the same take,
        and drops silence at either end. The result is ordered, gapless and non-overlapping. */
    std::vector<CompSegment> normalise (std::vector<CompSegment> segments);

    /** Moves the cut between segment `index - 1` and `index` to `position`, clamped so both keep
        at least `minLength` samples. Returns the list unchanged for a bad index. */
    std::vector<CompSegment> moveBoundary (std::vector<CompSegment> segments, size_t index, juce::int64 position,
                                           juce::int64 minLength = 1);

    /** Index of the segment playing at `position`, or -1. */
    int segmentAt (const std::vector<CompSegment>& segments, juce::int64 position);

    /** Insert time (the one ripple edit): everything at or after `at` moves `length` later; a
        segment across `at` is cut there, with silence in the gap. */
    std::vector<CompSegment> insertTime (const std::vector<CompSegment>&, juce::int64 at, juce::int64 length);

    /** Delete time: removes [start, end) and pulls everything after it earlier. */
    std::vector<CompSegment> deleteTime (const std::vector<CompSegment>&, juce::int64 start, juce::int64 end);

    /** The comp over [start, end), silence included, laid over the comp again at `to` (duplicating
        a range keeps the comp that played it). */
    std::vector<CompSegment> copyRange (const std::vector<CompSegment>&, juce::int64 start, juce::int64 end, juce::int64 to);

    /** True if the list is ordered, gapless, non-overlapping, has no zero-length pieces
        and no silence at either end. */
    bool isValid (const std::vector<CompSegment>& segments);
}
} // namespace campus
