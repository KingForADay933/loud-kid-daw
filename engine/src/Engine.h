// LKA Campus engine: the audio-thread core, the graph builder and the engine facade (Spec 3, Spec 4). AGPLv3.
//
// Threads (Spec 3): the message thread owns the song and calls Engine; the graph builder compiles
// snapshots into playback graphs; the disk reader streams clips; the take writer writes recordings;
// the device callback runs EngineCore::process(). Every link between them is a lock-free queue,
// ring or atomic.
#pragma once
#include "Roll.h"
#include "Graph.h"
#include "Preview.h"
#include "Recorder.h"
#include "Takes.h"

namespace campus::engine
{
/** Counters the audio thread writes and the UI reads (Spec 3: counters in atomics, never logs). */
struct EngineStats
{
    std::atomic<uint64_t> callbacks { 0 }, lateCallbacks { 0 };
    std::atomic<uint64_t> underrunEvents { 0 }, underrunFrames { 0 };
    std::atomic<uint64_t> graphSwaps { 0 }, staleGraphsRejected { 0 }, retireQueueFull { 0 };
    std::atomic<uint64_t> startWaitBlocks { 0 };              // blocks spent waiting for the disk on play
    std::atomic<float> loadNow { 0.0f }, loadMax { 0.0f };    // callback time / block time
    std::atomic<float> masterPeak { 0.0f };                   // since the UI last read it
    std::atomic<int> mixLatency { 0 };                        // current graph's L_mix
    std::atomic<uint64_t> framesProcessed { 0 };
    /** Stereo master output for the loudness meters (Spec 10), sized in prepare(). The audio
        thread writes; the message thread reads with Engine::readMasterTap(). */
    AudioRing masterTap;
};

/** A message from the message thread to the audio thread, acted on at the next block boundary. */
struct TransportCommand
{
    enum class Type { play, stop, locate, beginPass, punchIn, punchOut, schedule, discardPass, countIn };
    Type type = Type::play;
    juce::int64 a = 0, b = 0, c = 0;   // locate: a = pos. beginPass: a = preroll, b = punch now.
                                       // schedule: a = punch-in at, b = punch-out at, c = stop at (-1 = none)
                                       // countIn: a = samples of click before the next play moves
};

/** The real-time core. Platform-neutral: a device callback feeds it, and tests call process()
    directly. */
class EngineCore
{
public:
    EngineCore();
    ~EngineCore();

    /** Message thread, device stopped. Drops the current graph (it was built for the old size). */
    void prepare (double sampleRate, int maxBlockSize, int numInputs, int numOutputs);
    double getSampleRate() const noexcept { return rate.load(); }
    int getMaxBlock() const noexcept      { return maxBlock.load(); }
    int getNumOutputs() const noexcept    { return outputs.load(); }
    int getNumInputs() const noexcept     { return inputs.load(); }
    uint32_t getConfigSerial() const noexcept { return configSerial.load(); }

    /** Audio thread. */
    void process (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int n) noexcept;

    // Graph swap (Spec 3 steps 3 to 5)
    void publish (std::unique_ptr<CompiledGraph>);
    void collectGarbage();                      // message thread: frees graphs the audio thread handed back
    void dropCurrentGraph();                    // message thread, device stopped only

    // Transport (message thread -> audio thread)
    bool post (const TransportCommand& c) noexcept { return commands.push (c); }
    bool isPlaying() const noexcept        { return playing.load(); }
    bool isStarting() const noexcept       { return starting.load(); }
    bool isPunchedIn() const noexcept      { return punchedIn.load(); }
    bool isWriting() const noexcept        { return writingPass.load(); }
    /** A scheduled punch-in is still ahead (pre-roll) / a scheduled stop is still ahead. */
    bool isPunchInAhead() const noexcept   { return punchInAhead.load(); }
    bool isStopAhead() const noexcept      { return stopAhead.load(); }
    juce::int64 getPosition() const noexcept { return position.load(); }
    /** Samples of count-in still to play (Spec 16); the position holds still meanwhile. */
    juce::int64 getCountInLeft() const noexcept { return countInLeft.load(); }
    void setMetronome (bool on) noexcept   { metronome.store (on); }
    bool getMetronome() const noexcept     { return metronome.load(); }
    void setMetronomeGain (float g) noexcept { metronomeGain.store (g); }
    void setDeviceRunning (bool r) noexcept { deviceRunning.store (r); }
    bool isDeviceRunning() const noexcept  { return deviceRunning.load(); }
    /** How long play waits for the disk before starting anyway (Spec 3: never wait on the disk forever). */
    void setStartTimeoutMs (int ms) noexcept { startTimeoutMs.store (ms); }

    Recorder& recorder() noexcept { return rec; }
    /** Spec 19: the last minutes of every armed input, on disk. */
    CaptureBuffer& captureBuffer() noexcept { return capture; }
    const CaptureBuffer& captureBuffer() const noexcept { return capture; }
    /** Spec 20: the sound browser's preview, mixed after the master (skips its inserts). */
    PreviewPlayer& previewPlayer() noexcept { return preview; }
    /** The loop the disk reader follows. The message thread sets it before a graph's streams fill. */
    LoopState& diskLoop() noexcept { return loopState; }
    /** Message thread, after the device stopped or was lost: ends the transport and any pass,
        keeping what was written (Spec 4: interface unplugged mid-take). */
    void stopWithoutDevice() noexcept { if (! deviceRunning.load()) { stopNow (position.load(), false); pendingDiscontinuity = true; } }
    /** Only while no device is running: moves the position at once (the UI keeps working). */
    void forcePosition (juce::int64 pos) noexcept { if (! deviceRunning.load()) position.store (pos); }
    EngineStats stats;

private:
    void applyCommand (const TransportCommand&, juce::int64& pos, bool& discontinuity) noexcept;
    void stopNow (juce::int64 pos, bool discard) noexcept;
    void startPendingPass (juce::int64 pos) noexcept;

    std::atomic<double> rate { 0.0 };
    std::atomic<int> maxBlock { 0 }, inputs { 0 }, outputs { 0 };
    std::atomic<uint32_t> configSerial { 0 };

    std::atomic<CompiledGraph*> pending { nullptr };
    CompiledGraph* current = nullptr;           // audio thread (or message thread while stopped)
    SpscQueue<CompiledGraph*> retired { 256 };
    juce::CriticalSection deferredLock;
    std::vector<CompiledGraph*> deferred;

    SpscQueue<TransportCommand> commands { 256 };
    std::atomic<bool> playing { false }, starting { false }, punchedIn { false }, writingPass { false };
    std::atomic<bool> punchInAhead { false }, stopAhead { false };   // for the display
    std::atomic<bool> metronome { false }, deviceRunning { false };
    std::atomic<float> metronomeGain { 0.5f };   // -6 dB (Spec 8 default)
    std::atomic<int> startTimeoutMs { 500 };
    std::atomic<juce::int64> position { 0 };
    std::atomic<juce::int64> countInLeft { 0 };
    LoopState loopState;

    // Audio thread only
    juce::int64 punchInAt = -1, punchOutAt = -1, stopAt = -1;
    int beginPreroll = -1;            // a pass waiting for the transport to start
    juce::int64 countInPending = 0, countInTotal = 0;   // count-in asked for by the next play
    bool beginPunch = false;
    int startWaited = 0;
    bool pendingDiscontinuity = true;
    float peakHold = 0.0f;

    CaptureBuffer capture;
    Recorder rec;                     // after capture: its writer thread uses it, so it must go first
    PreviewPlayer preview;
};

/** Graph builder thread (Spec 3 step 2). Batches edits that arrive within 20 ms. */
class GraphBuilder : private juce::Thread
{
public:
    GraphBuilder (EngineCore& e, DiskReader& d) : juce::Thread ("Campus graph builder"), engine (e), disk (d) {}
    ~GraphBuilder() override { stopThread (2000); }

    void start() { startThread (juce::Thread::Priority::normal); }
    void stop()  { stopThread (2000); }
    void submit (GraphInput);
    /** Builds and publishes on the calling thread (tests, offline). */
    void buildNow (GraphInput);
    uint64_t graphsBuilt() const noexcept { return built.load(); }
    bool idle() const noexcept { return ! hasPending.load() && ! building.load(); }

private:
    void run() override;
    void build (GraphInput, bool waitForDisk);

    EngineCore& engine;
    DiskReader& disk;
    juce::CriticalSection lock, buildLock; // buildLock: one build at a time (thread or buildNow)
    std::optional<GraphInput> latest;
    std::atomic<bool> hasPending { false }, building { false };
    std::atomic<uint64_t> built { 0 };
    juce::WaitableEvent wake;
};

/** A kit sound on its own mixer channel, for live notes (format 9): which notes its voice takes. */
struct LiveVoice { int channel = 1, note = -1; std::shared_ptr<TrackState> state; };

/** Everything the app (the window, the booth, the mixer) calls. Message thread only.

    Typical use:
        Engine engine (factory);
        engine.attach (doc, songFolder);       // follows the song's changes from here on
        // device callback -> engine.core().process(...)  (DeviceHost does this)
        engine.play(); engine.record(); engine.stop();
        timer at 30-60 Hz -> engine.service();  // swaps in rebuilds, collects finished takes */
class Engine
{
public:
    explicit Engine (ProcessorFactory factory = {});
    ~Engine();

    EngineCore& core() noexcept { return engineCore; }
    const EngineCore& core() const noexcept { return engineCore; }

    // ---- Device -------------------------------------------------------------------------
    /** Device stopped: sizes everything for the new device and rebuilds. Same as
        core().prepare() followed by deviceConfigured(). */
    void prepare (double sampleRate, int maxBlock, int numInputs, int numOutputs);
    /** Message thread, after core().prepare(): prepares processors for the new rate and block
        size and rebuilds the graph. */
    void deviceConfigured();
    /** Message thread: the device stopped or was lost. Ends any pass and tells the user. */
    void deviceStopped (const juce::String& deviceName);
    /** Driver-reported latencies and the loopback correction L_cal (Spec 4; stored with the
        device settings, not the song). */
    void setDeviceLatencies (int inputSamples, int outputSamples) { latIn = inputSamples; latOut = outputSamples; }
    void setLoopbackCorrection (int samples) { latCal = samples; }
    /** Starts the disk reader, graph builder and take writer threads (the app does this once). */
    void startThreads();
    void stopThreads();

    // ---- Song ---------------------------------------------------------------------------
    /** Follows this song from now on. Chains onto the document's existing change callbacks,
        so the window can set its own first. */
    void attach (SongDocument& doc, const juce::File& songFolder);
    void detach();
    /** Pattern mode plays each instrument track's current pattern (Spec 6). */
    void setCurrentPattern (const juce::String& trackId, const juce::String& patternId);
    /** Listen (Spec 8): this vocal track plays the whole take instead of its comp; empty = comp. */
    void setListenTake (const juce::String& trackId, const juce::String& takeId);
    juce::String getListenTake (const juce::String& trackId) const;
    /** Inline tuning (Spec 14): where audio clips with pitch edits get their processor. Kept across
        attach(). Call songChanged() when what it returns changes (an analysis finished). */
    void setClipProcessorSource (decltype (SnapshotOptions::clipProcessor) source) { options.clipProcessor = std::move (source); songChanged(); }
    /** Call after any structural change (attach() does this for you). Batched: rebuilds at most
        every 20 ms, from service(). */
    void songChanged();
    /** A fader, pan, send, mute, solo, bypass or parameter moved: no rebuild (attach() wires it). */
    void parameterChanged (const juce::ValueTree& node, const juce::Identifier& property);
    /** Builds and swaps in a graph now, waiting for it (tests, and after opening a song). */
    void rebuildNow();
    /** Export (Spec 12): set before attach() on an engine made only for rendering. Plays straight
        through (no loop), tells every processor it renders offline, and leaves out the master's
        inserts for "Mix only". */
    void setRenderMode (bool offline, bool withMasterInserts)
    {
        nonRealtime = offline;
        options.ignoreLoop = true;
        options.masterInserts = withMasterInserts;
    }

    /** Message-thread housekeeping, 30-60 times a second: batched rebuilds, freeing old graphs,
        latency changes, finished takes, disk-full stops. */
    void service();

    // ---- Transport ----------------------------------------------------------------------
    void play();
    void stop();
    void togglePlay() { isPlaying() ? stop() : play(); }
    bool isPlaying() const noexcept { return engineCore.isPlaying() || engineCore.isStarting(); }
    void locate (juce::int64 samples);
    void locateTicks (juce::int64 ticks);
    /** The transport position (song-rate samples). Lock-free; poll it at screen rate. */
    juce::int64 getPosition() const noexcept { return engineCore.getPosition(); }
    /** What the listener hears now: the position minus L_mix and the output latency. Draw the
        playhead here. */
    juce::int64 getAudiblePosition() const noexcept;
    void setMetronome (bool on) { engineCore.setMetronome (on); }
    bool getMetronome() const { return engineCore.getMetronome(); }

    // ---- Recording (Spec 4, Spec 8) -----------------------------------------------------
    struct RecordRange { juce::int64 start = 0, end = 0; };     // samples
    /** Ctrl+Space / F12 / numpad 3.
        Stopped: loop record if loop record is on and the loop is on (and no other range is given),
        selection record if a range is given (pre-roll, punch over the range, post-roll),
        otherwise from here until stop, with the pre-roll before it. Pre-roll that does not fit
        before bar 1 is counted in.
        Playing: punches in, and on the next press out (QuickPunch without a mode, R2). */
    juce::Result record (std::optional<RecordRange> selection = {});
    /** Plays a planned pass without recording audio (MIDI passes, Spec 16): from its start, after
        its count-in, straight through a loop that would cut it. */
    void playRoll (const RollPlan&);
    enum class RollPhase { none, countIn, preRoll, postRoll };
    /** Which part of the roll around a recording is playing now (none while punched in). */
    RollPhase getRollPhase() const noexcept;
    /** Ctrl+Period: stops and keeps the pass as unused audio, no takes (Spec 8). */
    void discardPass();
    bool isRecording() const noexcept { return engineCore.isWriting(); }
    bool isPunchedIn() const noexcept { return engineCore.isPunchedIn(); }
    void setPrerollBars (double bars)  { prerollBars = juce::jmax (0.0, bars); }
    void setPostrollBars (double bars) { postrollBars = juce::jmax (0.0, bars); }
    void setLoopRecord (bool on)       { loopRecord = on; }
    bool getLoopRecord() const         { return loopRecord; }
    /** Minutes of recording left on the song's disk for the armed inputs (Spec 4 warning < 2). */
    double recordMinutesLeft() const;
    /** Total live latency for the transport bar readout (Spec 3), milliseconds. */
    double liveLatencyMs() const;
    /** The shift a take made now would get: L_mix + L_out + L_in + L_cal. */
    juce::int64 placementShift() const;

    /** Called on the message thread after a pass lands in the song (or is dropped). */
    std::function<void (const PassResult&, const CommitResult&)> onPassFinished;
    /** Called when something stops the transport or a pass that the user did not (disk full,
        device lost); the text is for the user. */
    std::function<void (const juce::String&)> onProblem;

    // ---- Sound browser preview (Spec 20) ---------------------------------------------------
    /** Plays a sound (decoded at the device's rate) on the preview bus: after the master, so the
        master's inserts never limit it. startAt >= 0: starts when playback reaches that sample. */
    void preview (std::shared_ptr<const juce::AudioBuffer<float>> sound, float gain, juce::int64 startAt = -1)
    {
        engineCore.previewPlayer().play (std::move (sound), gain, startAt);
    }
    void stopPreview() { engineCore.previewPlayer().stop(); }
    bool isPreviewing() const noexcept { return const_cast<EngineCore&> (engineCore).previewPlayer().isPlaying(); }

    // ---- Capture (Spec 19) ----------------------------------------------------------------
    /** Preferences (per user, not song data): "Keep a capture buffer while armed" and its length. */
    void setCaptureSettings (bool enabled, double minutes);
    bool getCaptureEnabled() const noexcept { return captureEnabled; }
    double getCaptureMinutes() const noexcept { return captureMinutes; }
    /** The transport bar's "Capture on" light: a track is armed and its input is being kept. */
    bool isCaptureOn() const noexcept { return captureEnabled && engineCore.captureBuffer().isOn(); }
    struct CaptureResult
    {
        bool toTimeline = false;              // playing: new takes; stopped: files for the Captures list
        CommitResult commit;                  // toTimeline: the takes (one undo step)
        juce::Array<juce::File> files;        // stopped: the WAVs written to the Captures folder
        double seconds = 0.0;                 // how much was captured
    };
    /** Ctrl+Shift+C. Playing: everything since play started (up to the buffer's length) becomes a
        take on each armed track, where it was heard, winning its comp range. Stopped: the last
        phrase (ended by 2 s of silence) is written to `capturesFolder`. Recording: refused. */
    juce::Result capture (const juce::File& capturesFolder, CaptureResult& out);
    /** Below this a sample counts as silence when finding the last phrase (-50 dBFS). */
    static constexpr float captureSilence = 0.0031623f;

    // ---- Live MIDI, meters ---------------------------------------------------------------
    /** A note played live into an instrument track (grid clicks, piano keys). Message thread. */
    void sendLiveMidi (const juce::String& trackId, const juce::MidiMessage&);
    /** Where the MIDI keyboard plays (Spec 16): an instrument track, or empty for nowhere. Message thread. */
    void setLiveInputTrack (const juce::String& trackId);
    /** The MIDI keyboard: any thread (the MIDI driver's), lock-free for the audio thread. */
    void sendLiveInput (const juce::MidiMessage&) noexcept;
    /** Play after `samples` of click (Spec 16 Pattern-mode count-in); the position holds still meanwhile. */
    void playWithCountIn (juce::int64 samples);
    struct Meter { float left = 0, right = 0, rmsLeft = 0, rmsRight = 0; };
    /** Peak and loudest block RMS since the last call, linear. */
    Meter readMeter (const juce::String& trackId);
    /** Up to maxFrames of the master output since the last call (left, right). Returns the count. */
    int readMasterTap (float* left, float* right, int maxFrames);
    /** The processor playing an insert or instrument, for its editor window (nullptr when the
        insert is not in the current graph or has no processor). Message thread. */
    std::shared_ptr<Processor> findProcessor (const juce::String& insertId) const;

    /** Automation (Spec 18), message thread: while `active`, the lane plays `value` (a held or
        latched control) instead of its points; on release it glides back over glideSamples. */
    void setAutomationOverride (const juce::String& laneId, bool active, float value, int glideSamples = 0);
    /** Stop: every held lane goes back to its points at once. */
    void releaseAllAutomationOverrides();
    float readMasterPeak() { return engineCore.stats.masterPeak.exchange (0.0f); }
    int getMixLatency() const noexcept { return engineCore.stats.mixLatency.load(); }
    /** The song and device rates differ: clips would play at the wrong speed (resampling is later). */
    bool sampleRateMismatch() const;

    DiskReader& diskReader() noexcept { return disk; }
    GraphBuilder& graphBuilder() noexcept { return builder; }
    std::shared_ptr<const SessionSnapshot> currentSnapshot() const { return snapshot; }

private:
    GraphInput resolve (std::shared_ptr<const SessionSnapshot>);
    void updateSoloMutes();
    void startRoll (const RollPlan&);
    void restoreLoop();
    juce::Result openPass (bool punchNow, int preroll, bool loopRec);
    std::shared_ptr<InsertSlot> slotFor (const InsertInfo&);
    void checkLatencyChanges();
    void updateCapture();
    std::vector<const TrackInfo*> armedInputs() const;

    EngineCore engineCore;
    DiskReader disk { engineCore.diskLoop() };
    GraphBuilder builder { engineCore, disk };
    ProcessorFactory factory;

    SongDocument* doc = nullptr;
    std::unique_ptr<SongFolder> folder;
    std::function<void()> chainedStructure;
    std::function<void (const juce::ValueTree&, const juce::Identifier&)> chainedParameter;
    SnapshotOptions options;
    bool nonRealtime = false;

    std::shared_ptr<const SessionSnapshot> snapshot;
    std::shared_ptr<const std::vector<FileRef>> files;
    std::map<juce::String, std::shared_ptr<TrackState>> trackStates;
    juce::SpinLock liveLock;                    // two senders (message thread, MIDI thread) share each queue
    juce::String liveInputTrack;
    std::shared_ptr<TrackState> liveInput;
    /** Kit sounds on their own mixer channels (format 9): a key or pad played live goes to the
        voice that plays that sound, so it sounds (and meters) where the pattern's notes do. */
    std::map<juce::String, std::vector<LiveVoice>> liveVoices;   // kit track id -> its voices (message thread)
    std::vector<LiveVoice> liveInputVoices;                      // the MIDI keyboard track's, under liveLock
    std::map<juce::String, std::shared_ptr<InsertSlot>> slots;
    std::map<juce::String, std::shared_ptr<std::atomic<float>>> sendLevels;
    std::map<juce::String, std::shared_ptr<TrackStream>> streams;
    // Clip FX (Spec 17), keyed "<track id>/<clip or range id>".
    std::map<juce::String, std::shared_ptr<TrackStream>> chainStreams;
    std::map<juce::String, std::shared_ptr<ClipFxState>> chainStates;
    std::map<juce::String, std::shared_ptr<AutoOverride>> autoOverrides; // lane id (Spec 18)
    std::set<juce::String> lastAutomated;   // "<insert id>\n<param id>" the last graph automated
    std::vector<ResolvedTrack> lastTracks;      // what the last graph played (for removals)
    std::map<juce::String, int> lastLatencies;  // insert id -> latency the last graph used
    std::map<juce::String, bool> soloFlags;     // track id -> soloed, kept current between rebuilds
    juce::uint32 lastLatencyCheck = 0;

    bool dirty = false;
    juce::uint32 dirtySince = 0;
    int latIn = 0, latOut = 0, latCal = 0;
    double prerollBars = 2.0, postrollBars = 1.0;  // Spec 4 defaults
    bool loopRecord = false;
    bool loopSetAside = false, loopSetAsidePlayed = false;   // a pass is playing through the loop
    juce::String passId;
    int passNumber = 0;
    bool captureEnabled = true;
    double captureMinutes = 5.0;               // Spec 19 default
    std::shared_ptr<const SessionSnapshot> captureMaskFor;   // the snapshot the armed-input mask came from
    juce::File captureTemp;                    // rolling files of a song that has no folder yet
};
} // namespace campus::engine
