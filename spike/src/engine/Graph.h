// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Processors.h"
#include "Sources.h"

namespace campus
{
struct EngineStats;

/** Per-track state that outlives any one graph: the delay-compensation line and the fade. */
struct TrackState
{
    explicit TrackState (int trackId) : id (trackId) { pdc.allocate (2, 16384); ++live; }
    ~TrackState() { --live; }

    const int id;
    DelayLine pdc;
    float fade = 0.0f;                    // audio thread only
    std::atomic<bool> fadedOut { false }; // set by the audio thread once a removed track is silent
    static inline std::atomic<int> live { 0 };
};

/** What the model hands the graph builder (Spec 3, step 1): a read-only description. */
struct TrackSpec
{
    std::shared_ptr<TrackState> state;
    std::shared_ptr<Source> source;
    std::vector<std::shared_ptr<SharedProcessor>> inserts;
    float gain = 1.0f, pan = 0.0f; // pan -1 left .. +1 right
    bool removing = false;          // fade out over 5 ms, then drop
};

struct GraphSpec
{
    std::vector<TrackSpec> tracks;
    std::vector<std::shared_ptr<SharedProcessor>> master;
};

/** The compiled playback graph: a flat, pre-sorted node list with every buffer allocated.
    Tracks run first (each after its source), then the master chain. */
class CompiledGraph
{
public:
    CompiledGraph (const GraphSpec& spec, double sampleRate, int maxBlock, uint32_t configSerial, uint64_t serial);
    ~CompiledGraph() { --live; }

    /** Returns the peak of the master mix for this block. */
    float process (float* outL, float* outR, int n, int64_t pos, bool playing, EngineStats& stats) noexcept;

    /** Latency from a track's source to the outputs, the same on every path after compensation. */
    int mixLatency() const noexcept { return maxTrackLatency + masterLatency; }
    uint32_t configSerial() const noexcept { return config; }
    uint64_t serialNumber() const noexcept { return serial; }

    static inline std::atomic<int> live { 0 };

private:
    struct Node
    {
        TrackState* state;
        Source* source;
        std::vector<SharedProcessor*> inserts;
        int pathLatency, compensation;
        float gainL, gainR;
        bool removing;
    };

    GraphSpec keepAlive; // holds references so nothing used here is freed on the audio thread
    std::vector<Node> nodes;
    std::vector<SharedProcessor*> master;
    juce::AudioBuffer<float> trackBuffer, mixBuffer;
    int maxTrackLatency = 0, masterLatency = 0;
    float fadeStep = 0.0f;
    uint32_t config;
    uint64_t serial;
};
}
