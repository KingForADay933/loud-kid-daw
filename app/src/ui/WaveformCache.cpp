// LKA Campus waveform cache. AGPLv3.
#include "WaveformCache.h"

namespace campus
{
WaveformCache::WaveformCache() { formats.registerBasicFormats(); }

WaveformCache::~WaveformCache()
{
    pool.removeAllJobs (true, 5000);
    cancelPendingUpdate();
}

void WaveformCache::clear()
{
    const juce::ScopedLock sl (lock);
    ready.clear();
}

std::shared_ptr<const WaveformCache::Peaks> WaveformCache::getPeaks (const juce::File& file)
{
    const auto key = file.getFullPathName();
    {
        const juce::ScopedLock sl (lock);
        if (auto it = ready.find (key); it != ready.end()) return it->second;
        if (pending.count (key) > 0) return nullptr;
        pending.insert (key);
    }
    pool.addJob ([this, file, key]
    {
        auto peaks = std::make_shared<Peaks>();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader != nullptr)
        {
            const auto total = reader->lengthInSamples;
            const int channels = (int) juce::jlimit<unsigned int> (1, 2, reader->numChannels);
            const int block = 1 << 16;
            juce::AudioBuffer<float> buf (channels, block);
            Peaks::Builder builder (channels);
            for (juce::int64 pos = 0; pos < total; pos += block)
            {
                const int n = (int) juce::jmin<juce::int64> (block, total - pos);
                reader->read (&buf, 0, n, pos, true, channels > 1);
                builder.add (buf.getArrayOfReadPointers(), n);
            }
            *peaks = builder.finish (reader->sampleRate);
        }
        {
            const juce::ScopedLock sl (lock);
            ready[key] = std::move (peaks);
            pending.erase (key);
        }
        triggerAsyncUpdate();
    });
    return nullptr;
}

void WaveformCache::handleAsyncUpdate()
{
    if (onReady) onReady();
}
} // namespace campus
