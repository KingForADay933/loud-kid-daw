// LKA Campus: pre-roll and post-roll around a recording (Spec 4). AGPLv3.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace campus
{
/** Where a recording pass starts playing, punches in and out, and stops. The engine asks in
    samples, the window (ruler, messages, MIDI passes) in ticks. */
struct RollPlan
{
    std::int64_t start = 0;      // playback starts here
    std::int64_t in = 0;         // the take starts here
    std::int64_t out = -1;       // the take ends here (-1: recorded until stop)
    std::int64_t stop = -1;      // playback stops here (-1: until stop)
    std::int64_t countIn = 0;    // clicks before playback starts, for pre-roll that would lie before bar 1

    bool hasPreroll() const  { return start < in || countIn > 0; }
    bool hasPostroll() const { return stop > out; }
    /** A loop ending here would jump back before the pass got to its punch-in, or to its end. */
    bool loopWouldCut (std::int64_t loopEnd) const { return start < loopEnd && loopEnd <= (stop >= 0 ? stop : in); }
};

/** `in` is the range's start or the playhead; `out` the range's end, or -1 for none (post-roll
    needs an end to follow). What does not fit before bar 1 becomes a count-in of whole beats. */
inline RollPlan planRoll (std::int64_t in, std::int64_t out, double preBars, double postBars, std::int64_t bar, std::int64_t beat)
{
    RollPlan p;
    p.in = std::max<std::int64_t> (0, in);
    const auto wanted = p.in - (std::int64_t) std::llround (std::max (0.0, preBars) * (double) bar);
    p.start = std::max<std::int64_t> (0, wanted);
    if (wanted < 0 && beat > 0)
        p.countIn = (std::int64_t) std::ceil ((double) -wanted / (double) beat - 0.001) * beat;
    if (out > p.in)
    {
        p.out = out;
        p.stop = out + (std::int64_t) std::llround (std::max (0.0, postBars) * (double) bar);
    }
    return p;
}
} // namespace campus
