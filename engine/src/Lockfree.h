// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace campus::engine
{
/** Single-producer, single-consumer queue of small copyable values (pointers, PODs).
    Storage is fixed at construction, so push and pop never allocate. */
template <typename T>
class SpscQueue
{
public:
    explicit SpscQueue (int capacity) : fifo (capacity), items ((size_t) capacity) {}

    bool push (const T& value) noexcept
    {
        auto scope = fifo.write (1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
            return false;
        items[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)] = value;
        return true;
    }

    bool pop (T& out) noexcept
    {
        auto scope = fifo.read (1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
            return false;
        out = items[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
        return true;
    }

    int size() const noexcept { return fifo.getNumReady(); }

private:
    juce::AbstractFifo fifo;
    std::vector<T> items;
};

/** Multi-channel single-producer, single-consumer ring of float samples.
    allocate() and reset() are not real-time safe and need both sides idle. */
class AudioRing
{
public:
    void allocate (int numChannels, int capacityFrames)
    {
        channels = numChannels;
        capacity = capacityFrames;
        data.assign ((size_t) (numChannels * capacityFrames), 0.0f);
        fifo = std::make_unique<juce::AbstractFifo> (capacityFrames);
    }

    void reset() noexcept { if (fifo != nullptr) fifo->reset(); }

    int numChannels() const noexcept    { return channels; }
    int capacityFrames() const noexcept { return capacity; }
    int available() const noexcept      { return fifo != nullptr ? fifo->getNumReady() : 0; }
    int freeSpace() const noexcept      { return fifo != nullptr ? fifo->getFreeSpace() : 0; }

    /** Writes up to n frames. src channels beyond numChannels() are ignored;
        missing ones are written as silence. Returns frames written. */
    int write (const float* const* src, int numSrcChannels, int n, int srcOffset = 0) noexcept
    {
        if (fifo == nullptr) return 0;
        int s1, n1, s2, n2;
        fifo->prepareToWrite (n, s1, n1, s2, n2);
        copyIn (src, numSrcChannels, srcOffset, s1, n1);
        copyIn (src, numSrcChannels, srcOffset + n1, s2, n2);
        fifo->finishedWrite (n1 + n2);
        return n1 + n2;
    }

    /** Drops up to n frames without copying them. Returns frames dropped. */
    int skip (int n) noexcept
    {
        if (fifo == nullptr) return 0;
        int s1, n1, s2, n2;
        fifo->prepareToRead (n, s1, n1, s2, n2);
        fifo->finishedRead (n1 + n2);
        return n1 + n2;
    }

    /** Reads up to n frames into dst (overwrites). Returns frames read. */
    int read (float* const* dst, int numDstChannels, int n, int dstOffset = 0) noexcept
    {
        if (fifo == nullptr) return 0;
        int s1, n1, s2, n2;
        fifo->prepareToRead (n, s1, n1, s2, n2);
        copyOut (dst, numDstChannels, dstOffset, s1, n1);
        copyOut (dst, numDstChannels, dstOffset + n1, s2, n2);
        fifo->finishedRead (n1 + n2);
        return n1 + n2;
    }

private:
    float* chan (int c) noexcept { return data.data() + (size_t) c * (size_t) capacity; }

    void copyIn (const float* const* src, int numSrc, int srcOffset, int start, int n) noexcept
    {
        if (n <= 0) return;
        for (int c = 0; c < channels; ++c)
        {
            if (c < numSrc && src[c] != nullptr)
                std::memcpy (chan (c) + start, src[c] + srcOffset, sizeof (float) * (size_t) n);
            else
                std::memset (chan (c) + start, 0, sizeof (float) * (size_t) n);
        }
    }

    void copyOut (float* const* dst, int numDst, int dstOffset, int start, int n) noexcept
    {
        if (n <= 0) return;
        for (int c = 0; c < numDst; ++c)
        {
            if (c < channels)
                std::memcpy (dst[c] + dstOffset, chan (c) + start, sizeof (float) * (size_t) n);
            else
                std::memset (dst[c] + dstOffset, 0, sizeof (float) * (size_t) n);
        }
    }

    int channels = 0, capacity = 0;
    std::vector<float> data;
    std::unique_ptr<juce::AbstractFifo> fifo;
};

/** Fixed-capacity multi-channel delay line. Capacity is a power of two set at allocate(). */
class DelayLine
{
public:
    void allocate (int numChannels, int maxDelay)
    {
        int cap = 1;
        while (cap < maxDelay + 1) cap <<= 1;
        mask = cap - 1;
        channels = numChannels;
        buffer.assign ((size_t) (numChannels * cap), 0.0f);
        writePos = 0;
    }

    int maxDelay() const noexcept { return mask; }
    bool isAllocated() const noexcept { return ! buffer.empty(); }
    void clear() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }

    /** Delays the block in place by `delay` samples (clamped to capacity). */
    void process (float* const* ch, int numChannels, int n, int delay) noexcept
    {
        delay = juce::jlimit (0, mask, delay);
        const int cap = mask + 1;
        const int numCh = juce::jmin (numChannels, channels);
        for (int c = 0; c < numCh; ++c)
        {
            float* line = buffer.data() + (size_t) c * (size_t) cap;
            float* x = ch[c];
            int w = writePos;
            for (int i = 0; i < n; ++i)
            {
                line[w] = x[i];
                x[i] = line[(w - delay) & mask];
                w = (w + 1) & mask;
            }
        }
        writePos = (writePos + n) & mask;
    }

private:
    std::vector<float> buffer;
    int mask = 0, channels = 0, writePos = 0;
};
}
