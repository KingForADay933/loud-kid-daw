// LKA Campus timeline: "Automation follows edits" (Spec 18). AGPLv3.
//
// With the Edit menu switch on (the default), moving, copying, duplicating or deleting clips,
// and Insert / Delete time, do the same to the automation under them on that track: the lane's
// points in the clip's time, and automation clips that start there. Each call joins the open
// command (TimelineEditor wraps them in its own). Ticks.
#pragma once
#include "Editor.h"

namespace campus::autoedit
{
/** True for lanes that only step (mute, bypass). */
bool isToggleLane (const AutoLane&);

/** A clip's span [from, to) on its track moved by delta. */
void move (SongDocument&, const juce::String& trackId, juce::int64 from, juce::int64 to, juce::int64 delta);
/** A clip's span copied to start at dest. */
void copy (SongDocument&, const juce::String& trackId, juce::int64 from, juce::int64 to, juce::int64 dest);
/** A deleted clip's span: the lane goes straight across it; automation clips inside it go. */
void clear (SongDocument&, const juce::String& trackId, juce::int64 from, juce::int64 to);
/** Every track's automation (buses and master too). */
void insertTime (SongDocument&, juce::int64 at, juce::int64 length);
void deleteTime (SongDocument&, juce::int64 from, juce::int64 to);
} // namespace campus::autoedit
