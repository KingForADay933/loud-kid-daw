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

    juce::int64 end() const { return start + length; }
    bool operator== (const CompSegment& o) const { return start == o.start && length == o.length && take == o.take; }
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

    /** True if the list is ordered, gapless, non-overlapping, has no zero-length pieces
        and no silence at either end. */
    bool isValid (const std::vector<CompSegment>& segments);
}
} // namespace campus
