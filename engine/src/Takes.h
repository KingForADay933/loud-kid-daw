// LKA Campus engine: from a finished recording pass to takes in the song (Spec 4, Spec 8). AGPLv3.
#pragma once
#include "Recorder.h"
#include <Editor.h>
#include <SongFolder.h>

namespace campus::engine
{
/** The take ranges a pass makes, the same for every track in it (Spec 4):

    - each punched span becomes one take: selection record, punch markers, and every punch of
      record on the fly;
    - loop record makes one take per cycle, all pointing into the one continuous file;
    - every take is placed where the singer heard the beat: its file offset is moved on by the
      pass's shift (L_mix + L_out + L_in + L_cal), so the file keeps its handles and the shift can
      be redone later.

    Ranges come back in the order their takes should win the comp: the last one wins. A loop
    cycle cut short by stop is listed first, so it is kept as a take but a full cycle wins over it. */
std::vector<TakeRange> computeTakeRanges (const PassResult&);

struct CommitResult
{
    std::map<juce::String, juce::StringArray> takesByTrack;   // track id -> new take (or clip) ids
    juce::StringArray audioIds;                               // discarded passes: the pool entries
    juce::StringArray problems;                               // shown to the user (gaps, write errors)
};

/** Message thread. Adds the pass to the song as one undo step: every track's file, takes and comp
    update (Spec 1: recording a pass is one step). A discarded pass (Ctrl+Period) only adds its
    files to the audio pool, so they show under "Clean up unused audio" and the discard can be
    undone (Spec 8). A pass with no punch adds nothing: its files are already gone. */
CommitResult commitPass (SongDocument&, const SongFolder&, const PassResult&, const juce::String& undoName = {});
} // namespace campus::engine
