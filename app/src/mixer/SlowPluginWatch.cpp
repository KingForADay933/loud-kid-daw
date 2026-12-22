// LKA Campus: the slow plug-in hint (Spec 11). AGPLv3.
#include "SlowPluginWatch.h"

namespace campus::mixer
{
juce::String SlowPluginWatch::hintFor (const juce::String& name, int lateCount)
{
    return name + " is slowing Campus down: the audio fell behind " + juce::String (lateCount)
         + " times in 2 seconds while it was the slowest plug-in. Try a bigger buffer, or Render in place (Ctrl+Alt+B) on its track.";
}

std::optional<juce::String> SlowPluginWatch::update (double now, uint64_t lateBlocks, const std::vector<Sample>& plugins)
{
    while (! events.empty() && events.front().at <= now - windowSeconds)
        events.pop_front();

    if (lateBlocks == 0 || plugins.empty()) return std::nullopt;

    const Sample* slowest = nullptr;
    for (auto& p : plugins)
        if (p.peakMs > 0.0 && (slowest == nullptr || p.peakMs > slowest->peakMs))
            slowest = &p;
    if (slowest == nullptr) return std::nullopt;

    events.push_back ({ now, slowest->name, (int) juce::jmin<uint64_t> (lateBlocks, 1000) });

    int total = 0;
    for (auto& e : events)
        if (e.name == slowest->name) total += e.count;
    if (total <= lateLimit) return std::nullopt;

    if (auto it = lastHint.find (slowest->name); it != lastHint.end() && now - it->second < quietSeconds)
        return std::nullopt;
    lastHint[slowest->name] = now;
    return hintFor (slowest->name, total);
}
} // namespace campus::mixer
