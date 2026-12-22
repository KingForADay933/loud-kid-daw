// LKA Campus engine: the compiled playback graph (Spec 3, "Playback graph"). AGPLv3.
#pragma once
#include "Processor.h"
#include "Streaming.h"

namespace campus::engine
{
struct EngineStats;

/** An insert or instrument as the engine holds it: the shared processor plus the controls that
    move without a rebuild. Lives in the engine's processor pool, keyed by insert id. */
struct InsertSlot
{
    std::shared_ptr<Processor> processor;   // nullptr = pass-through
    std::atomic<bool> bypass { false };
    juce::String type;
    juce::String padsJson;   // Talent Show: the pad sounds it was made with (Spec 7)
    juce::String classId;    // VST3: the plug-in it was made for (Spec 11)
    juce::var params;        // the saved parameters last given to the processor (message thread)
};

/** Per-track state that outlives any one graph. The message thread writes the controls; the
    audio thread owns the rest. Delay lines for compensation live here too, so a rebuild during
    playback does not lose the audio already inside them. */
struct TrackState
{
    explicit TrackState (juce::String trackId) : id (std::move (trackId)) { ++live; }
    ~TrackState() { --live; }

    const juce::String id;

    // Controls (message thread -> audio thread), Spec 3 "Not every change rebuilds".
    std::atomic<float> fader { 1.0f }, pan { 0.0f };
    std::atomic<bool> mute { false }, soloMuted { false };

    // Meters (audio thread -> UI): peak since the UI last read them.
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    std::atomic<float> rmsL { 0.0f }, rmsR { 0.0f };   // loudest block RMS since the UI last read it

    // Live MIDI from a keyboard (message thread -> audio thread): status | data1 << 8 | data2 << 16.
    SpscQueue<juce::uint32> liveMidi { 512 };

    // Builder thread only: compensation delay lines, keyed by edge ("main", "send:<id>", "byp:<insert id>").
    std::map<juce::String, std::shared_ptr<DelayLine>> delays;

    // Audio thread only
    float fade = 0.0f;                        // appear/disappear fade, 5 ms (Spec 3)
    float gainL = 0.0f, gainR = 0.0f;         // smoothed fader/pan/mute gains
    bool gainsValid = false;
    const TrackStream* lastStream = nullptr;  // to crossfade when a track's audio changes
    int streamFade = 0;                       // samples left of that crossfade
    juce::MidiBuffer midi;
    struct ActiveNote { juce::int64 off; int channel, note; };
    std::array<ActiveNote, 256> active {};
    int numActive = 0;
    std::atomic<bool> fadedOut { false };     // a removed track has gone silent

    static inline std::atomic<int> live { 0 };
};

/** Live control of an automation lane (Spec 18): while a control is held (Read, Touch) or
    latched (Latch, Write), its value plays instead of the lane. On release the lane takes over
    again, gliding over glideSamples (Touch: 250 ms; Read: none). Keyed by lane id, outlives graphs. */
struct AutoOverride
{
    std::atomic<bool> active { false };
    std::atomic<float> value { 0.0f };
    std::atomic<int> glideSamples { 0 };

    // Audio thread only
    bool wasActive = false;
    float last = 0.0f, glideFrom = 0.0f;
    juce::int64 releasedAt = 0;
    int glideLength = 0;
};

/** A clip FX chain's playing state (Spec 17). Outlives graphs so a tail keeps ringing across a
    rebuild. Audio thread only. */
struct ClipFxState
{
    bool running = false;     // the chain is processing (its clip or its tail is playing)
    int quietSamples = 0;     // how long the tail has stayed below -90 dB
};

/** One clip FX chain, resolved: its own stream (read ahead by the chain's latency) and inserts. */
struct ResolvedClipFx
{
    std::shared_ptr<TrackStream> stream;
    std::vector<std::shared_ptr<InsertSlot>> inserts; // in ClipFxInfo::inserts order
    std::shared_ptr<ClipFxState> state;
};

/** One track, resolved for the graph builder: the snapshot's description plus the shared objects
    it plays through. Made on the message thread. */
struct ResolvedTrack
{
    TrackInfo info;
    std::shared_ptr<TrackState> state;
    std::shared_ptr<TrackStream> stream;          // audio and vocal tracks with regions
    std::shared_ptr<TrackStream> previousStream;  // crossfaded out over 5 ms after a content change
    std::shared_ptr<InsertSlot> instrument;
    std::vector<std::shared_ptr<InsertSlot>> inserts; // in info.inserts order
    std::vector<std::shared_ptr<std::atomic<float>>> sendLevels; // in info.sends order, linear
    std::vector<ResolvedClipFx> clipFx;           // in info.clipFx order (Spec 17)
    std::vector<std::shared_ptr<AutoOverride>> autoOverrides; // in info.automation order (Spec 18)
    bool removing = false;                        // a deleted track fading out (Spec 3)
};

struct GraphInput
{
    std::shared_ptr<const SessionSnapshot> snapshot;
    std::vector<ResolvedTrack> tracks;            // snapshot order, then removed tracks
    juce::int64 positionHint = 0;                 // where playback is now, for priming new streams
};

/** What the audio thread tells the graph about this block besides the timeline range. */
struct BlockInfo
{
    juce::int64 pos = 0;
    int numSamples = 0;
    bool playing = false;
    bool punchedIn = false;           // a recording pass is writing a take range (Spec 4 monitor table)
    bool discontinuity = false;       // locate, loop wrap or stop just happened: release held notes
    bool metronome = false;
    float metronomeGain = 0.5f;
    const float* const* inputs = nullptr;
    int numInputs = 0;
    /** Count-in (Spec 16): the transport holds still and only the click plays. countInPos counts
        from the count-in's first beat (0). */
    bool countIn = false;
    juce::int64 countInPos = 0, countInTotal = 0;
};

/** The compiled playback graph: a flat, pre-sorted node list with every buffer allocated
    (Spec 3). Built on the graph builder thread, played on the audio thread, freed on the
    message thread. */
class CompiledGraph
{
public:
    CompiledGraph (GraphInput input, int maxBlock, int numOutputs, uint32_t configSerial, uint64_t serial);
    ~CompiledGraph() { --live; }

    /** Renders one contiguous stretch of the timeline into the physical outputs (cleared first). */
    void process (const BlockInfo&, float* const* outputs, int numOutputs, EngineStats&) noexcept;
    /** Every stream ready to play from pos (for a clean start of the transport). */
    bool isPrimedAt (juce::int64 pos) noexcept;

    /** L_mix (Spec 4): latency from a track's source to the outputs, the same on every path. */
    int mixLatency() const noexcept { return physLatency; }
    uint32_t configSerial() const noexcept { return config; }
    uint64_t serialNumber() const noexcept { return serial; }
    const SessionSnapshot& snapshot() const noexcept { return *input.snapshot; }
    const GraphInput& getInput() const noexcept { return input; }
    /** True while any removed track is still fading out. */
    bool hasRemovals() const noexcept { return removals; }

    static inline std::atomic<int> live { 0 };
    static constexpr int monitorLatencyLimit = 64; // Spec 3: inserts above this are skipped while monitoring

private:
    struct Edge
    {
        int target = -1;              // node index, or -1 for physical outputs
        int physFirst = -1, physCount = 2;
        DelayLine* delay = nullptr;
        int delaySamples = 0;
        std::atomic<float>* level = nullptr;   // sends; nullptr = the main output
        float fixedLevel = 1.0f;
        bool preFader = false, sidechain = false, toCue = false;
        int levelAuto = -1;           // Spec 18: index into Node::autos
    };
    /** One playing automation lane (Spec 18). */
    struct Auto
    {
        const AutoLaneInfo* info = nullptr;
        AutoOverride* live = nullptr;
    };
    struct Ins
    {
        Processor* processor = nullptr;
        std::atomic<bool>* bypass = nullptr;
        DelayLine* bypassDelay = nullptr;
        int latency = 0;
        // Automation (Spec 18): indices into Node::autos
        int bypassAuto = -1;
        std::vector<int> paramAutos;
        bool subBlocks = false;
    };
    /** Spec 17: a clip FX chain inside a track node. */
    struct Chain
    {
        const ClipFxInfo* info = nullptr;
        TrackStream* stream = nullptr;
        ClipFxState* state = nullptr;
        std::vector<Ins> inserts;
        int latency = 0;               // the chain's total; its stream reads this far ahead
        juce::int64 tailEnd = 0;       // the latest the tail may ring to
    };
    struct Node
    {
        TrackState* state = nullptr;
        const TrackInfo* info = nullptr;
        TrackStream* stream = nullptr;
        TrackStream* previousStream = nullptr;
        Processor* instrument = nullptr;
        std::vector<Ins> inserts;
        std::vector<Chain> chains;
        std::vector<Edge> edges;
        std::vector<Auto> autos;      // Spec 18
        int faderAuto = -1, panAuto = -1, muteAuto = -1;
        std::vector<int> instrumentAutos;
        float* in[2] {};              // input / work buffer (buses accumulate here)
        float* side[2] {};            // sidechain input, or nullptr
        int finalPhysFirst = 0, finalPhysCount = 2;  // where its signal ends up (monitor path)
        int cueFinalPhysFirst = -1;
        int inLatency = 0, outLatency = 0;
        bool removing = false;
        bool liveCapable = false;
    };

    void renderSource (Node&, const BlockInfo&, EngineStats&, bool live) noexcept;
    void renderChains (Node&, const BlockInfo&, EngineStats&) noexcept;
    void runInserts (std::vector<Ins>&, float* const* work, int n, const ProcessContext&, bool liveIn, Node* automated = nullptr) noexcept;
    void runInsert (Ins&, float* const* work, int n, const ProcessContext&, bool liveIn) noexcept;
    /** A lane's value at a timeline sample (the held control's, while one is), NaN when the lane
        has nothing there (the control's own value plays). */
    double autoValue (Auto&, juce::int64 pos) noexcept;
    /** Fader, pan and mute gains at pos (lanes, else the strip's controls). */
    void gainsAt (Node&, juce::int64 pos, float& left, float& right, bool& muted) noexcept;
    /** Where a chain's stream reads for timeline pos: pos + latency, wrapped into the loop. */
    juce::int64 chainReadPos (const Chain&, juce::int64 pos) const noexcept;
    void scheduleNotes (Node&, const BlockInfo&) noexcept;
    void addMetronome (const BlockInfo&, float* const* outs, int numOuts) noexcept;
    void addCountIn (const BlockInfo&, float* const* outs, int numOuts) noexcept;

    GraphInput input;                  // keeps every shared object alive while this graph exists
    std::vector<Node> nodes;           // processing order
    std::vector<float> bufferPool;
    juce::AudioBuffer<float> temp, temp2, outBuffer, monitorBuffer, chainBuffer;
    int physLatency = 0;
    int masterPhysFirst = 0, cuePhysFirst = -1;
    float fadeStep = 0.0f;
    int streamFadeLength = 240;
    bool removals = false;
    uint32_t config;
    uint64_t serial;
};
} // namespace campus::engine
