// LKA Campus engine: what the engine needs from the song, as plain data (Spec 3, step 1). AGPLv3.
//
// The message thread turns the session model (model/, Spec 1) into a SessionSnapshot. Everything
// after that (graph building, disk streaming, the audio thread) reads only the snapshot, never
// the model. Positions here are all in samples at the song's rate: beat-locked clips and pattern
// notes are converted through the song's tempo map when the snapshot is taken.
#pragma once
#include <Model.h>
#include <GainLine.h>
#include <Automation.h>
#include "ClipProcessor.h"
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace campus::engine
{
/** A file the song plays, resolved to its place on disk. */
struct FileRef
{
    juce::File file;
    int channels = 0;
    juce::int64 length = 0;     // samples, as the pool says
    bool missing = false;
};

/** One fade shape (Spec 9). curve: 0 = linear, +1 = equal power (fast start), -1 = slow start. */
struct FadeShape
{
    juce::int64 length = 0;     // samples
    float curve = 0.0f;

    bool operator== (const FadeShape&) const = default;
};

/** A piece of one audio file placed on the timeline: an audio clip, or one segment of a comp. */
struct Region
{
    int file = -1;                  // index into SessionSnapshot::files
    juce::int64 start = 0;          // timeline, samples
    juce::int64 length = 0;
    juce::int64 fileOffset = 0;     // file frame that plays at `start`
    float gain = 1.0f;              // clip gain, linear
    FadeShape fadeIn, fadeOut;
    /** Inline tuning (Spec 14): plays the file through this instead of copying it. Null = plain. */
    std::shared_ptr<const ClipProcessor> processor;
    /** Clip gain line (Spec 17), by file sample, on top of `gain`. Null = flat. */
    std::shared_ptr<const gain::Line> gainLine;
    /** Only [playFrom, playTo) of the region sounds (timeline samples). Clip FX on a comp range
        (Spec 17) cut a region into the parts outside and inside the range this way, so gains,
        fades and pitch voices still run exactly as they would on the whole region. */
    juce::int64 playFrom = std::numeric_limits<juce::int64>::min();
    juce::int64 playTo = std::numeric_limits<juce::int64>::max();

    juce::int64 end() const { return start + length; }
    juce::int64 soundStart() const { return juce::jmax (start, playFrom); }
    juce::int64 soundEnd() const { return juce::jmin (end(), playTo); }
    bool operator== (const Region& o) const
    {
        return file == o.file && start == o.start && length == o.length && fileOffset == o.fileOffset
               && playFrom == o.playFrom && playTo == o.playTo
               && (gainLine == nullptr ? o.gainLine == nullptr : (o.gainLine != nullptr && *gainLine == *o.gainLine))
               && juce::exactlyEqual (gain, o.gain) && fadeIn == o.fadeIn && fadeOut == o.fadeOut
               && (processor == nullptr) == (o.processor == nullptr)
               && (processor == nullptr || processor == o.processor || processor->contentKey() == o.processor->contentKey());
    }
};

/** A note for a track's instrument (from pattern clips). */
struct NoteEvent
{
    juce::int64 time = 0;           // samples
    juce::int64 length = 0;         // samples, at least 1
    int channel = 1;                // MIDI channel 1 to 16
    int note = 60;
    int velocity = 100;             // 1 to 127

    bool operator== (const NoteEvent&) const = default;
};

enum class Monitor { autoMode, on, off };

struct SendInfo
{
    juce::String id;
    int target = -1;                // track index
    float level = 1.0f;             // linear
    bool preFader = false;
    bool sidechainOnly = false;
};

struct InsertInfo
{
    juce::String id;                // the insert's id (stable across edits)
    juce::String type;              // "lka.vstrip", "vst3", ...
    int slot = 0;
    bool bypass = false;
    juce::var params, extra;        // as saved (Spec 2)
    // Third-party plug-ins (Spec 11): which plug-in, and its own state bytes as last saved.
    juce::String classId, name, vendor, version;
    std::shared_ptr<const juce::MemoryBlock> state;
};

/** Where a strip's output goes: another track, or a pair of physical outputs. */
struct OutputInfo
{
    int track = -1;                 // index of the bus/group/master it feeds, or -1
    int firstChannel = -1;          // physical output (0 = Out 1) when track is -1; -1 too = no output
    int numChannels = 2;
};

/** Clip FX (Spec 17): audio that plays through its own short insert chain before the track's
    inserts. An audio clip with FX (Audio tracks) or a comp FX range (Vocal tracks). */
struct ClipFxInfo
{
    juce::String id;                // the clip's or the FX range's id
    juce::int64 start = 0, end = 0; // timeline samples where its audio plays
    bool cutTail = false;           // "Cut tail at clip end"
    std::vector<InsertInfo> inserts; // slot order
    std::vector<Region> regions;    // sorted by start; these are not in TrackInfo::regions

    /** Tails ring up to this long past the end (Spec 17: 5 s, or until below -90 dB). */
    static constexpr double maxTailSeconds = 5.0;
};

/** One automation lane that plays (Spec 18): its target and its content. Lanes in Off, lanes
    with nothing on them in Read, and every lane while automation is suspended are left out. */
struct AutoLaneInfo
{
    enum class Target { fader, pan, mute, send, bypass, param };
    juce::String id;                // the lane's id (its live-control override is keyed by it)
    Target target = Target::fader;
    int send = -1;                  // Target::send: index into TrackInfo::sends
    juce::String insertId;          // bypass, param: the insert or instrument
    juce::String paramId;           // param: the processor's parameter id
    autom::Mode mode = autom::Mode::read;
    /** Points and clips. For insert parameters the engine fills in the processor's range. */
    std::shared_ptr<const autom::Lane> lane;
    int paramIndex = -1;            // filled in by the engine (Processor::automationIndex)
};

struct TrackInfo
{
    juce::String id, name;
    TrackType type = TrackType::audio;
    BusKind busKind = BusKind::none;
    OutputInfo output;
    float fader = 1.0f;             // linear
    float pan = 0.0f;               // -1 to 1
    bool mute = false, solo = false;
    bool soloSafe = false;          // mix bus, master, cue bus (Spec 10)
    bool monoPanLaw = false;        // constant power -3 dB for mono tracks, balance otherwise

    std::vector<Region> regions;    // sorted by start
    std::vector<NoteEvent> notes;   // sorted by time
    std::optional<InsertInfo> instrument;
    std::vector<InsertInfo> inserts; // slot order
    std::vector<SendInfo> sends;
    std::vector<ClipFxInfo> clipFx; // Spec 17, sorted by start
    std::vector<AutoLaneInfo> automation; // Spec 18

    bool armed = false;
    Monitor monitor = Monitor::autoMode;
    int inputFirst = -1, inputChannels = 0; // physical input (0 = In 1), 1 or 2 channels

    /** A kit sound on its own mixer channel (row "output", format 9) plays through a "voice": an
        extra track the snapshot adds after the song's own, with its own copy of the kit's
        instrument (only that pad), only that row's notes, a unity strip and the row's bus as its
        output. voiceOf is the kit track's index; -1 on every ordinary track. Its id is
        "<kit track id>/<row id>", its instrument's "<instrument id>/<row id>". */
    int voiceOf = -1;
    juce::String voiceRow;
    /** Voices only: which of the kit's notes it takes. channel 1 = a hit row's pad note; channel
        2 to 16 = a chromatic pad, every note on that channel. */
    int voiceChannel = 0, voiceNote = -1;

    bool isBus() const { return type == TrackType::bus || type == TrackType::group || type == TrackType::master; }
    bool isVoice() const { return voiceOf >= 0; }
};

struct SessionSnapshot
{
    double sampleRate = 48000.0;
    double bpm = 140.0;
    int beatsPerBar = 4;
    juce::int64 samplesPerBeat = 0;     // rounded; the metronome uses the exact tempo map
    std::vector<FileRef> files;
    std::vector<TrackInfo> tracks;      // song order; the master is among them

    PlayMode playMode = PlayMode::song;
    bool loopEnabled = false;
    juce::int64 loopStart = 0, loopEnd = 0;   // samples
    /** Pattern mode: the loop every current pattern repeats inside (longest of them). */
    juce::int64 patternLoopLength = 0;
    juce::int64 contentEnd = 0;         // last sample any clip plays

    TempoMap tempo { 140.0, 48000.0 };
    /** Automation positions are ticks: tick = sample * ticksPerSample (one tempo, Spec 1). */
    double ticksPerSample = 140.0 * 960.0 / 60.0 / 48000.0;

    int indexOf (const juce::String& trackId) const;
};

/** What the snapshot needs that is not in the song file. */
struct SnapshotOptions
{
    /** Pattern mode plays each instrument track's current pattern (Spec 6). Tracks not listed use
        their first pattern. */
    std::map<juce::String, juce::String> currentPatterns;
    /** Comp boundaries crossfade, equal power (Spec 8 default: 10 ms). A segment's own `fade`
        (format 2, X2 handles) wins over this. */
    double compCrossfadeMs = 10.0;
    /** Export (Spec 12): "Mix only" leaves out the master's own inserts. */
    bool masterInserts = true;
    /** Export (Spec 12): renders straight through, whatever the song's loop says. */
    bool ignoreLoop = false;
    /** Listen (Spec 8): vocal track id -> the take it plays whole instead of its comp. */
    std::map<juce::String, juce::String> listenTakes;
    /** Inline tuning (Spec 14): the processor an audio clip plays through, or null to play it as it
        is (no edits, analysis not ready yet). Called on the message thread for every audio clip
        with pitch edits. */
    std::function<std::shared_ptr<const ClipProcessor> (const Clip&, const AudioFile&, const FileRef&)> clipProcessor;
};

/** Message thread. Reads the song; never changes it. */
SessionSnapshot makeSnapshot (const Song& song, const juce::File& songFolder, const SnapshotOptions& = {});

/** "in1" -> (0, 1); "in1+2" -> (0, 2); anything else -> (-1, 0). */
std::pair<int, int> parseInput (const juce::String&);
/** "out1+2" -> (0, 2); "out3" -> (2, 1). */
std::pair<int, int> parseOutput (const juce::String&);
/** Talent Show pad name to its MIDI note on channel 1: A1 = 36 ... D16 = 99 (Spec 7). -1 if not a pad. */
int padNote (const juce::String& pad);

/** Gain of a fade at position x in [0, 1] going up (fade in). Fade out uses 1 - x. */
float fadeGain (float x, float curve) noexcept;
} // namespace campus::engine
