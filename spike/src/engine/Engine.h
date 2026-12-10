// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Graph.h"
#include "Recorder.h"

namespace campus
{
/** Counters the audio thread writes and the UI reads (Spec 3: counters in atomics, never logs). */
struct EngineStats
{
    std::atomic<uint64_t> callbacks { 0 }, lateCallbacks { 0 };
    std::atomic<uint64_t> underrunEvents { 0 }, underrunFrames { 0 };
    std::atomic<uint64_t> graphSwaps { 0 }, staleGraphsRejected { 0 }, retireQueueFull { 0 };
    std::atomic<float> loadNow { 0.0f }, loadMax { 0.0f };     // callback time / block time
    std::atomic<float> masterPeak { 0.0f };                    // since the last resetPeak()
    std::atomic<int> mixLatency { 0 };                         // current graph's L_mix
    std::atomic<uint64_t> framesProcessed { 0 };               // every frame the device asked for
    std::atomic<int64_t> firstUnderrunPos { -1 }, lastUnderrunPos { -1 }; // transport position
};

/** The real-time core. Platform-neutral: the app's device callback feeds it, and the tests
    call process() directly. */
class EngineCore
{
public:
    EngineCore();
    ~EngineCore();

    /** Message thread, device stopped. Drops the current graph (it was built for the old size). */
    void prepare (double sampleRate, int maxBlockSize);
    double getSampleRate() const noexcept { return rate.load(); }
    int getMaxBlock() const noexcept      { return maxBlock.load(); }
    uint32_t getConfigSerial() const noexcept { return configSerial.load(); }

    /** Audio thread. inputs[i] / outputs[i] are physical channels 0 and 1, or nullptr. */
    void process (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int n) noexcept;

    // Graph swap (Spec 3 steps 3 to 5)
    void publish (std::unique_ptr<CompiledGraph> graph);
    void collectGarbage();                    // message thread: frees graphs the audio thread handed back
    void dropCurrentGraph();                  // message thread, device stopped only

    // Transport (Spec 3: acts at the next block boundary)
    void setPlaying (bool shouldPlay) noexcept { playRequested.store (shouldPlay); }
    bool isPlaying() const noexcept { return playingAck.load(); }
    void locate (int64_t pos) noexcept { pendingLocate.store (pos); }
    int64_t getPosition() const noexcept { return position.load(); }
    /** Stops and waits until the audio thread has seen it (or the device is not running). */
    bool stopAndWait (int timeoutMs);
    void setDeviceRunning (bool running) noexcept { deviceRunning.store (running); }

    void resetPeak() noexcept { peakReset.store (true); }
    void resetLoadMax() noexcept { stats.loadMax.store (0.0f); }

    Recorder& recorder() noexcept { return rec; }
    EngineStats stats;

private:
    std::atomic<double> rate { 0.0 };
    std::atomic<int> maxBlock { 0 };
    std::atomic<uint32_t> configSerial { 0 };

    std::atomic<CompiledGraph*> pending { nullptr };
    CompiledGraph* current = nullptr;        // audio thread (or message thread while stopped)
    SpscQueue<CompiledGraph*> retired { 256 };
    juce::CriticalSection deferredLock;
    std::vector<CompiledGraph*> deferred;    // never reached the audio thread

    std::atomic<bool> playRequested { false }, playingAck { false }, deviceRunning { false }, peakReset { false };
    std::atomic<int64_t> pendingLocate { -1 }, position { 0 };
    float peakSinceReset = 0.0f;

    Recorder rec;
};

/** Graph builder thread (Spec 3 step 2). Batches edits that arrive within 20 ms. */
class GraphBuilder : private juce::Thread
{
public:
    GraphBuilder (EngineCore& e, DiskStreamer& d) : juce::Thread ("Campus graph builder"), engine (e), disk (d) {}
    ~GraphBuilder() override { stopThread (2000); }

    void start() { startThread (juce::Thread::Priority::normal); }
    void submit (GraphSpec spec);
    /** Builds and publishes on the calling thread (tests). */
    void buildNow (const GraphSpec& spec);
    uint64_t graphsBuilt() const noexcept { return built.load(); }
    bool idle() const noexcept { return ! hasPending.load() && ! building.load(); }

private:
    void run() override;
    void build (const GraphSpec& spec, bool waitForDisk);

    EngineCore& engine;
    DiskStreamer& disk;
    juce::CriticalSection lock;
    std::optional<GraphSpec> latest;
    std::atomic<bool> hasPending { false }, building { false };
    std::atomic<uint64_t> built { 0 };
    juce::WaitableEvent wake;
};
}
