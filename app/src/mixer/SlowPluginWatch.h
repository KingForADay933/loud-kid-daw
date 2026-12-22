// LKA Campus: the slow plug-in hint (Spec 11, "When a plug-in misbehaves"). Headless so the tests
// can check it. AGPLv3.
//
// Spec 11: when the audio block finishes late more than 10 times in 2 seconds while one plug-in is
// the slowest node, Campus names that plug-in in a hint. Nothing is done to the plug-in itself.
//
// The message thread feeds update() a few times a second with how many blocks finished late since
// the last call (the engine's lateCallbacks counter) and how long each VST3's slowest block took
// since the last call. Late blocks are blamed on the plug-in that was slowest in that time. A
// plug-in gets one hint, then stays quiet for 30 seconds so the help strip is not a wall of them.
#pragma once
#include <juce_core/juce_core.h>
#include <deque>
#include <map>
#include <optional>
#include <vector>

namespace campus::mixer
{
class SlowPluginWatch
{
public:
    struct Sample
    {
        juce::String name;      // the plug-in's name, as the hint shows it
        double peakMs = 0.0;    // its slowest block since the last update, in milliseconds
    };

    static constexpr double windowSeconds = 2.0;
    static constexpr int lateLimit = 10;            // more than this many in the window = a hint
    static constexpr double quietSeconds = 30.0;    // one hint per plug-in in this long

    /** `nowSeconds` only ever grows. Returns the hint to show, if one is due now. */
    std::optional<juce::String> update (double nowSeconds, uint64_t lateBlocks, const std::vector<Sample>& plugins);

    /** The hint text for a plug-in (the help strip shows it). */
    static juce::String hintFor (const juce::String& name, int lateCount);

    /** Forget everything (a new song, the device restarted). */
    void reset() { events.clear(); lastHint.clear(); }

private:
    struct Event { double at; juce::String name; int count; };
    std::deque<Event> events;
    std::map<juce::String, double> lastHint;
};
} // namespace campus::mixer
