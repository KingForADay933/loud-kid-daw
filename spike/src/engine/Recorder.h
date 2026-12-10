// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Lockfree.h"
#include "WavFile.h"
#include <optional>

namespace campus
{
/** Spec 4 recording path, cut down for the spike:
    raw input -> 10 s capture history -> record ring -> take writer thread -> 32-bit float WAV.
    One mono file per armed input. Record starts and stops at a block boundary, which is an
    exact sample on the timeline. The 2 seconds before the press come from the capture
    history (record-on-the-fly handles). */
class Recorder : private juce::Thread
{
public:
    static constexpr int maxInputs = 2;
    /** Spec 4 asks for a header update at least every second so a crash loses at most 1 s.
        The spike updates twice as often to leave margin for the writer's own lag. */
    static constexpr juce::uint32 headerIntervalMs = 500;

    struct TakeInfo
    {
        std::vector<juce::File> files;
        std::vector<int> inputs;           // physical input index, 0 = In 1
        int64_t timelineStart = 0;         // timeline sample of the first frame in the files
        int64_t prerollFrames = 0;
        int64_t frames = 0;                // frames per file
        int64_t gapFrames = 0;             // silence written for record-ring overflows
        int64_t gapCount = 0;
        bool closedCleanly = false;
        float maxRingFill = 0.0f;          // fraction, 0..1 (Spec 4: above 0.5 = "disk slow" light)
    };

    Recorder() : juce::Thread ("Campus take writer") {}
    ~Recorder() override { stopThread (4000); }

    /** Message thread, device stopped. */
    void prepare (double sampleRate);

    /** Message thread. Opens the files, then asks the audio thread to start at its next block. */
    juce::Result startPass (const juce::File& folder, const juce::String& baseName,
                            std::vector<int> inputs, double prerollSeconds);
    /** Message thread. The audio thread stops at its next block; the writer then finalises. */
    void stopPass();
    bool isBusy() const noexcept { return busy.load(); }
    bool isRecording() const noexcept { return recording.load(); }
    int64_t framesCaptured() const noexcept { return captured.load(); }
    int64_t passTimelineStart() const noexcept { return passStart.load(); }
    std::optional<TakeInfo> takeFinished();
    juce::File currentSidecar() const;
    /** Slowest header update + flush to disk, in ms, since the pass started. */
    double slowestHeaderUpdateMs() const noexcept { return slowestHeader.load(); }

    /** Audio thread. inputs[i] is physical input i, or nullptr. */
    void processBlock (const float* const* inputs, int n, int64_t timelinePos) noexcept;

    /** Lets tests run the writer synchronously instead of on its thread. */
    void serviceWriterNow() { serviceWriter(); }
    void startWriterThread() { startThread (juce::Thread::Priority::high); }

    static void writeSidecar (const juce::File& f, const TakeInfo& info, double sampleRate, bool finalised);

private:
    void run() override;
    void serviceWriter();
    void finalise();

    double rate = 48000.0;

    // Audio thread only
    std::array<std::vector<float>, maxInputs> history;
    int historyWrite = 0, historyFilled = 0;

    std::array<AudioRing, maxInputs> rings;
    std::array<std::atomic<bool>, maxInputs> armed {};
    std::array<std::atomic<int64_t>, maxInputs> dropped {};
    std::atomic<int> command { 0 };              // 1 = start, 2 = stop
    std::atomic<int> prerollWanted { 0 };
    std::atomic<bool> recording { false }, audioStopped { false }, busy { false };
    std::atomic<int64_t> passStart { 0 }, prerollTaken { 0 }, captured { 0 };
    std::atomic<float> ringFillMax { 0.0f };

    // Writer side (message thread sets up, writer thread runs)
    juce::CriticalSection writerLock;
    std::array<std::unique_ptr<WavFileWriter>, maxInputs> writers;
    std::array<int64_t, maxInputs> droppedSeen {};
    std::vector<float> drainBuffer;
    TakeInfo pending;
    juce::File sidecar;
    juce::uint32 lastHeaderUpdate = 0;
    std::optional<TakeInfo> finished;
    std::atomic<double> slowestHeader { 0.0 };
};
}
