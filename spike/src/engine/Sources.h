// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Lockfree.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace campus
{
/** Something a track plays: a streamed clip, or a generated test signal. */
class Source
{
public:
    virtual ~Source() = default;
    /** Renders n frames for timeline position pos (adds nothing when not playing).
        Writes, not adds. Returns how many frames were missing (disk under-run). */
    virtual int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept = 0;
};

/** A clip streamed from disk through a ring buffer about 2 seconds deep (Spec 3, disk streaming).
    The disk reader thread fills it; the audio thread only reads from the ring.
    The spike loops each clip so a 30-minute run can use short files. */
class ClipStream : public Source
{
public:
    explicit ClipStream (juce::File f) : file (std::move (f)) { ++live; }
    ~ClipStream() override { --live; }

    /** Message thread. Opens the file and sizes the ring. Fails if the rate differs from the device. */
    juce::Result open (juce::AudioFormatManager& formats, double deviceRate, double secondsAhead = 2.0);

    // Disk reader thread
    void service() noexcept;
    void requestRewind() noexcept { rewindRequested.store (true); }

    // Any thread
    bool isPrimed() const noexcept { return ring.available() >= primeFrames && ! rewindRequested.load(); }
    const juce::File& getFile() const noexcept { return file; }

    // Audio thread
    int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept override;

    static inline std::atomic<int> live { 0 };

private:
    juce::File file;
    std::unique_ptr<juce::AudioFormatReader> reader;
    AudioRing ring;
    juce::AudioBuffer<float> chunk;
    int64_t readPos = 0;
    int primeFrames = 0;
    std::atomic<bool> rewindRequested { false };
};

/** Plays a short test burst at fixed timeline positions (loopback and placement checks). */
class ClickSource : public Source
{
public:
    ClickSource (std::vector<float> burstSamples, int64_t firstAt, int64_t every, int count, int onlyChannel, float gain);
    int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept override;

    int64_t clickPosition (int index) const noexcept { return first + interval * index; }
    int numClicks() const noexcept { return clicks; }
    const std::vector<float>& burst() const noexcept { return shape; }

    /** A 64-sample Hann-windowed chirp: broadband, so cross-correlation finds it sharply. */
    static std::vector<float> makeBurst (double sampleRate);

private:
    std::vector<float> shape;
    int64_t first, interval;
    int clicks, channel;
    float gain;
};

/** A steady sine tone, the same at any position. Smooth, so a click on top of it is easy to hear. */
class ToneSource : public Source
{
public:
    ToneSource (double hz, float g, double sampleRate) : freq (hz), gain (g), rate (sampleRate) {}
    int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept override;

private:
    double freq;
    float gain;
    double rate;
};

/** Deterministic noise, the same at any position, for null tests without disk. */
class NoiseSource : public Source
{
public:
    explicit NoiseSource (float g) : gain (g) {}
    int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept override;
    static float valueAt (int64_t index, int channel) noexcept;

private:
    float gain;
};

/** Background thread that keeps every live ClipStream's ring topped up.
    Holds weak references, so a stream goes away when no graph or scene uses it. */
class DiskStreamer : private juce::Thread
{
public:
    DiskStreamer() : juce::Thread ("Campus disk reader") {}
    ~DiskStreamer() override { stop(); }

    void start() { startThread (juce::Thread::Priority::high); }
    void stop()  { stopThread (2000); }

    void add (const std::shared_ptr<ClipStream>& s);
    /** Fill every stream once, on the calling thread (tests, or before the thread starts). */
    void serviceAllNow();
    void rewindAll();
    bool waitUntilPrimed (const std::vector<std::shared_ptr<ClipStream>>& streams, int timeoutMs);
    int numStreams();
    /** Longest single pass over all streams, in ms (a long one starves the rings). */
    double longestPassMs() const noexcept { return longestPass.load(); }
    void resetTiming() noexcept { longestPass.store (0.0); }

private:
    void run() override;
    juce::CriticalSection lock;
    std::vector<std::weak_ptr<ClipStream>> streams;
    juce::WaitableEvent wake;
    std::atomic<double> longestPass { 0.0 };
};
}
