// LKA Campus timeline: the arrangement edits of Spec 9, on top of the session model. AGPLv3.
//
// Each public method is one undo step (or joins the open gesture), built from SongEditor
// commands and ScopedCommand, so the model's rules (pattern clips stay on their track,
// read-only songs refuse edits) still hold. After every edit, overlapping audio clips get
// their automatic crossfades (Spec 9: overlaps crossfade automatically, equal power, as long
// as the overlap; touching clips get none; no automatic edge fades).
#pragma once
#include "Editor.h"
#include "Ids.h"
#include "TimelineView.h"

namespace campus
{
/** A Ctrl-drag time range across one or more tracks. */
struct TimeRange
{
    juce::int64 start = 0, end = 0;
    juce::StringArray trackIds;
    bool isEmpty() const { return end <= start || trackIds.isEmpty(); }
    juce::int64 length() const { return end - start; }
};

/** Where one clip goes in a move or copy. */
struct ClipMove
{
    juce::String clipId;
    juce::int64 newStartTick = 0;
    juce::String newLaneId; // empty = same lane
};

/** Clips cut or copied with Ctrl+X / Ctrl+C. */
struct ClipClipboard
{
    struct Item { juce::ValueTree clip; int trackOffset = 0; juce::int64 tickOffset = 0; };
    std::vector<Item> items;
    bool isEmpty() const { return items.empty(); }
};

class TimelineEditor
{
public:
    explicit TimelineEditor (SongDocument& d) : doc (d), editor (d) {}

    // ---- Placing ------------------------------------------------------------------------
    /** Draw tool: places a pattern or an audio-pool item. Pattern clips only go on the
        pattern's own track (M2). Returns the new clip id, or empty if refused. */
    juce::String placeClip (const juce::String& laneId, const juce::String& sourceId, juce::int64 startTick);
    /** Paint tool: lays copies of the source back to back from `fromTick` up to `toTick`,
        skipping places where a clip already is. Returns the new clip ids. */
    juce::StringArray paint (const juce::String& laneId, const juce::String& sourceId,
                             juce::int64 fromTick, juce::int64 toTick);

    // ---- Moving, copying, trimming ------------------------------------------------------
    juce::Result moveClips (const std::vector<ClipMove>&);
    /** Shift-drag: copies follow the pattern link toggle (Spec 1). Returns the new ids. */
    juce::StringArray copyClips (const std::vector<ClipMove>&);
    /** Moves the left edge to `tick`, revealing or hiding audio (never past the file's start). */
    void trimStart (const juce::String& clipId, juce::int64 tick);
    /** Moves the right edge to `tick` (audio never past the file's end). */
    void trimEnd (const juce::String& clipId, juce::int64 tick);
    /** Slip tool: slides the content by deltaTicks while the edges stay put. */
    void slip (const juce::String& clipId, juce::int64 deltaTicks);
    /** Fade corner drag: a manual fade of this many ticks (converted to samples). */
    void setFadeLength (const juce::String& clipId, bool fadeIn, juce::int64 lengthTicks);
    /** Curve dot drag: -1 (slow) .. 0 (linear) .. 1 (fast). */
    void setFadeCurve (const juce::String& clipId, bool fadeIn, double curve);
    /** Clip menu "Reset fades": automatic again (crossfades come back, edge fades go). */
    void resetFades (const juce::String& clipId);

    // ---- Edit commands (Spec 9 table) ---------------------------------------------------
    /** Ctrl+E at the playhead: splits these clips where they cross the tick. Returns the right-hand pieces. */
    juce::StringArray splitClipsAt (const juce::StringArray& clipIds, juce::int64 tick);
    /** Splits every clip on these tracks that crosses the tick. */
    juce::StringArray splitTracksAt (const juce::StringArray& trackIds, juce::int64 tick);
    /** Ctrl+E with a range: splits at both ends. */
    void splitRange (const TimeRange&);
    /** Ctrl+H: joins neighbouring pieces of one split clip. Returns how many joins were made. */
    int heal (const juce::StringArray& clipIds);
    void deleteClips (const juce::StringArray& clipIds);
    /** Delete with a range: removes that part of every clip in it. Never ripples. */
    void deleteRange (const TimeRange&);
    /** Ctrl+D: copies the clips to right after themselves. Returns the new ids. */
    juce::StringArray duplicate (const juce::StringArray& clipIds);
    /** Ctrl+D with a range: copies the range's contents to right after the range. */
    juce::StringArray duplicateRange (const TimeRange&);
    /** Comma and period. */
    void nudge (const juce::StringArray& clipIds, juce::int64 ticks);
    void setMuted (const juce::StringArray& clipIds, bool muted);
    /** Ctrl+Shift+I: pushes everything at or after `at` later by `length`. The only ripple edit. */
    void insertTime (juce::int64 at, juce::int64 length);
    /** Ctrl+Shift+Delete: removes [start, end) from every track and closes the gap. */
    void deleteTime (juce::int64 start, juce::int64 end);
    /** F: crossfades the joints inside the range where two audio clips touch, by extending each
        into the other's hidden audio. Returns how many crossfades were made. */
    int crossfadeRange (const TimeRange&);

    // ---- Clipboard ----------------------------------------------------------------------
    ClipClipboard copyToClipboard (const juce::StringArray& clipIds) const;
    /** Pastes at `tick`; audio clips land on `trackId` (and the tracks below it, keeping their
        spacing); pattern clips go back to their own track. Returns the new ids. */
    juce::StringArray paste (const ClipClipboard&, const juce::String& trackId, juce::int64 tick);

    // ---- Queries ------------------------------------------------------------------------
    /** Tracks that show lanes on the timeline, top to bottom (audio, vocal, instrument). */
    std::vector<Track> timelineTracks() const;
    std::vector<Clip> clipsOverlapping (const TimeRange&) const;
    juce::ValueTree findClip (const juce::String& clipId) const;
    /** The first lane of a track. */
    juce::String firstLaneOf (const juce::String& trackId) const;
    /** Song end: the end of the last clip, at least one bar. */
    juce::int64 songEndTick() const;

    /** Recomputes automatic crossfades on every lane. Called by every edit; public for tests. */
    void refreshAutoCrossfades (juce::UndoManager*);

private:
    TempoMap map() const { return doc.getSong().getTempoMap(); }
    bool canEdit() const { return ! doc.isReadOnly(); }
    /** A tick as a clip start in the clip's own units (ticks when beat-locked, samples when time-locked). */
    juce::int64 startUnits (const Clip&, juce::int64 tick) const;
    juce::int64 audioLengthOf (const Clip&) const;
    juce::String splitOne (juce::ValueTree clip, juce::int64 tick, juce::UndoManager*);
    juce::ValueTree insertCopy (const juce::ValueTree& clip, juce::ValueTree lane, juce::UndoManager*);
    void insertSorted (juce::ValueTree clips, juce::ValueTree clip, juce::UndoManager*);
    void shiftClip (juce::ValueTree clip, juce::int64 deltaTicks, juce::UndoManager*);

    SongDocument& doc;
    SongEditor editor;
};
} // namespace campus
