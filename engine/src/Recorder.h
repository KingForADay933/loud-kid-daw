// LKA Campus engine: the recording path (Spec 4). AGPLv3.
#pragma once
#include "Lockfree.h"
#include "Capture.h"
#include "WavFile.h"
#include <optional>

namespace campus::engine
{
/** One armed track in a recording pass: which inputs it records and the file they go to. */
struct PassTrack
{
    juce::String trackId, trackName;
    int inputFirst = 0;           // physical input, 0 = In 1
    int numChannels = 1;          // 1 = mono file, 2 = stereo file
    juce::File file;
};

/** Something that happened during a pass, at an exact frame of the pass files. */
struct PassMark
{
    enum class Kind { punchIn, punchOut, jump };
    Kind kind = Kind::punchIn;
    juce::int64 frame = 0;        // frames into the pass files
    juce::int64 timeline = 0;     // transport position at that frame (after a jump: where it landed)
};

/** A finished pass, as the take writer reports it. Turned into takes on the message thread
    (Takes.h). */
struct PassResult
{
    juce::String passId;
    int passNumber = 0;
    std::vector<PassTrack> tracks;
    juce::StringArray hashes;     // SHA-256 of each file, in tracks order (Spec 2 content hash)
    juce::int64 frames = 0;       // frames in each file
    juce::int64 startTimeline = 0;// transport position of frame 0
    std::vector<PassMark> marks;  // in order
    juce::int64 shift = 0;        // L_mix + L_out + L_in + L_cal at the start of the pass (Spec 4)
    juce::int64 gapFrames = 0;    // silence written for record-buffer overflows
    int gapCount = 0;
    bool loopRecord = false;
    bool discarded = false;       // Ctrl+Period: kept as unused audio, no takes (Spec 8)
    bool deleted = false;         // no punch happened: the files were removed (Spec 4)
    bool writeFailed = false;     // disk full or a write error: the pass stopped early
    float maxRingFill = 0.0f;
};

/** Spec 4's recording path:
        raw input -> 10 s capture history -> record ring -> take writer thread -> 32-bit float WAV.
    One file per armed track for the whole pass. The audio thread copies input; the writer thread
    writes and updates each header every half second, so a crash loses at most that much (Spec 4
    asks for at most 1 s). */
class Recorder : private juce::Thread
{
public:
    static constexpr int maxInputChannels = 16;
    static constexpr int maxPassTracks = 8;        // Spec 4: up to 8 armed inputs at once
    static constexpr juce::uint32 headerIntervalMs = 500;

    Recorder() : juce::Thread ("Campus take writer") {}
    ~Recorder() override;

    /** Message thread, device stopped. Ends any pass (Spec 4: device lost keeps the take).
        Does not start the writer thread: the engine does that in startThreads(). */
    void prepare (double sampleRate, int numInputs);

    // ---- Message thread ---------------------------------------------------------------------
    /** Opens the files. The audio thread starts writing when the engine calls beginAudio(). */
    juce::Result openPass (std::vector<PassTrack> tracks, const juce::String& passId, int passNumber,
                           juce::int64 shift, bool loopRecord);
    bool isPassOpen() const noexcept { return open.load(); }
    bool hasFailed() const noexcept { return failed.load(); }
    /** Collects a pass the writer has finished, if any. */
    std::optional<PassResult> takeFinished();
    /** Runs the writer on the calling thread (tests). */
    void serviceWriterNow() { serviceWriter(); if (captureBuffer != nullptr) captureBuffer->service(); }
    /** The capture buffer (Spec 19) shares this thread: its files are written here too. */
    void setCaptureBuffer (CaptureBuffer* c) noexcept { captureBuffer = c; }
    void startWriterThread() { if (! isThreadRunning()) startThread (juce::Thread::Priority::high); }
    void stopWriterThread() { stopThread (4000); }
    bool writerRunning() const { return isThreadRunning(); }
    juce::int64 framesWritten() const noexcept { return writtenFrames.load(); }
    float ringFill() const noexcept { return ringFillMax.load(); }
    /** Frames of capture history available now (for record-on-the-fly handles). */
    int historyAvailable() const noexcept { return historyFilledAtomic.load(); }

    // ---- Audio thread -----------------------------------------------------------------------
    /** Always on: keeps the last 10 s of every input (Spec 4, step 2). */
    void capture (const float* const* inputs, int numInputs, int n) noexcept;
    /** Starts writing at this block. `preroll` frames come from the capture history first. */
    void beginAudio (juce::int64 timelinePos, int preroll) noexcept;
    void write (const float* const* inputs, int numInputs, int n) noexcept;
    void mark (PassMark::Kind, juce::int64 timelinePos) noexcept;
    /** Ends the pass at this block; the writer then finalises. */
    void endAudio (bool discard) noexcept;
    bool isWriting() const noexcept { return writing; }
    juce::int64 audioFrames() const noexcept { return frames; }

private:
    void run() override;
    void serviceWriter();
    void finalise();
    void closeAll();

    double rate = 48000.0;
    int inputs = 0;
    CaptureBuffer* captureBuffer = nullptr;

    // Audio thread only
    std::array<std::vector<float>, maxInputChannels> history;
    int historyWrite = 0, historyFilled = 0;
    bool writing = false;
    juce::int64 frames = 0;
    std::atomic<int> historyFilledAtomic { 0 };

    // Shared
    std::array<AudioRing, maxPassTracks> rings;
    std::array<int, maxPassTracks> trackFirst {}, trackChannels {}; // set before `open`, read by the audio thread
    std::atomic<int> numTracks { 0 };
    std::array<std::atomic<juce::int64>, maxPassTracks> dropped {};
    SpscQueue<PassMark> marks { 4096 };
    std::atomic<bool> open { false }, audioEnded { false }, discardRequested { false }, failed { false };
    std::atomic<juce::int64> startTimeline { 0 }, writtenFrames { 0 };
    std::atomic<float> ringFillMax { 0.0f };

    // Writer side
    juce::CriticalSection writerLock;
    std::vector<PassTrack> passTracks;     // set before open is true; read-only while open
    std::array<std::unique_ptr<WavFileWriter>, maxPassTracks> writers;
    std::array<juce::int64, maxPassTracks> droppedSeen {};
    juce::AudioBuffer<float> drain;
    PassResult pending;
    juce::uint32 lastHeaderUpdate = 0;
    std::optional<PassResult> finished;
};
} // namespace campus::engine
