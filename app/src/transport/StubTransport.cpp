// LKA Campus: silent transport. AGPLv3.
#include "StubTransport.h"

namespace campus
{
double StubTransport::sampleRate() const
{
    return song != nullptr ? (double) song->getSong().getSampleRate() : 48000.0;
}

void StubTransport::play()
{
    if (playing) return;
    playing = true;
    startedAtMs = clock();
}

void StubTransport::stop()
{
    if (playing) position = getPositionSamples();
    playing = recording = false;
}

juce::int64 StubTransport::getPositionSamples() const
{
    if (! playing) return position;
    auto p = position + (juce::int64) ((clock() - startedAtMs) * 0.001 * sampleRate());
    if (song != nullptr)
    {
        // Wrap inside the song's loop range, as the engine will.
        auto loop = song->getTree().getChildWithName (NodeType::Loop);
        if (loop.isValid() && (bool) loop[P::enabled])
        {
            const auto map = song->getSong().getTempoMap();
            const auto s = map.ticksToSamples (loop[P::start]), e = map.ticksToSamples (loop[P::end]);
            if (e > s && position < e && p >= e)
                p = s + (p - e) % (e - s);
        }
    }
    return p;
}

void StubTransport::setPositionSamples (juce::int64 p)
{
    position = juce::jmax<juce::int64> (0, p);
    if (playing) startedAtMs = clock();
}
} // namespace campus
