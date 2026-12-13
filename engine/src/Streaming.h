// LKA Campus engine: streaming a track's audio from disk (Spec 3, "Disk streaming"). AGPLv3.
#pragma once
#include "Lockfree.h"
#include "Snapshot.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace campus::engine
{
/** The loop as the disk reader must follow it. The message thread writes it when it builds a graph
    (before the graph's streams start filling); the disk reader reads it. */
struct LoopState
{
    std::atomic<bool> enabled { false };
    std::atomic<juce::int64> start { 0 }, end { 0 };
};

/** Opens and reads the song's audio files. Disk-reader thread only. Files shorter than 10 s are
    loaded whole into memory (Spec 3: one-shots and kit samples); longer ones are read in place. */
class AudioFileCache
{
public:
    AudioFileCache();
    /** Adds frames [start, start + n) of the file into dst at dstOffset, times gain (a per-sample
        gain curve when gains is not null). Frames outside the file add nothing. Mono files play in
        both channels. Returns false if the file cannot be read. */
    bool addFrom (const FileRef&, juce::int64 start, int n, juce::AudioBuffer<float>& dst, int dstOffset, const float* gains);
    void clear();
    int numOpen() const { return (int) entries.size(); }

    static constexpr double memoryLimitSeconds = 10.0;

private:
    struct Entry
    {
        std::unique_ptr<juce::AudioFormatReader> reader;
        juce::AudioBuffer<float> memory;
        bool inMemory = false, failed = false;
        juce::uint32 failedAt = 0;
        juce::int64 length = 0;
        int channels = 0;
    };
    Entry* open (const FileRef&);

    juce::AudioFormatManager formats;
    std::map<juce::String, Entry> entries;
    juce::AudioBuffer<float> scratch;
};

/** One track's audio timeline (its clips or its comp, gains and fades applied) streamed through a
    ring about 2 seconds deep. The disk reader renders ahead of the play position, following the
    loop; the audio thread only reads the ring. Each chunk in the ring is tagged with its timeline
    position, so after a locate the audio thread drops stale audio and never plays the wrong spot.
    Shared by every graph whose track has the same regions, so an edit elsewhere does not refill it. */
class TrackStream
{
public:
    TrackStream (std::vector<Region> regions, std::shared_ptr<const std::vector<FileRef>> files,
                 double sampleRate, double secondsAhead = 2.0);
    ~TrackStream() { --live; }

    const std::vector<Region>& getRegions() const noexcept { return regions; }
    bool sameContent (const std::vector<Region>& r, const std::vector<FileRef>& f) const;

    /** Before the stream joins a graph: where to start filling. */
    void setInitialPosition (juce::int64 pos) noexcept;
    /** Frames rendered since the last seek (any thread). */
    int framesReady() const noexcept { return ready.load(); }
    int primeTarget() const noexcept { return primeFrames; }

    // Disk-reader thread
    void service (AudioFileCache&, const LoopState&) noexcept;

    // Audio thread
    /** Writes n frames (stereo) for timeline position pos. Returns how many were missing. */
    int render (float* const* out, int n, juce::int64 pos, bool loopOn, juce::int64 loopStart, juce::int64 loopEnd) noexcept;
    /** Drops chunks a seek made stale; call every block, playing or not. */
    void drainStale() noexcept;
    /** True if the ring holds at least primeTarget() frames from pos on. Seeks there if needed,
        so calling it while stopped also cues the stream to a new play position. */
    bool isPrimedAt (juce::int64 pos) noexcept;
    void seek (juce::int64 pos) noexcept;

    static inline std::atomic<int> live { 0 };

private:
    struct Chunk { juce::uint32 gen = 0; juce::int64 start = 0; int count = 0; };

    void renderRange (AudioFileCache&, juce::int64 start, int n) noexcept;
    bool popCurrent() noexcept;

    const std::vector<Region> regions;
    const std::shared_ptr<const std::vector<FileRef>> files;
    AudioRing ring;
    SpscQueue<Chunk> chunks { 4096 };
    int primeFrames = 0;

    // Seek request: written by the audio thread (or before publishing), read by the disk reader.
    std::atomic<juce::int64> seekPos { 0 };
    std::atomic<juce::uint32> seekGen { 0 };
    std::atomic<int> ready { 0 };

    // Disk-reader side
    juce::uint32 fillGen = ~0u;
    juce::int64 fillPos = 0;
    juce::AudioBuffer<float> chunkBuffer;
    std::vector<float> gainCurve;
    // Regions with a ClipProcessor (inline tuning): one voice each, by region index, kept while
    // the stream lives so playback continues smoothly from chunk to chunk.
    std::map<size_t, std::unique_ptr<ClipVoice>> voices;
    juce::AudioBuffer<float> voiceBuffer;

    // Audio-thread side
    juce::uint32 gen = 0;
    Chunk current;
    bool haveCurrent = false;
    juce::int64 expected = -1;
};

/** The disk-reader thread: keeps every live TrackStream topped up. Holds weak references, so a
    stream goes away once no graph uses it. */
class DiskReader : private juce::Thread
{
public:
    explicit DiskReader (const LoopState& loopState) : juce::Thread ("Campus disk reader"), loop (loopState) {}
    ~DiskReader() override { stop(); }

    void start() { startThread (juce::Thread::Priority::high); }
    void stop()  { stopThread (2000); }
    bool running() const { return isThreadRunning(); }

    void add (const std::shared_ptr<TrackStream>&);
    /** One pass over every stream on the calling thread (tests, or while the thread is stopped). */
    void serviceAllNow();
    /** Waits until each stream has its prime target ready, or the timeout passes. */
    bool waitUntilPrimed (const std::vector<std::shared_ptr<TrackStream>>&, int timeoutMs);
    void wake() { wakeEvent.signal(); }
    int numStreams();
    double longestPassMs() const noexcept { return longestPass.load(); }
    /** Call on the reader's thread only, or while it is stopped. */
    void clearFileCache() { cache.clear(); }

private:
    void run() override;
    const LoopState& loop;
    juce::CriticalSection lock;
    std::vector<std::weak_ptr<TrackStream>> streams;
    AudioFileCache cache;
    juce::CriticalSection serviceLock; // one pass at a time (thread or serviceAllNow)
    juce::WaitableEvent wakeEvent;
    std::atomic<double> longestPass { 0.0 };
};
} // namespace campus::engine
