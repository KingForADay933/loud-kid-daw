// LKA Campus session model: typed read access to the song tree (Spec 1). AGPLv3.
//
// Each class wraps one ValueTree node, so code outside the model never handles raw property
// names. They are read-only views: every change goes through SongEditor (Editor.h), which
// makes it an undoable command.
#pragma once
#include "Automation.h"
#include "Comp.h"
#include "Schema.h"
#include "TempoMap.h"

namespace campus
{
enum class TrackType { audio, vocal, instrument, bus, group, master };
enum class BusKind   { none, plain, fx, cue, mix };
enum class LockMode  { beat, time };
enum class ClipKind  { audio, pattern };
enum class RowKind   { hit, note };
enum class PlayMode  { pattern, song };

juce::String toString (TrackType);
juce::String toString (BusKind);
juce::String toString (LockMode);
juce::String toString (ClipKind);
juce::String toString (RowKind);
juce::String toString (PlayMode);
TrackType trackTypeFrom (const juce::String&);
BusKind   busKindFrom (const juce::String&);
LockMode  lockModeFrom (const juce::String&);
ClipKind  clipKindFrom (const juce::String&);
RowKind   rowKindFrom (const juce::String&);
PlayMode  playModeFrom (const juce::String&);

/** Loud Kid Sunset accents, in the order takes are coloured (Spec 8). */
namespace Colours
{
    inline const juce::StringArray accents { "#FFD23F", "#FF4F9A", "#9B6BFF", "#FF8A3D" };
}

/** Insert type names for the built-ins (Spec 2: "lka.<product>"). */
namespace InsertType
{
    inline constexpr const char* vstrip     = "lka.vstrip";
    inline constexpr const char* assembly   = "lka.assembly";
    inline constexpr const char* honorRoll  = "lka.honorroll";
    inline constexpr const char* talentShow = "lka.talentshow";
    /** VPitch, the live tuner (Spec 14: a built-in insert from Phase 2; not in the default chain). */
    inline constexpr const char* vpitch     = "lka.vpitch";
    /** Campus's own sidechain compressor (Spec 10 sidechain; no LKA plug-in has a sidechain input). */
    inline constexpr const char* duck       = "lka.duck";
    /** Reverb and Delay (Spec 25), LoudKidCore's modules as effects of their own. */
    inline constexpr const char* reverb     = "lka.reverb";
    inline constexpr const char* delay      = "lka.delay";
    /** 808, Campus's gliding sub-bass generator (an instrument, like Talent Show). */
    inline constexpr const char* bass808    = "lka.808";
    inline constexpr const char* vst3       = "vst3";
}

/** Step-grid roll rates (format 8), in ticks: 1/16, 1/16 triplet, 1/32, 1/32 triplet, 1/64 and
    1/64 triplet. */
inline constexpr int rollRates[] = { 240, 160, 120, 80, 60, 40 };
/** The rate itself if it is one of rollRates, else 0 (no roll). */
inline int rollTicksAllowed (int ticks)
{
    for (int r : rollRates) if (r == ticks) return r;
    return 0;
}

inline constexpr int insertSlotsPerStrip = 8; // Spec 10
inline constexpr int clipFxSlots = 4;          // Spec 17: per audio clip or comp FX range

struct Node
{
    juce::ValueTree state;
    Node() = default;
    explicit Node (juce::ValueTree t) : state (std::move (t)) {}
    bool isValid() const { return state.isValid(); }
    juce::String getId() const { return state[P::id].toString(); }
    juce::String getName() const { return state[P::name].toString(); }
    juce::String getColour() const { return state[P::color].toString(); }
    bool operator== (const Node& o) const { return state == o.state; }
};

struct AudioFile : Node
{
    using Node::Node;
    juce::String getFile() const { return state[P::file]; }          // relative to the song folder
    juce::String getHash() const { return state[P::hash]; }
    int getChannels() const { return state[P::channels]; }
    juce::int64 getLength() const { return state[P::length]; }       // samples
    bool isMissing() const { return state[P::missing]; }
};

struct Note : Node
{
    using Node::Node;
    juce::String getRow() const { return state[P::row]; }
    juce::int64 getTick() const { return state[P::tick]; }
    juce::int64 getLengthTicks() const { return state[P::lengthTicks]; }
    int getVelocity() const { return state[P::velocity]; }
    bool hasNote() const { return state.hasProperty (P::note); }
    int getNote() const { return state[P::note]; }
    bool getSlide() const { return state[P::slide]; }
    /** Step-grid roll (format 8): the note repeats every rollTicks over its length (0 = no
        roll). rollVelocity -100..100: below 0 the hits fade out to (100 + v) % of the note's
        velocity, above 0 they fade in from (100 - v) %. rollPitch: semitones the last hit ends
        up at (note rows only). */
    int getRollTicks() const { return state[P::rollTicks]; }
    int getRollVelocity() const { return state[P::rollVelocity]; }
    int getRollPitch() const { return state[P::rollPitch]; }
    /** Muted (format 10, the piano roll's Mute tool): kept and drawn, never played. */
    bool isMuted() const { return state[P::muted]; }
};

struct Pattern : Node
{
    using Node::Node;
    juce::String getTrackId() const { return state[P::track]; }
    juce::int64 getLengthTicks() const { return state[P::lengthTicks]; }
    juce::int64 getStepTicks() const { return state[P::stepTicks]; }
    double getSwing() const { return state[P::swing]; }
    std::vector<Note> getNotes() const;
};

struct Row : Node
{
    using Node::Node;
    RowKind getKind() const { return rowKindFrom (state[P::kind]); }
    juce::String getTarget() const { return state[P::target]; }      // Talent Show pad name, e.g. "A1"
    int getRoot() const { return state[P::root]; }                   // MIDI note
    /** Format 9: the mixer channel (a bus or group track's id) this row's sound plays through
        instead of its track's own strip. Empty = the track's strip (the kit's channel). */
    juce::String getOutput() const { return state[P::output].toString(); }
};

struct Fade : Node
{
    using Node::Node;
    juce::int64 getLength() const { return state[P::length]; }
    double getCurve() const { return state[P::curve]; }
    double getCrossover() const { return state[P::crossover]; }
    bool isManual() const { return state[P::manual]; }
};

struct Clip : Node
{
    using Node::Node;
    ClipKind getKind() const { return clipKindFrom (state[P::kind]); }
    LockMode getLock() const { return lockModeFrom (state[P::lock]); }
    /** Ticks when beat-locked, samples when time-locked. */
    juce::int64 getStart() const { return state[P::start]; }
    /** Audio clips: samples. Pattern clips: ticks. */
    juce::int64 getLength() const { return state[P::length]; }
    juce::int64 getOffset() const { return state[P::offset]; }
    /** An audio-pool id or a pattern id. */
    juce::String getSource() const { return state[P::source]; }
    double getGainDb() const { return state[P::gain]; }
    bool isMuted() const { return state[P::muted]; }
    Fade getFadeIn() const { return Fade (state.getChildWithName (NodeType::FadeIn)); }
    Fade getFadeOut() const { return Fade (state.getChildWithName (NodeType::FadeOut)); }
    /** Inline tuning edits (Spec 14; format 4): { voiceRange, notes: [...] }, or void when the clip
        has none. Positions inside are samples of the clip's audio file, so the edits follow the
        audio wherever the clip goes (a take lane, the comp, a copy). Read it through
        campus::pitch::PitchEdits (app/src/pitch). */
    juce::var getPitch() const { return state[P::pitch]; }
    bool hasPitch() const { return state.hasProperty (P::pitch) && ! state[P::pitch].isVoid(); }
    /** Clip gain line (Spec 17; format 5): [file sample, dB(, curve)] points, or void. Read it
        through campus::gain (GainLine.h). */
    juce::var getGainLine() const { return state[P::gainLine]; }
    bool hasGainLine() const { auto* a = state[P::gainLine].getArray(); return a != nullptr && ! a->isEmpty(); }
    /** Clip FX (Spec 17): audio clips on Audio tracks. See insertsOf(). */
    bool hasClipFx() const { return state.getChildWithName (P::clipFx).getNumChildren() > 0; }
    /** "Cut tail at clip end" (Spec 17; off by default). */
    bool cutsTail() const { return state[P::cutTail]; }
    /** Start in samples, whatever the lock mode. */
    juce::int64 getStartSamples (const TempoMap&) const;
};

struct Lane : Node
{
    using Node::Node;
    std::vector<Clip> getClips() const;
};

/** A take lane (Spec 8; format 3): one recorded pass, or anything the user moved there. It holds
    ordinary audio clips, so a take's audio moves, trims, splits, fades and copies like any clip;
    the comp chooses which take lane plays over each range of time. */
/** One recording pass (Spec 19; format 7): every take recorded by one press of record (or one
    Capture) shares it, on every track, so they share a colour and a number ("P4"). */
struct Pass : Node
{
    using Node::Node;
    int getNumber() const { return state[P::number]; }
};

struct Take : Node
{
    using Node::Node;
    juce::String getPassId() const { return state[P::pass]; }
    /** The take's own colour if it was recoloured on its own (Alt), else its pass's colour
        (Spec 19), else empty. */
    juce::String getColour() const;
    /** True when the take keeps its own colour instead of its pass's. */
    bool hasOwnColour() const { return state[P::color].toString().isNotEmpty(); }
    /** Its pass (Spec 19), or invalid for a lane that was not recorded. */
    Pass getPass() const;
    int getRating() const { return state[P::rating]; }              // 0 = unrated, 1 to 5
    std::vector<Clip> getClips() const;
    /** Where the lane has audio: the first clip's start to the last clip's end, in samples (an
        empty lane gives 0, 0). Clips on take lanes are time-locked. */
    juce::int64 getStart() const;
    juce::int64 getEnd() const;
    juce::int64 getLength() const { return getEnd() - getStart(); }
    /** True when unmuted audio clips on this lane cover every sample of [start, end). */
    bool covers (juce::int64 start, juce::int64 end) const;
    /** The audio clip that plays at `position` (the last one, where clips overlap), or invalid. */
    Clip clipAt (juce::int64 position) const;
    /** The recorded file and offset of the lane's first clip (a fresh take has exactly one). */
    juce::String getAudioId() const;
    juce::int64 getOffset() const;
};

struct Insert : Node
{
    using Node::Node;
    juce::String getType() const { return state[P::type]; }
    bool isBuiltIn() const { return getType().startsWith ("lka."); }
    int getSlot() const { return state[P::slot]; }
    bool isBypassed() const { return state[P::bypass]; }
    int getStateVersion() const { return state[P::stateVersion]; }
    /** LoudKidCore parameter id -> value, for built-ins. */
    juce::var getParams() const { return state[P::params]; }
    juce::var getExtra() const { return state[P::extra]; }
    /** VST3 (Spec 11): the plug-in's class id and its readable name and vendor. */
    juce::String getClassId() const { return state[P::classId]; }
    juce::String getPluginName() const { return state[P::name]; }
    juce::String getVendor() const { return state[P::vendor]; }
};

/** Clip FX on a stretch of a Vocal track's comp lane (Spec 17; format 5). Effects follow the
    timeline: whichever take the comp plays there goes through them. Samples. */
struct FxRange : Node
{
    using Node::Node;
    juce::int64 getStart() const { return state[P::start]; }
    juce::int64 getLength() const { return state[P::length]; }
    juce::int64 getEnd() const { return getStart() + getLength(); }
    bool cutsTail() const { return state[P::cutTail]; }
};

/** Who holds inserts (Spec 17): a track (its strip's 8 slots), an audio clip or a comp FX range
    (4 clip FX slots each). Insert commands in SongEditor take any of their ids. */
bool isInsertOwner (const juce::ValueTree&);
/** The owner's list of inserts (may be absent). */
juce::ValueTree insertListOf (const juce::ValueTree& owner);
/** 8 for a track, 4 for a clip or FX range, 0 for anything else. */
int insertSlotsOf (const juce::ValueTree& owner);
std::vector<Insert> insertsOf (const juce::ValueTree& owner);
Insert insertInSlot (const juce::ValueTree& owner, int slot);
/** The owner of an insert node (track, clip or FX range), or invalid. */
juce::ValueTree ownerOfInsert (const juce::ValueTree& insert);

/** An automation clip (Spec 18; format 6): a reusable shape on an automation lane. Ticks. */
struct AutoClip : Node
{
    using Node::Node;
    juce::int64 getStart() const { return state[P::start]; }
    juce::int64 getLength() const { return state[P::length]; }
    juce::int64 getEnd() const { return getStart() + getLength(); }
    /** Shared by linked copies (pattern link toggle, Spec 1); empty = independent. */
    juce::String getLink() const { return state[P::link]; }
    autom::Points getPoints() const { return autom::pointsFrom (state[P::points]); }
    autom::Lfo getLfo() const { return autom::lfoFrom (state[P::lfo]); }
};

/** One automation lane of a track (Spec 18; format 6). */
struct AutoLane : Node
{
    using Node::Node;
    /** "fader", "pan", "mute", "send:<send id>", "bypass" (with an insert), or an insert's own
        parameter id (with the insert's id). */
    juce::String getParam() const { return state[P::param]; }
    /** The insert or instrument the parameter belongs to; empty for strip controls. */
    juce::String getInsertId() const { return state[P::insert]; }
    autom::Mode getMode() const { return autom::modeFrom (state[P::mode]); }
    autom::Points getPoints() const { return autom::pointsFrom (state[P::points]); }
    std::vector<AutoClip> getClips() const;   // sorted by start
    bool hasData() const { return state.hasProperty (P::points) || state.getChildWithName (P::clips).getNumChildren() > 0; }
    /** Points, clips and range together, for playback and drawing. */
    autom::Lane read (const autom::Range&) const;
};

struct Send : Node
{
    using Node::Node;
    juce::String getTarget() const { return state[P::target]; }
    double getLevelDb() const { return state[P::level]; }
    bool isPreFader() const { return state[P::preFader]; }
    bool isSidechainOnly() const { return state[P::sidechainOnly]; }
};

struct Strip : Node
{
    using Node::Node;
    double getFaderDb() const { return state[P::fader]; }
    double getPan() const { return state[P::pan]; }
    std::vector<Insert> getInserts() const;
    Insert getInsertInSlot (int slot) const;
    std::vector<Send> getSends() const;
};

struct Track : Node
{
    using Node::Node;
    TrackType getType() const { return trackTypeFrom (state[P::type]); }
    BusKind getBusKind() const { return busKindFrom (state[P::busKind]); }
    juce::String getGroupId() const { return state[P::group].toString(); }
    juce::String getOutput() const { return state[P::output].toString(); }
    bool isMuted() const { return state[P::mute]; }
    bool isSoloed() const { return state[P::solo]; }
    bool isArmed() const { return state[P::armed]; }
    Insert getInstrument() const { return Insert (state.getChildWithName (NodeType::Instrument)); }
    std::vector<Row> getRows() const;
    std::vector<Lane> getLanes() const;
    std::vector<Take> getTakes() const;
    /** Every container of clips on the track: its lanes, then its take lanes (vocal tracks). */
    std::vector<Lane> getClipLanes() const;
    std::vector<CompSegment> getComp() const;
    /** Vocal tracks: comp ranges with clip FX (Spec 17), sorted by start. */
    std::vector<FxRange> getFxRanges() const;
    Strip getStrip() const { return Strip (state.getChildWithName (NodeType::Strip)); }
    /** Automation lanes (Spec 18), in the order they show. */
    std::vector<AutoLane> getAutomation() const;
    AutoLane findAutoLane (const juce::String& param, const juce::String& insertId = {}) const;
    bool isBus() const { auto t = getType(); return t == TrackType::bus || t == TrackType::group || t == TrackType::master; }
    /** Spec 21: a track made by Render in place remembers its source here, for Unrender:
        { track, clips: [muted source clip ids], trackMuted, range: [start, end], comp: [[start,
        length, take(, fade)]...] } (samples). Void on every other track. */
    juce::var getRenderedFrom() const { return state[P::renderedFrom]; }
    bool isRender() const { return getRenderedFrom().isObject(); }
};

struct Song : Node
{
    using Node::Node;
    int getSampleRate() const { return state[P::sampleRate]; }
    double getBpm() const;
    juce::String getKeyRoot() const;
    juce::String getKeyScale() const;
    bool isPatternLinkOn() const { return state[P::patternLink]; }
    PlayMode getPlayMode() const { return playModeFrom (state[P::playMode]); }
    TempoMap getTempoMap() const { return TempoMap::fromSong (state); }
    /** Edit menu "Automation follows edits" (Spec 18): on unless the song turned it off. */
    bool automationFollowsEdits() const { return state.getProperty (P::automationFollowsEdits, true); }
    /** The transport bar's Automation switch off: every lane is ignored (Pro Tools' Suspend). */
    bool isAutomationSuspended() const { return state[P::automationSuspended]; }

    std::vector<Track> getTracks() const;
    std::vector<Pattern> getPatterns() const;
    std::vector<AudioFile> getAudioFiles() const;
    Track getMixBus() const;
    Track getMaster() const;
    std::vector<Track> getFxBuses() const;

    Track findTrack (const juce::String& id) const;
    Pattern findPattern (const juce::String& id) const;
    AudioFile findAudioFile (const juce::String& id) const;
    /** Recording passes that made takes, in the order they were recorded (Spec 19). */
    std::vector<Pass> getPasses() const;
    Pass findPass (const juce::String& id) const;
    /** Any object with this id anywhere in the song, or an invalid tree. */
    juce::ValueTree findById (const juce::String& id) const;
};

/** True for a node that holds clips: a track lane, or a vocal track's take lane (format 3). */
bool isClipLane (const juce::ValueTree&);

/** Every child of a list container, or an empty list when the container is absent. */
std::vector<juce::ValueTree> listItems (const juce::ValueTree& parent, const juce::Identifier& listKey);
} // namespace campus
