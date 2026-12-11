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
            peaks->fileSampleRate = reader->sampleRate;
            const auto total = reader->lengthInSamples;
            const int channels = (int) juce::jmin<unsigned int> (2, reader->numChannels);
            const int block = samplesPerBin * 64;
            juce::AudioBuffer<float> buf (juce::jmax (1, channels), block);
            for (juce::int64 pos = 0; pos < total; pos += block)
            {
                const int n = (int) juce::jmin<juce::int64> (block, total - pos);
                reader->read (&buf, 0, n, pos, true, channels > 1);
                for (int b = 0; b < n; b += samplesPerBin)
                {
                    float lo = 0, hi = 0;
                    const int m = juce::jmin (samplesPerBin, n - b);
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        auto range = juce::FloatVectorOperations::findMinAndMax (buf.getReadPointer (ch, b), m);
                        lo = juce::jmin (lo, range.getStart());
                        hi = juce::jmax (hi, range.getEnd());
                    }
                    peaks->mins.push_back (lo);
                    peaks->maxs.push_back (hi);
                }
            }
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
