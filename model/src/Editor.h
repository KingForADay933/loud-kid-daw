// LKA Campus session model: every edit as an undoable command (Spec 1, "Commands and undo"). AGPLv3.
//
// Each public method is one undo step (or joins the open gesture). Methods that can be refused
// return a juce::Result or an empty id; a refused command changes nothing.
#pragma once
#include <optional>
#include "SongDocument.h"
#include <map>

namespace campus
{
/** One range of a recorded file that becomes one take (loop recording makes several). */
struct TakeRange
{
    juce::int64 start = 0;   // timeline position, samples
    juce::int64 offset = 0;  // into the file, samples
    juce::int64 length = 0;
};

/** A finished recording file, as the take writer (Spec 4) reports it. */
struct RecordedFile
{
    juce::String file;       // relative to the song folder, e.g. "Audio/Lead Vox P012 T1.wav"
    juce::String hash;
    int channels = 1;
    juce::int64 length = 0;  // samples
};

/** One pattern note as plain values (Spec 6 / Spec 13), for editing several at once. */
struct NoteData
{
    juce::String row;
    juce::int64 tick = 0;
    juce::int64 length = ticksPerQuarter / 4;
    int velocity = 100;
    int note = -1;          // note rows only; -1 = the row's root
    bool slide = false;
    int rollTicks = 0;      // step-grid roll (format 8): 0 = none; see Note::getRollTicks
    int rollVelocity = 0;   // -100..100
    int rollPitch = 0;      // semitones, note rows only
    bool muted = false;     // format 10: kept and drawn, never played (the piano roll's Mute tool)

    static NoteData from (const Note&);
    bool operator== (const NoteData& o) const
    {
        return row == o.row && tick == o.tick && length == o.length && velocity == o.velocity && note == o.note && slide == o.slide
            && rollTicks == o.rollTicks && rollVelocity == o.rollVelocity && rollPitch == o.rollPitch && muted == o.muted;
    }
};

/** Which third-party plug-in an insert or instrument holds (Spec 2 insert table, Spec 11). The
    class id is how Campus finds the plug-in again on any PC; the rest are readable hints shown
    when it is missing. */
struct PluginRef
{
    juce::String classId, name, vendor, version;
};

/** Everything the "Add vocal booth" panel decides (Spec 8). */
struct BoothOptions
{
    juce::String name;               // "Vocal 1"
    juce::String input = "in1";      // Spec 4 input names: "in1", "in1+2"
    bool withCueBus = false;         // only on interfaces with a second output pair
    bool directMonitoring = false;   // ticked: monitor Off instead of Auto
    bool arm = true;
    juce::var vstripParams;          // the preset's values by LoudKidCore id; void = defaults
    juce::String vstripPreset;       // shown in the mixer; empty = VStrip's default chain
    bool vstripOff = false;          // "Off": VStrip stays in place, bypassed
    bool vpitch = false;             // Spec 14: VPitch in slot 1, before VStrip, for live tuning (unticked by default)
    juce::String colour;             // empty = the next track colour
};

/** A track made by Render in place (Spec 21): what it copies from its source and what it
    silences there, so Unrender can put it all back. */
struct RenderTrackOptions
{
    juce::String sourceTrackId;
    juce::String name;                 // empty = "<Source> render"
    /** Clip only renders of pattern clips: the new track gets copies of the source's inserts
        and their automation, so it sounds as the source did. */
    bool copyInserts = false;
    /** Source clips muted (greyed); Unrender unmutes them. */
    juce::StringArray muteClips;
    /** The whole source track muted (and folded, by the window); Unrender unmutes it. */
    bool muteTrack = false;
    /** A Vocal source rendered over a range: its comp goes silent over [compFrom, compTo) and
        Unrender puts the segments back. Samples; empty = leave the comp alone. */
    juce::int64 compFrom = 0, compTo = 0;
};

class SongEditor
{
public:
    explicit SongEditor (SongDocument& d) : doc (d) {}

    // ---- Song ---------------------------------------------------------------------------
    juce::Result setTempo (double bpm);
    juce::Result setKey (const juce::String& root, const juce::String& scale);
    void setPatternLink (bool on);
    void setPlayMode (PlayMode);
    void setLoop (juce::int64 startTick, juce::int64 endTick, bool enabled);
    /** Punch markers (Spec 8): the flags in the ruler's lower half; ticks. Format 2. */
    void setPunch (juce::int64 startTick, juce::int64 endTick, bool enabled);
    juce::String addMarker (juce::int64 tick, const juce::String& name = {});
    void removeMarker (const juce::String& markerId);

    // ---- Tracks -------------------------------------------------------------------------
    /** Adds a track before the mix bus, with a strip routed to the mix bus and one send per FX
        bus (Spec 10). Instrument tracks get Talent Show; Vocal tracks get VStrip in slot 1.
        Master and the mix bus cannot be added; for buses pass the bus kind (plain or fx). */
    juce::String addTrack (TrackType type, const juce::String& name, BusKind busKind = BusKind::none);
    /** An FX bus with Campus's own effect on it (Spec 25): "Reverb" (InsertType::reverb, Vocal
        Plate) or "Delay" (InsertType::delay, Quarter Throw), both Wet only. Returns its id. */
    juce::String addEffectBus (const juce::String& effect);
    /** Refuses master and the mix bus. Removes sends to it, reroutes its inputs to the mix bus,
        and removes the patterns it owns (Spec 6, M2). */
    juce::Result deleteTrack (const juce::String& trackId);
    /** Copy with new ids for it and everything in it. Its patterns are copied too, since a pattern
        belongs to one track; audio-pool references stay shared. */
    juce::String duplicateTrack (const juce::String& trackId);
    /** Render in place (Spec 21): a new Audio track right under the source, with its colour,
        output, fader, pan, sends and their automation (a render never includes those, so the
        result sits in the mix at the same level). Silences the source as the options say.
        Returns the new track's id; it has one empty lane for the rendered clips. */
    juce::String addRenderTrack (const RenderTrackOptions&);
    /** "Unrender" on a render's track: deletes it and un-silences its source (clips, track or
        comp range), as one undo step. */
    juce::Result unrender (const juce::String& renderTrackId);
    void renameTrack (const juce::String& trackId, const juce::String& name);
    void setTrackColour (const juce::String& trackId, const juce::String& colour);
    void setMute (const juce::String& trackId, bool);
    void setSolo (const juce::String& trackId, bool);
    void setArmed (const juce::String& trackId, bool);
    void setMonitor (const juce::String& trackId, const juce::String& mode); // "auto", "on", "off"
    void setInput (const juce::String& trackId, const juce::String& input);
    /** Output to a bus, group or the master. Refuses a route that would make a loop. */
    juce::Result setOutput (const juce::String& trackId, const juce::String& targetTrackId);
    /** Ctrl+G: a Group track that the tracks fold under and feed (Spec 9, S3). */
    juce::String groupTracks (const juce::StringArray& trackIds, const juce::String& name);

    /** Reorders tracks (one undo step): the playlist and the mixer share this order. The tracks land
        before `targetId`, or after it and everything that travels with it. What travels with a
        track: a group's members, and a split kit's own channels while they still sit right after
        it. `group` empty optional = order only; a group's id = the tracks also join that group
        (and feed it, as Ctrl+G does); "" = they leave the group they are in (and feed what it
        fed). Groups never go inside groups, and nothing goes past the mix bus and master, which
        stay put. Returns false when nothing changed. */
    bool moveTracks (const juce::StringArray& trackIds, const juce::String& targetId, bool after,
                     std::optional<juce::String> group = std::nullopt);

    /** "Add vocal booth" (Spec 8): a Vocal track with VStrip, and a cue bus with pre-fader sends
        from every track when the interface has a second output pair. One undo step. */
    juce::String addVocalBooth (const juce::String& name, const juce::String& input,
                                bool withCueBus, bool directMonitoring);
    juce::String addVocalBooth (const BoothOptions&);

    // ---- Mixer --------------------------------------------------------------------------
    void setFader (const juce::String& trackId, double db);     // -inf to +6 dB
    void setPan (const juce::String& trackId, double pan);      // -1 to 1
    void setSendLevel (const juce::String& trackId, const juce::String& sendId, double db);
    void setSendPreFader (const juce::String& trackId, const juce::String& sendId, bool pre);
    /** A send made in the routing view (to a bus), or a sidechain-only send (to any strip but
        itself). Refuses loops. Normal sends start at -inf dB, sidechain sends at 0 dB. */
    juce::String addSend (const juce::String& trackId, const juce::String& targetTrackId, bool sidechainOnly);
    void removeSend (const juce::String& trackId, const juce::String& sendId);

    // Insert commands take an owner id (Spec 17): a track (its strip, slots 0 to 7), an audio
    // clip on an Audio track (clip FX, slots 0 to 3) or a Vocal track's comp FX range (0 to 3).

    /** Puts a new insert in a slot, replacing what was there. */
    juce::String setInsert (const juce::String& trackId, int slot, const juce::String& type);
    void removeInsert (const juce::String& trackId, int slot);
    void moveInsert (const juce::String& trackId, int fromSlot, int toSlot);
    void setInsertBypass (const juce::String& trackId, int slot, bool bypass);
    /** A built-in's parameter, by its LoudKidCore id. Merges inside a gesture. */
    void setInsertParam (const juce::String& trackId, int slot, const juce::String& paramId, double value);
    /** A VST3's own state bytes (Spec 2: saved to Plugins/<insert id>.vst3state). Not an undo step. */
    void setVst3State (const juce::String& insertId, const juce::MemoryBlock& state);
    /** Puts a VST3 effect in a slot (0 to 7), replacing what was there (Spec 11). */
    juce::String setInsertPlugin (const juce::String& trackId, int slot, const PluginRef&);
    /** An instrument track's instrument: Talent Show (empty ref) or a VST3 instrument (Spec 11).
        The rows and patterns stay; their notes go to the new instrument. Returns its id. */
    juce::String setInstrument (const juce::String& trackId, const PluginRef& vst3 = {});
    /** Swaps an Instrument track's instrument for a built-in one (InsertType::talentShow or
        InsertType::bass808). Returns the instrument's id. */
    juce::String setBuiltinInstrument (const juce::String& trackId, const juce::String& type);
    /** A built-in instrument's parameter (808's knobs). Merges inside a gesture. */
    void setInstrumentParam (const juce::String& trackId, const juce::String& paramId, double value);
    /** One undo step: a new Instrument track playing 808, with one "808" note row at C2. */
    juce::String add808Track (const juce::String& name);
    /** Export panel settings, saved with the song (Spec 12). Not an undo step. */
    void setExportSettings (const juce::var& settings);

    // ---- Automation (Spec 18) -------------------------------------------------------------
    //
    // Lanes belong to tracks (not patterns, Spec 18 Q38). Points are ticks; values are in the
    // parameter's own units, rounded by the caller (it knows the parameter's range).

    /** A lane for a parameter: "fader", "pan", "mute", "send:<id>", "bypass" + insert id, or an
        insert's parameter + its id. If the track already has that lane, returns its id. New lanes
        are in Read (Spec 18 Q32); `points` may hold the starting value (flat line). */
    juce::String addAutoLane (const juce::String& trackId, const juce::String& param, const juce::String& insertId = {},
                              const autom::Points& points = {});
    void removeAutoLane (const juce::String& laneId);
    /** Replaces a lane's points. Merges inside a gesture (a drag, a write pass). */
    void setAutoPoints (const juce::String& laneId, const autom::Points&, const juce::String& what = "Automation");
    void setAutoMode (const juce::String& laneId, autom::Mode);
    /** Every lane of a track (the mode chip on its mixer strip). */
    void setTrackAutoMode (const juce::String& trackId, autom::Mode);
    /** An automation clip on a lane (ticks, shape points from 0). Refused (empty id) where it would
        overlap another clip. */
    juce::String addAutoClip (const juce::String& laneId, juce::int64 start, juce::int64 length,
                              const autom::Points& shape, const juce::String& link = {});
    /** Make clip (Spec 18): the lane's points in [start, end) become a clip; the lane keeps its
        values at the edges. One undo step. Returns the clip id. */
    juce::String makeAutoClip (const juce::String& laneId, juce::int64 start, juce::int64 end);
    /** Moves or trims a clip; refused where it would overlap another. */
    void setAutoClipBounds (const juce::String& clipId, juce::int64 start, juce::int64 length);
    /** Copy (Ctrl+D, Shift-drag): linked when the pattern link toggle is on (Spec 1), else its
        own shape. Refused where it would overlap. */
    juce::String duplicateAutoClip (const juce::String& clipId, juce::int64 newStart);
    /** A clip's shape, and every clip linked to it. Merges inside a gesture. */
    void setAutoClipShape (const juce::String& clipId, const autom::Points&);
    /** Repeat as LFO on a clip and its linked copies. */
    void setAutoClipLfo (const juce::String& clipId, const autom::Lfo&);
    /** "Make unique": the clip leaves its link. */
    void makeAutoClipUnique (const juce::String& clipId);
    void removeAutoClip (const juce::String& clipId);
    /** Edit menu (Spec 18 Q35). Saved with the song; not an undo step. */
    void setAutomationFollowsEdits (bool);
    /** The transport bar's Automation switch (Suspend). Saved with the song; not an undo step. */
    void setAutomationSuspended (bool);

    // ---- Patterns and rows --------------------------------------------------------------
    static constexpr int newPatternBars = 4; // length of a new pattern (Spec 6)
    juce::String addPattern (const juce::String& trackId, const juce::String& name = {});
    /** New / Clone: a copy with a new id and the next numbered name. */
    juce::String clonePattern (const juce::String& patternId);
    void renamePattern (const juce::String& patternId, const juce::String& name);
    juce::Result setPatternBars (const juce::String& patternId, int bars); // 1 to 16
    /** x2: doubles the length and copies the notes into the new half. */
    juce::Result doublePattern (const juce::String& patternId);
    void deletePattern (const juce::String& patternId); // also removes its clips

    juce::String addRow (const juce::String& trackId, const juce::String& name, RowKind kind,
                         const juce::String& padTarget, int rootNote);
    /** Deletes a row and its notes in every pattern of the track. */
    void deleteRow (const juce::String& trackId, const juce::String& rowId);

    /** Turns a grid step on or off. On: a one-step note at the step's tick (note rows get the
        row's root). Off: removes every note of the row that starts inside the step (Spec 13). */
    void setStep (const juce::String& patternId, const juce::String& rowId, int step, bool on, int velocity = 100);
    void addNote (const juce::String& patternId, const juce::String& rowId, juce::int64 tick,
                  juce::int64 lengthTicks, int velocity, int note = -1, bool slide = false);
    void removeNote (const juce::String& patternId, int noteIndex);

    /** Step size: 120 (1/32), 160 (1/16 triplet), 240 (1/16) or 480 (1/8) ticks. */
    juce::Result setPatternStepTicks (const juce::String& patternId, juce::int64 stepTicks);
    /** 0 to 100 % (Spec 6). Merges inside a gesture. */
    void setPatternSwing (const juce::String& patternId, double percent);
    void renameRow (const juce::String& trackId, const juce::String& rowId, const juce::String& name);
    /** Mute and solo for a row inside the grid only (Spec 6); the mixer has its own. */
    void setRowMute (const juce::String& trackId, const juce::String& rowId, bool);
    void setRowSolo (const juce::String& trackId, const juce::String& rowId, bool);
    /** "Make this a note row" (Spec 13) and back. Notes on a new note row get the row's root;
        notes on a new hit row lose their pitch and slide. */
    void setRowKind (const juce::String& trackId, const juce::String& rowId, RowKind);
    /** Points a row at another Talent Show pad (a sound dropped on it, Spec 6). */
    void setRowTarget (const juce::String& trackId, const juce::String& rowId, const juce::String& pad, int rootNote);
    /** Format 9: plays a row's sound through its own mixer channel (a bus or group track) instead
        of the kit's strip; an empty target sends it back to the kit's strip. Refuses anything that
        is not a bus or group (master, the mix bus, a cue bus, an ordinary track). */
    juce::Result setRowOutput (const juce::String& trackId, const juce::String& rowId, const juce::String& busId);
    /** "Give every sound its own mixer channel" (FL's split-to-mixer): one plain bus per row that
        plays a Talent Show pad and has no channel yet, named after the row, placed right after the
        kit in track order and feeding wherever the kit feeds. One undo step. Returns how many
        channels were made (0 = nothing to split). With a row id: a new channel for that row
        only, even if it already has one ("New channel for this sound"). */
    int splitKitToChannels (const juce::String& trackId, const juce::String& rowId = {});
    /** Sends every row of the track back to the kit's own strip. The buses stay. One undo step. */
    void clearRowOutputs (const juce::String& trackId);
    /** True for a track a row may play through: a plain or FX bus, or a group. */
    static bool canTakeRowOutput (const Track&);
    /** One pad of a track's Talent Show (its `extra.pads` entry, Spec 7); a void var clears it. */
    void setInstrumentPad (const juce::String& trackId, const juce::String& pad, const juce::var& padEntry);

    /** Several notes at once, as one undo step (piano roll gestures, Spec 13). Notes are clamped
        into the pattern (no start before it, no end past it) and kept sorted by tick. Return the
        notes' indices afterwards, in the order given. */
    std::vector<int> addNotes (const juce::String& patternId, const std::vector<NoteData>&);
    std::vector<int> updateNotes (const juce::String& patternId, const std::vector<int>& indices, const std::vector<NoteData>&);
    void removeNotes (const juce::String& patternId, std::vector<int> indices);

    // ---- Clips --------------------------------------------------------------------------
    //
    // Take lanes (format 3) hold ordinary audio clips, so every clip command below works on a
    // take's clips too. The comp keeps up with them:
    //   - a clip that arrives on a take lane (dropped, pasted, duplicated, or moved in from
    //     another track or the track's own lane) wins its range in the comp, as a new pass does;
    //   - moving clips between a track's take lanes, or along one, carries the parts the comp
    //     was playing with them, so what you heard is still what you hear;
    //   - trimming a clip's edge outwards extends the comp with it when the comp played that edge.
    // An audio clip put on a Vocal track's own lane goes on a new take lane instead, and clips on
    // take lanes are always time-locked (Spec 1: recorded vocals never drift).

    /** Refuses a pattern that belongs to another track (Spec 6, M2). */
    juce::String addPatternClip (const juce::String& laneId, const juce::String& patternId, juce::int64 startTick);
    juce::String addAudioClip (const juce::String& laneId, const juce::String& audioId, juce::int64 start, LockMode);
    /** Copy follows the link toggle (Spec 1): off = the pattern is duplicated, on = shared. */
    juce::String duplicateClip (const juce::String& clipId, juce::int64 newStart);
    /** "Make unique": gives a linked clip its own copy of the pattern. */
    juce::String makeUnique (const juce::String& clipId);
    /** Moves a clip; a pattern clip cannot leave its track's lanes or go on a take lane.
        `newStart` is in the clip's own units (ticks when beat-locked, samples when time-locked). */
    juce::Result moveClip (const juce::String& clipId, juce::int64 newStart, const juce::String& newLaneId = {});
    struct ClipPlace { juce::String clipId; juce::int64 newStart = 0; juce::String newLaneId; };
    /** Several moves as one step; the comp follows all of them together. */
    juce::Result moveClips (const std::vector<ClipPlace>&);
    void setClipBounds (const juce::String& clipId, juce::int64 start, juce::int64 length, juce::int64 offset);
    void setClipLock (const juce::String& clipId, LockMode);
    void setClipGain (const juce::String& clipId, double db);
    void setClipMuted (const juce::String& clipId, bool);
    /** Inline tuning (Spec 14): replaces the clip's pitch edits (void or an object without notes
        removes them). Merges inside a gesture, so a note drag is one undo step. */
    void setClipPitch (const juce::String& clipId, const juce::var& pitch, const juce::String& what = "Tune");
    void setFade (const juce::String& clipId, bool fadeIn, juce::int64 lengthSamples, double curve, bool manual = true);
    /** Clip gain line (Spec 17): replaces the clip's points ([file sample, dB(, curve)]; void or
        empty removes the line). Points are rounded to 0.1 dB and kept in -144 .. +36 dB. Merges
        inside a gesture. */
    void setClipGainLine (const juce::String& clipId, const juce::var& points);
    /** "Clear clip gain": 0 dB and no line on every clip given, one undo step. */
    void clearClipGain (const juce::StringArray& clipIds);
    /** "Cut tail at clip end" on a clip or comp FX range (Spec 17). */
    void setCutTail (const juce::String& ownerId, bool cut);
    /** A comp FX range on a Vocal track (Spec 17), samples. A range that overlaps an existing one
        is not made: that one's id is returned instead. Add its FX with setInsert. */
    juce::String addFxRange (const juce::String& trackId, juce::int64 start, juce::int64 length);
    /** Refused if it would overlap another range. */
    void setFxRangeBounds (const juce::String& rangeId, juce::int64 start, juce::int64 length);
    void removeFxRange (const juce::String& rangeId);
    /** Every clip FX off the clip. */
    void removeClipFx (const juce::String& clipId);
    void deleteClip (const juce::String& clipId);
    /** Render in place and Consolidate (Spec 21): the clip now plays this rendered file from its
        start, at `length` samples, with everything the file already holds taken off the clip
        (gain, gain line, fades, pitch edits, clip FX). Same id, place and lock mode. */
    juce::Result replaceClipAudio (const juce::String& clipId, const juce::String& audioId, juce::int64 length);

    // ---- Audio pool, takes and comps ----------------------------------------------------
    juce::String addAudioFile (const RecordedFile&);
    /** Points a pool entry at a new file (for example a copy converted to the song's rate), with
        its hash, channels and length. Clips that use the entry keep their samples. False if the
        entry is not there or the song is read-only. */
    bool relinkAudioFile (const juce::String& audioId, const RecordedFile&);
    /** Next pass id for one press of record, shared by every armed track (Spec 1). The pass
        counter only goes up, so file names are never reused. */
    juce::String allocatePass (int* passNumber = nullptr);
    /** One finished pass on one track: the audio file, its take(s) and the comp update, as one
        undo step. Each range becomes a take; the last range wins its range in the comp (new pass
        rule; loop recording's last cycle wins). Returns the take ids. */
    juce::StringArray recordPass (const juce::String& trackId, const RecordedFile&,
                                  const std::vector<TakeRange>&, const juce::String& passId);
    /** A swipe: `takeId` plays over the range (empty takeId = silence). */
    void swipeComp (const juce::String& trackId, juce::int64 start, juce::int64 length, const juce::String& takeId);
    /** Drags the cut between comp segments `index - 1` and `index` (Spec 8). Each side keeps at
        least 5 ms. Merges inside a gesture. */
    void moveCompBoundary (const juce::String& trackId, int index, juce::int64 position);
    /** The crossfade at the start of comp segment `index`, 0 to 1 s; -1 = default (X2). */
    void setCompFade (const juce::String& trackId, int index, juce::int64 lengthSamples);
    /** Empty name = back to the default "T<n>". */
    void renameTake (const juce::String& takeId, const juce::String& name);
    void rateTake (const juce::String& takeId, int rating); // 0 = unrated, 1 to 5
    /** Spec 19: recolours the take's pass on every track that has it (and drops any lane's own
        colour in that pass). `thisLaneOnly` (Alt while picking) gives just this lane its own colour.
        A lane that was not recorded has no pass, so it is always recoloured on its own. */
    void setTakeColour (const juce::String& takeId, const juce::String& colour, bool thisLaneOnly = false);
    /** Removes the take; its comp ranges become silence. The audio file is never touched. */
    void deleteTake (const juce::String& takeId);
    /** An empty take lane on a Vocal track (newest, so it shows on top). Returns its id. */
    juce::String addTake (const juce::String& trackId);
    /** The lane a new clip on `laneId` really goes on: a Vocal track's own lane gives a new take
        lane (made now, inside the open command); anything else is returned as it is. */
    juce::String laneForNewAudioClip (const juce::String& laneId);
    /** Makes the clip's take lane win the clip's range in the comp (no-op off take lanes). */
    void compClipIn (const juce::String& clipId);
    /** Replaces a vocal track's whole comp (insert and delete time use it). */
    void setComp (const juce::String& trackId, const std::vector<CompSegment>&);

private:
    Song song() const { return doc.getSong(); }
    bool canEdit() const { return ! doc.isReadOnly(); }
    juce::ValueTree list (juce::ValueTree parent, const juce::Identifier& key, juce::UndoManager*);
    juce::ValueTree newStrip (const juce::ValueTree& forTrack, juce::UndoManager*);
    juce::ValueTree newInsert (const juce::String& type, int slot);
    void addFxSendsTo (juce::ValueTree track, juce::UndoManager*);
    void addSendToEveryStrip (const juce::ValueTree& bus, juce::UndoManager*);
    juce::String insertTrack (juce::ValueTree track, juce::UndoManager*);
    bool wouldLoop (const juce::String& fromTrackId, const juce::String& toTrackId) const;
    juce::ValueTree trackOf (const juce::ValueTree& node) const;
    juce::String nextPatternName (const juce::String& base) const;
    juce::String nextColour() const;
    juce::ValueTree copyPattern (const juce::ValueTree& pattern, const juce::String& newTrackId, juce::UndoManager*);
    void writeComp (juce::ValueTree track, const std::vector<CompSegment>&, juce::UndoManager*);
    juce::ValueTree newTakeLane (juce::ValueTree track, juce::UndoManager*);
    /** The song's entry for a pass, made (next number, next colour) if it has none yet (Spec 19). */
    juce::ValueTree ensurePass (const juce::String& passId, juce::UndoManager*);
    /** Where the comp plays this take inside [start, end), in samples. */
    std::vector<std::pair<juce::int64, juce::int64>> heardRanges (const juce::ValueTree& take, juce::int64 start, juce::int64 end) const;
    void toTimeLock (juce::ValueTree clip, juce::UndoManager*);
    juce::ValueTree findInsert (const juce::String& trackId, int slot) const;
    /** Removes the lanes that automate an insert (or, with a param, that one strip control). */
    void dropAutomation (juce::ValueTree track, const juce::String& insertId, const juce::String& param, juce::UndoManager*);
    juce::ValueTree autoClipsAround (const juce::String& clipId, juce::ValueTree& clip) const;
    bool autoClipFits (const juce::ValueTree& clips, juce::int64 start, juce::int64 length, const juce::ValueTree& except) const;
    juce::ValueTree findRow (const juce::String& trackId, const juce::String& rowId) const;
    void writeNote (juce::ValueTree note, const NoteData&, const Pattern&, juce::UndoManager*);
    std::vector<int> sortNotes (juce::ValueTree notes, const std::vector<juce::ValueTree>& follow, juce::UndoManager*);

    SongDocument& doc;
};

/** True when routing `from` into `to` (output, send or sidechain) would make a loop: `to`
    already feeds `from`, directly or through other strips, or they are the same strip. */
bool routeWouldLoop (const Song&, const juce::String& fromTrackId, const juce::String& toTrackId);

/** Gives a copy of a subtree new ids for every object in it, and points references inside the
    copy at the new ids. References to things outside the copy (pool items) stay as they were. */
juce::ValueTree copyWithNewIds (const juce::ValueTree& source, std::map<juce::String, juce::String>* idMap = nullptr);
} // namespace campus
