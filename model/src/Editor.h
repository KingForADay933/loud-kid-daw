// LKA Campus session model: every edit as an undoable command (Spec 1, "Commands and undo"). AGPLv3.
//
// Each public method is one undo step (or joins the open gesture). Methods that can be refused
// return a juce::Result or an empty id; a refused command changes nothing.
#pragma once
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
    juce::String addMarker (juce::int64 tick, const juce::String& name = {});
    void removeMarker (const juce::String& markerId);

    // ---- Tracks -------------------------------------------------------------------------
    /** Adds a track before the mix bus, with a strip routed to the mix bus and one send per FX
        bus (Spec 10). Instrument tracks get Talent Show; Vocal tracks get VStrip in slot 1.
        Master and the mix bus cannot be added; for buses pass the bus kind (plain or fx). */
    juce::String addTrack (TrackType type, const juce::String& name, BusKind busKind = BusKind::none);
    /** Refuses master and the mix bus. Removes sends to it, reroutes its inputs to the mix bus,
        and removes the patterns it owns (Spec 6, M2). */
    juce::Result deleteTrack (const juce::String& trackId);
    /** Copy with new ids for it and everything in it. Its patterns are copied too, since a pattern
        belongs to one track; audio-pool references stay shared. */
    juce::String duplicateTrack (const juce::String& trackId);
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

    /** "Add vocal booth" (Spec 8): a Vocal track with VStrip, and a cue bus with pre-fader sends
        from every track when the interface has a second output pair. One undo step. */
    juce::String addVocalBooth (const juce::String& name, const juce::String& input,
                                bool withCueBus, bool directMonitoring);

    // ---- Mixer --------------------------------------------------------------------------
    void setFader (const juce::String& trackId, double db);     // -inf to +6 dB
    void setPan (const juce::String& trackId, double pan);      // -1 to 1
    void setSendLevel (const juce::String& trackId, const juce::String& sendId, double db);
    void setSendPreFader (const juce::String& trackId, const juce::String& sendId, bool pre);
    /** A send made in the routing view (to a bus), or a sidechain-only send (to any strip but
        itself). Refuses loops. Normal sends start at -inf dB, sidechain sends at 0 dB. */
    juce::String addSend (const juce::String& trackId, const juce::String& targetTrackId, bool sidechainOnly);
    void removeSend (const juce::String& trackId, const juce::String& sendId);

    /** Puts a new insert in a slot (0 to 7), replacing what was there. */
    juce::String setInsert (const juce::String& trackId, int slot, const juce::String& type);
    void removeInsert (const juce::String& trackId, int slot);
    void moveInsert (const juce::String& trackId, int fromSlot, int toSlot);
    void setInsertBypass (const juce::String& trackId, int slot, bool bypass);
    /** A built-in's parameter, by its LoudKidCore id. Merges inside a gesture. */
    void setInsertParam (const juce::String& trackId, int slot, const juce::String& paramId, double value);
    /** A VST3's own state bytes (Spec 2: saved to Plugins/<insert id>.vst3state). Not an undo step. */
    void setVst3State (const juce::String& insertId, const juce::MemoryBlock& state);

    // ---- Patterns and rows --------------------------------------------------------------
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

    /** Turns a grid step on or off: a one-step note at the step's tick. Note rows get the row's root. */
    void setStep (const juce::String& patternId, const juce::String& rowId, int step, bool on, int velocity = 100);
    void addNote (const juce::String& patternId, const juce::String& rowId, juce::int64 tick,
                  juce::int64 lengthTicks, int velocity, int note = -1, bool slide = false);
    void removeNote (const juce::String& patternId, int noteIndex);

    // ---- Clips --------------------------------------------------------------------------
    /** Refuses a pattern that belongs to another track (Spec 6, M2). */
    juce::String addPatternClip (const juce::String& laneId, const juce::String& patternId, juce::int64 startTick);
    juce::String addAudioClip (const juce::String& laneId, const juce::String& audioId, juce::int64 start, LockMode);
    /** Copy follows the link toggle (Spec 1): off = the pattern is duplicated, on = shared. */
    juce::String duplicateClip (const juce::String& clipId, juce::int64 newStart);
    /** "Make unique": gives a linked clip its own copy of the pattern. */
    juce::String makeUnique (const juce::String& clipId);
    /** Moves a clip; a pattern clip cannot leave its track's lanes. */
    juce::Result moveClip (const juce::String& clipId, juce::int64 newStart, const juce::String& newLaneId = {});
    void setClipBounds (const juce::String& clipId, juce::int64 start, juce::int64 length, juce::int64 offset);
    void setClipLock (const juce::String& clipId, LockMode);
    void setClipGain (const juce::String& clipId, double db);
    void setClipMuted (const juce::String& clipId, bool);
    void setFade (const juce::String& clipId, bool fadeIn, juce::int64 lengthSamples, double curve, bool manual = true);
    void deleteClip (const juce::String& clipId);

    // ---- Audio pool, takes and comps ----------------------------------------------------
    juce::String addAudioFile (const RecordedFile&);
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
    void rateTake (const juce::String& takeId, int rating); // 0 = unrated, 1 to 5
    void setTakeColour (const juce::String& takeId, const juce::String& colour);
    /** Removes the take; its comp ranges become silence. The audio file is never touched. */
    void deleteTake (const juce::String& takeId);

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
    juce::ValueTree findInsert (const juce::String& trackId, int slot) const;

    SongDocument& doc;
};

/** True when routing `from` into `to` (output, send or sidechain) would make a loop: `to`
    already feeds `from`, directly or through other strips, or they are the same strip. */
bool routeWouldLoop (const Song&, const juce::String& fromTrackId, const juce::String& toTrackId);

/** Gives a copy of a subtree new ids for every object in it, and points references inside the
    copy at the new ids. References to things outside the copy (pool items) stay as they were. */
juce::ValueTree copyWithNewIds (const juce::ValueTree& source, std::map<juce::String, juce::String>* idMap = nullptr);
} // namespace campus
