// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Sources.h"
#include <cmath>

namespace campus
{
juce::Result ClipStream::open (juce::AudioFormatManager& formats, double deviceRate, double secondsAhead)
{
    reader.reset (formats.createReaderFor (file));
    if (reader == nullptr)
        return juce::Result::fail ("Cannot read " + file.getFullPathName());
    if (std::abs (reader->sampleRate - deviceRate) > 0.5)
        return juce::Result::fail (file.getFileName() + " is " + juce::String (reader->sampleRate) + " Hz but the device runs at "
                                   + juce::String (deviceRate) + " Hz. Prepare the test clips again at the device rate.");
    if (reader->lengthInSamples <= 0)
        return juce::Result::fail (file.getFileName() + " is empty");

    ring.allocate (2, (int) (deviceRate * secondsAhead));
    chunk.setSize (2, 8192);
    primeFrames = (int) (deviceRate * 0.5);
    readPos = 0;
    return juce::Result::ok();
}

void ClipStream::service() noexcept
{
    if (reader == nullptr) return;
    if (rewindRequested.load())
    {
        // Only legal while the transport is stopped, so the audio thread is not reading.
        ring.reset();
        readPos = 0;
        rewindRequested.store (false);
    }

    while (ring.freeSpace() >= chunk.getNumSamples())
    {
        const int n = (int) juce::jmin<int64_t> (chunk.getNumSamples(), reader->lengthInSamples - readPos);
        chunk.clear();
        reader->read (&chunk, 0, n, readPos, true, true);
        if (reader->numChannels == 1)
            chunk.copyFrom (1, 0, chunk, 0, 0, n);
        ring.write (chunk.getArrayOfReadPointers(), 2, n);
        readPos += n;
        if (readPos >= reader->lengthInSamples)
            readPos = 0; // loop
    }
}

int ClipStream::render (float* const* ch, int numChannels, int n, int64_t, bool playing) noexcept
{
    if (! playing)
    {
        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::clear (ch[c], n);
        return 0;
    }
    const int got = ring.read (ch, numChannels, n);
    if (got < n)
        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::clear (ch[c] + got, n - got);
    return n - got;
}

//==============================================================================
ClickSource::ClickSource (std::vector<float> b, int64_t firstAt, int64_t every, int count, int onlyChannel, float g)
    : shape (std::move (b)), first (firstAt), interval (every), clicks (count), channel (onlyChannel), gain (g) {}

std::vector<float> ClickSource::makeBurst (double sampleRate)
{
    const int len = 64;
    std::vector<float> b ((size_t) len);
    const double f0 = 1500.0, f1 = juce::jmin (12000.0, sampleRate * 0.3);
    for (int i = 0; i < len; ++i)
    {
        const double t = i / sampleRate;
        const double T = len / sampleRate;
        const double phase = juce::MathConstants<double>::twoPi * (f0 * t + (f1 - f0) * t * t / (2.0 * T));
        const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / (len - 1));
        b[(size_t) i] = (float) (w * std::sin (phase));
    }
    return b;
}

int ClickSource::render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept
{
    for (int c = 0; c < numChannels; ++c)
        juce::FloatVectorOperations::clear (ch[c], n);
    if (! playing) return 0;

    const int len = (int) shape.size();
    // Clicks that can overlap [pos, pos + n)
    const int64_t lo = juce::jmax<int64_t> (0, (pos - len - first) / interval);
    for (int64_t k = lo; k < clicks; ++k)
    {
        const int64_t start = first + k * interval;
        if (start >= pos + n) break;
        for (int i = 0; i < len; ++i)
        {
            const int64_t t = start + i - pos;
            if (t < 0 || t >= n) continue;
            for (int c = 0; c < numChannels; ++c)
                if (channel < 0 || channel == c)
                    ch[c][t] += gain * shape[(size_t) i];
        }
    }
    return 0;
}

//==============================================================================
int ToneSource::render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept
{
    // Phase from the position modulo the period keeps precision over hours of playback.
    const double period = rate / freq;
    for (int i = 0; i < n; ++i)
    {
        const double phase = std::fmod ((double) (pos + i), period) / period;
        const float v = playing ? gain * (float) std::sin (juce::MathConstants<double>::twoPi * phase) : 0.0f;
        for (int c = 0; c < numChannels; ++c)
            ch[c][i] = v;
    }
    return 0;
}

//==============================================================================
float NoiseSource::valueAt (int64_t index, int channel) noexcept
{
    auto x = (uint64_t) index * (uint64_t) 0x9E3779B97F4A7C15ull + (uint64_t) (channel + 1) * (uint64_t) 0xBF58476D1CE4E5B9ull;
    x ^= x >> 31; x *= 0x94D049BB133111EBull; x ^= x >> 29;
    return (float) ((double) (x >> 11) / 9007199254740992.0 * 2.0 - 1.0);
}

int NoiseSource::render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept
{
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < n; ++i)
            ch[c][i] = playing ? gain * valueAt (pos + i, c) : 0.0f;
    return 0;
}

//==============================================================================
void DiskStreamer::add (const std::shared_ptr<ClipStream>& s)
{
    {
        const juce::ScopedLock sl (lock);
        streams.push_back (s);
    }
    wake.signal();
}

void DiskStreamer::serviceAllNow()
{
    std::vector<std::shared_ptr<ClipStream>> current;
    {
        const juce::ScopedLock sl (lock);
        streams.erase (std::remove_if (streams.begin(), streams.end(), [] (auto& w) { return w.expired(); }), streams.end());
        for (auto& w : streams)
            if (auto s = w.lock())
                current.push_back (std::move (s));
    }
    for (auto& s : current)
        s->service();
}

void DiskStreamer::rewindAll()
{
    const juce::ScopedLock sl (lock);
    for (auto& w : streams)
        if (auto s = w.lock())
            s->requestRewind();
    wake.signal();
}

bool DiskStreamer::waitUntilPrimed (const std::vector<std::shared_ptr<ClipStream>>& list, int timeoutMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    for (;;)
    {
        bool all = true;
        for (auto& s : list)
            all = all && s->isPrimed();
        if (all) return true;
        if (juce::Time::getMillisecondCounter() > until) return false;
        if (! isThreadRunning()) serviceAllNow();
        wake.signal();
        juce::Thread::sleep (5);
    }
}

int DiskStreamer::numStreams()
{
    const juce::ScopedLock sl (lock);
    return (int) streams.size();
}

void DiskStreamer::run()
{
    while (! threadShouldExit())
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        serviceAllNow();
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        if (ms > longestPass.load()) longestPass.store (ms);
        wake.wait (5);
    }
}
}
