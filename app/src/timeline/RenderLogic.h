// LKA Campus: render in place and consolidate (Spec 21), the parts that need no engine. AGPLv3.
//
// Headless and tested (CampusTimelineTests). A render goes in three steps:
//
//   1. plan(): what the user picked (clips, a range or a whole track, and Clip only / With
//      inserts) becomes one or more Plans: what to render, over which samples, and where the
//      result goes (the clip replaced, a new take, or a new track under the source);
//   2. makeRenderSong(): a copy of the song that holds only what the render must hear: the
//      source track with the clips in the plan, its inserts or not, no fader, pan or sends, into
//      a master with nothing on it. Renderer (app/src/audio) plays it through the export path;
//   3. apply(): the rendered file goes into the song, as one undo step. The original is kept.
#pragma once
#include "Editor.h"
#include "TimelineView.h"

namespace campus::render
{
/** The panel's one question, "How much of the track" (Spec 21). */
enum class Scope { clipOnly, withInserts };

/** Where the rendered audio goes (Spec 21, "Where the result goes"). */
enum class Outcome
{
    replaceClip,   // an audio clip, Clip only: the clip now plays the render
    newTrack,      // pattern clips, or anything With inserts: a new Audio track under the source
    newTake,       // a Vocal comp, Clip only (and Consolidate on a Vocal track): a new take, swiped in
    consolidate    // Consolidate on an Audio track: the pieces become one clip
};

/** What the user asked for: on one track, some clips, or a range, or (neither) the whole track. */
struct Request
{
    juce::String trackId;
    juce::StringArray clipIds;               // on that track
    juce::int64 startTick = 0, endTick = 0;  // a range on that track; equal = none
    bool consolidate = false;                // Alt+Shift+3 instead of Ctrl+Alt+B
    bool hasRange() const { return endTick > startTick; }
};

/** One clip of the result (newTrack): where it starts and ends, in samples, and how it locks. */
struct Piece
{
    juce::int64 start = 0, end = 0;
    LockMode lock = LockMode::beat;
    juce::int64 startTick = 0;   // beat-locked pieces start here exactly
};

struct Plan
{
    juce::String trackId, trackName;
    TrackType trackType = TrackType::audio;
    Scope scope = Scope::clipOnly;
    Outcome outcome = Outcome::newTrack;
    bool consolidate = false;

    /** The samples rendered, before any tail. The file's first sample is `start`. */
    juce::int64 start = 0, end = 0;
    /** The same as ticks, when the plan came from a range (the render song is cut there). */
    juce::int64 startTick = 0, endTick = 0;
    bool cutToRange = false;
    /** Render a tail past `end`: effects ringing out (Spec 12's auto tail, at most 10 s). */
    bool tail = false;
    /** The file may not run past this (replaceClip: the next clip on the lane), samples. */
    juce::int64 maxEnd = std::numeric_limits<juce::int64>::max();

    /** The source clips rendered (empty: everything on the track in [start, end)). */
    juce::StringArray clips;
    /** replaceClip, consolidate: the lane the result goes on, and the clip it replaces. */
    juce::String laneId, clipId;
    LockMode lock = LockMode::time;
    juce::int64 startUnits = 0;   // consolidate: the new clip's start in its own units
    /** newTrack: the clips of the result, in order. The last holds the tail. */
    std::vector<Piece> pieces;
    /** newTrack: silence the whole source track (no clips and no range: the whole track). */
    bool wholeTrack = false;

    /** "2 pattern clips on 808" */
    juce::String describe;
};

/** Spec 21 Q54: Clip only for vocals and audio clips; With inserts for pattern clips. */
Scope defaultScope (const Song&, const Request&);
/** Consolidate only joins audio, and the panel's question does not apply to it. */
bool canConsolidate (const Song&, const Request&);
/** True when there is anything to render. */
bool canRender (const Song&, const Request&);

/** The renders a request makes. Clip only on several audio clips makes one plan per clip (each
    replaced on its own, each its own undo step); everything else makes one. An empty list and a
    failed result say why nothing can be rendered. */
juce::Result plan (const Song&, const Request&, Scope, std::vector<Plan>& out);

/** The song the render engine plays: a copy holding only what the plan renders (see the top of
    this file). The tree belongs to the caller. */
juce::ValueTree makeRenderSong (const Song&, const Plan&);

/** The rendered file, as Renderer reports it: in the song's Audio/ folder, starting at plan.start. */
struct Rendered
{
    RecordedFile file;   // file.length = samples in the file (range + kept tail)
};

/** Puts the render into the song as one undo step (Spec 21 "Where the result goes").
    newTrackId / newTakeId get what was made. Fails, changing nothing, if the source changed so
    much that the render no longer fits (its track or clip was deleted). */
juce::Result apply (SongDocument&, const Plan&, const Rendered&, juce::String* newTrackId = nullptr, juce::String* newTakeId = nullptr);

/** The span of a clip in samples, whatever its kind and lock mode. */
std::pair<juce::int64, juce::int64> sampleSpan (const Clip&, const TempoMap&);
} // namespace campus::render
