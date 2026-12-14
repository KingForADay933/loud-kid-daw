// LKA Campus engine: disk streaming. AGPLv3.
#include "Streaming.h"
#include <cmath>

namespace campus::engine
{
namespace
{
    constexpr int chunkFrames = 4096;
}

//==============================================================================
AudioFileCache::AudioFileCache()
{
    formats.registerBasicFormats();
    scratch.setSize (2, chunkFrames);
}

void AudioFileCache::clear()
{
    entries.clear();
}

AudioFileCache::Entry* AudioFileCache::open (const FileRef& ref)
{
    const auto key = ref.file.getFullPathName();
    auto& e = entries[key];
    if (e.reader != nullptr || e.inMemory)
        return &e;
    if (e.failed && juce::Time::getMillisecondCounter() - e.failedAt < 2000)
        return nullptr; // try a missing file again every 2 s, not on every pass

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (ref.file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        e.failed = true;
        e.failedAt = juce::Time::getMillisecondCounter();
        return nullptr;
    }
    e.failed = false;
    e.length = reader->lengthInSamples;
    e.channels = (int) reader->numChannels;
    if ((double) e.length < memoryLimitSeconds * reader->sampleRate)
    {
        e.memory.setSize (juce::jmax (1, e.channels), (int) e.length);
        reader->read (&e.memory, 0, (int) e.length, 0, true, e.channels > 1);
        e.inMemory = true;
    }
    else
    {
        e.reader = std::move (reader);
    }
    return &e;
}

bool AudioFileCache::addFrom (const FileRef& ref, juce::int64 start, int n, juce::AudioBuffer<float>& dst,
                              int dstOffset, const float* gains)
{
    auto* e = open (ref);
    if (e == nullptr) return false;

    // Clip the request to the file.
    juce::int64 from = start;
    int skip = 0;
    if (from < 0) { skip = (int) juce::jmin<juce::int64> (n, -from); from = 0; }
    const int count = (int) juce::jlimit<juce::int64> (0, n - skip, e->length - from);
    if (count <= 0) return true;

    const float* src[2] {};
    if (e->inMemory)
    {
        src[0] = e->memory.getReadPointer (0, (int) from);
        src[1] = e->memory.getReadPointer (e->channels > 1 ? 1 : 0, (int) from);
    }
    else
    {
        if (scratch.getNumSamples() < count) scratch.setSize (2, count, false, false, true);
        scratch.clear (0, count);
        e->reader->read (&scratch, 0, count, from, true, e->channels > 1);
        if (e->channels == 1)
            scratch.copyFrom (1, 0, scratch, 0, 0, count);
        src[0] = scratch.getReadPointer (0);
        src[1] = scratch.getReadPointer (1);
    }

    for (int c = 0; c < 2; ++c)
    {
        float* d = dst.getWritePointer (c, dstOffset + skip);
        if (gains != nullptr)
            for (int i = 0; i < count; ++i)
                d[i] += src[c][i] * gains[skip + i];
        else
            juce::FloatVectorOperations::add (d, src[c], count);
    }
    return true;
}

//==============================================================================
TrackStream::TrackStream (std::vector<Region> r, std::shared_ptr<const std::vector<FileRef>> f, double sampleRate, double secondsAhead)
    : regions (std::move (r)), files (std::move (f))
{
    ++live;
    ring.allocate (2, juce::jmax (chunkFrames * 2, (int) (sampleRate * secondsAhead)));
    primeFrames = juce::jmin (ring.capacityFrames() / 2, (int) (sampleRate * 0.25));
    chunkBuffer.setSize (2, chunkFrames);
    voiceBuffer.setSize (2, chunkFrames);
    gainCurve.resize ((size_t) chunkFrames);
}

bool TrackStream::sameContent (const std::vector<Region>& r, const std::vector<FileRef>& f) const
{
    if (r != regions) return false;
    // The same region list must also point at the same files.
    for (auto& reg : regions)
    {
        const auto& a = (*files)[(size_t) reg.file];
        const auto& b = f[(size_t) reg.file];
        if (a.file != b.file || a.missing != b.missing) return false;
    }
    return true;
}

void TrackStream::setInitialPosition (juce::int64 pos) noexcept
{
    gen = seekGen.load() + 1;
    seekPos.store (pos, std::memory_order_relaxed);
    seekGen.store (gen, std::memory_order_release);
    expected = pos;
    ready.store (0);
}

void TrackStream::seek (juce::int64 pos) noexcept
{
    gen = gen + 1;
    seekPos.store (pos, std::memory_order_relaxed);
    seekGen.store (gen, std::memory_order_release);
    expected = pos;
    ready.store (0);
}

void TrackStream::renderRange (AudioFileCache& cache, juce::int64 start, int n) noexcept
{
    chunkBuffer.clear (0, n);
    const auto end = start + n;
    for (size_t ri = 0; ri < regions.size(); ++ri)
    {
        const auto& r = regions[ri];
        if (r.start >= end) break; // sorted by start
        if (r.soundEnd() <= start || r.soundStart() >= end || r.file < 0) continue;
        const auto& ref = (*files)[(size_t) r.file];
        if (ref.missing) continue;

        const auto from = juce::jmax (start, r.soundStart());
        const auto to = juce::jmin (end, r.soundEnd());
        const int count = (int) (to - from);
        if (count <= 0) continue;
        const int dstOffset = (int) (from - start);

        bool flat = true;
        for (int i = 0; i < count; ++i)
        {
            const auto t = from + i - r.start; // position inside the region
            float g = r.gain;
            if (r.fadeIn.length > 0 && t < r.fadeIn.length)
            {
                g *= fadeGain ((float) t / (float) r.fadeIn.length, r.fadeIn.curve);
                flat = false;
            }
            const auto fromEnd = r.length - t; // 1 at the last sample
            if (r.fadeOut.length > 0 && fromEnd <= r.fadeOut.length)
            {
                g *= fadeGain ((float) (fromEnd - 1) / (float) r.fadeOut.length, r.fadeOut.curve);
                flat = false;
            }
            if (r.gainLine != nullptr)
            {
                // Clip gain line (Spec 17): by file sample, after pitch, before clip FX.
                const double db = gain::valueAt (*r.gainLine, (double) (r.fileOffset + t));
                g *= db <= gain::minDb ? 0.0f : (float) std::pow (10.0, db / 20.0);
                flat = false;
            }
            gainCurve[(size_t) i] = g;
        }
        const bool unity = flat && juce::exactlyEqual (r.gain, 1.0f);
        if (r.processor != nullptr)
        {
            // Inline tuning (Spec 14): the voice reads the file as far ahead as it needs.
            auto& voice = voices[ri];
            if (voice == nullptr) voice = r.processor->createVoice();
            const ClipVoice::Reader read = [&cache, &ref] (juce::int64 s, int len, juce::AudioBuffer<float>& dst)
            {
                dst.clear (0, len);
                cache.addFrom (ref, s, len, dst, 0, nullptr);
            };
            voice->render (r.fileOffset + (from - r.start), count, voiceBuffer, 0, read);
            for (int c = 0; c < 2; ++c)
            {
                float* d = chunkBuffer.getWritePointer (c, dstOffset);
                const float* v = voiceBuffer.getReadPointer (c);
                if (unity) juce::FloatVectorOperations::add (d, v, count);
                else for (int i = 0; i < count; ++i) d[i] += v[i] * gainCurve[(size_t) i];
            }
            continue;
        }
        cache.addFrom (ref, r.fileOffset + (from - r.start), count, chunkBuffer, dstOffset, unity ? nullptr : gainCurve.data());
    }
}

void TrackStream::service (AudioFileCache& cache, const LoopState& loop) noexcept
{
    for (;;)
    {
        const auto g = seekGen.load (std::memory_order_acquire);
        if (g != fillGen)
        {
            fillGen = g;
            fillPos = seekPos.load (std::memory_order_relaxed);
        }
        if (ring.freeSpace() < chunkFrames)
            return;

        int len = chunkFrames;
        const bool looping = loop.enabled.load();
        const auto ls = loop.start.load(), le = loop.end.load();
        if (looping && le > ls && fillPos < le && fillPos + len > le)
            len = (int) (le - fillPos);

        renderRange (cache, fillPos, len);
        const float* src[2] { chunkBuffer.getReadPointer (0), chunkBuffer.getReadPointer (1) };
        if (seekGen.load (std::memory_order_acquire) != fillGen)
            continue; // a seek arrived while rendering: start over at the new place
        const int written = ring.write (src, 2, len);
        if (! chunks.push ({ fillGen, fillPos, written }))
            return; // cannot happen with 4096 slots and a 2 s ring of chunks of at least one sample... but be safe
        ready.fetch_add (written);
        fillPos += written;
        if (looping && le > ls && fillPos == le)
            fillPos = ls;
    }
}

bool TrackStream::popCurrent() noexcept
{
    if (haveCurrent) return true;
    haveCurrent = chunks.pop (current);
    return haveCurrent;
}

void TrackStream::drainStale() noexcept
{
    while (popCurrent() && current.gen != gen)
    {
        ring.skip (current.count);
        haveCurrent = false;
    }
}

bool TrackStream::isPrimedAt (juce::int64 pos) noexcept
{
    if (pos != expected)
        seek (pos);
    drainStale();
    if (! haveCurrent) return false;
    if (current.start > pos) return false;
    return ring.available() - (int) (pos - current.start) >= primeFrames;
}

int TrackStream::render (float* const* out, int n, juce::int64 pos, bool loopOn, juce::int64 loopStart, juce::int64 loopEnd) noexcept
{
    if (pos != expected)
        seek (pos);

    drainStale();
    int done = 0;
    while (done < n)
    {
        if (! popCurrent()) break;
        if (current.gen != gen) { ring.skip (current.count); haveCurrent = false; continue; }

        const auto p = pos + done;
        if (current.start + current.count <= p)
        {
            ring.skip (current.count);
            haveCurrent = false;
            continue;
        }
        if (current.start < p)
        {
            const int k = (int) (p - current.start);
            ring.skip (k);
            current.start += k;
            current.count -= k;
        }
        if (current.start > p)
            break; // the ring has a hole here: treat as missing

        const int take = juce::jmin (current.count, n - done);
        float* dst[2] { out[0] + done, out[1] + done };
        const int got = ring.read (dst, 2, take);
        current.start += got;
        current.count -= got;
        done += got;
        if (current.count <= 0) haveCurrent = false;
        if (got < take) break;
    }

    if (done < n)
    {
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::clear (out[c] + done, n - done);
    }

    // Where the next block should start, following the loop the way the disk reader does.
    auto next = pos + n;
    if (loopOn && loopEnd > loopStart && next == loopEnd)
        next = loopStart;
    if (done < n)
        seek (next); // an under-run: refill from where playback will be, rather than fall behind
    else
        expected = next;
    return n - done;
}

//==============================================================================
void DiskReader::add (const std::shared_ptr<TrackStream>& s)
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& w : streams)
            if (w.lock() == s)
                return;
        streams.push_back (s);
    }
    wakeEvent.signal();
}

void DiskReader::serviceAllNow()
{
    std::vector<std::shared_ptr<TrackStream>> current;
    {
        const juce::ScopedLock sl (lock);
        streams.erase (std::remove_if (streams.begin(), streams.end(), [] (auto& w) { return w.expired(); }), streams.end());
        for (auto& w : streams)
            if (auto s = w.lock())
                current.push_back (std::move (s));
    }
    const juce::ScopedLock sl (serviceLock);
    for (auto& s : current)
        s->service (cache, loop);
}

bool DiskReader::waitUntilPrimed (const std::vector<std::shared_ptr<TrackStream>>& list, int timeoutMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    for (;;)
    {
        bool all = true;
        for (auto& s : list)
            all = all && s->framesReady() >= s->primeTarget();
        if (all) return true;
        if (juce::Time::getMillisecondCounter() > until) return false;
        if (! isThreadRunning()) serviceAllNow();
        wakeEvent.signal();
        juce::Thread::sleep (2);
    }
}

int DiskReader::numStreams()
{
    const juce::ScopedLock sl (lock);
    int n = 0;
    for (auto& w : streams)
        n += w.expired() ? 0 : 1;
    return n;
}

void DiskReader::run()
{
    while (! threadShouldExit())
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        serviceAllNow();
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        if (ms > longestPass.load()) longestPass.store (ms);
        wakeEvent.wait (5);
    }
}
} // namespace campus::engine
