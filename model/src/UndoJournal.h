// LKA Campus undo journal: undo history that survives closing Campus or a crash. AGPLv3.
//
// JUCE's UndoManager keeps undo steps as opaque actions in memory, so they were lost whenever
// Campus closed (Spec 1 said "in memory only"). The REA hands-on pass (Dec 2026) proposed an undo
// journal, and the owner planned it with "protect old songs". So:
//
//   - SongDocument records every undoable change as a plain operation (set a property, add, remove
//     or move a child), with the value before and after, grouped into the same steps as the undo
//     history. It keeps a shadow copy of the song to know the values before.
//   - Every save and autosave writes the steps that can be undone to Undo/save.journal or
//     Undo/autosave.journal in the song folder, with the hash of the file just written.
//   - Opening that same file (the song, or the autosave Campus offers after a crash) reads the
//     journal back and rebuilds the undo history. Redo starts empty, as after any open.
//   - Nothing is trusted blindly: before the history is rebuilt, every step is undone on a copy
//     of the song, and each value must match what was recorded. Any mismatch (the file was edited
//     elsewhere, an older journal) drops the journal and the song opens as before, with no undo.
//
// Nodes are found by id when they have one, else by their position among siblings of the same
// type, because the session file keeps children grouped by type (Spec 2). Message thread only.
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace campus::journal
{
struct PathElem
{
    juce::Identifier type;
    juce::String id;    // the node's id, when it has one
    int index = 0;      // else its position among siblings of the same type
};
using Path = std::vector<PathElem>;

struct Op
{
    enum class Kind { set, add, remove, move };
    Kind kind = Kind::set;
    Path at;                       // set: the node; add, remove, move: the parent
    // set
    juce::Identifier name;
    bool hadBefore = false, hasAfter = false;
    juce::var before, after;
    // add, remove: the child (as it was added, or as it was before it went), at `index` among
    // the parent's children of its type. move: the child of `type` at `index` goes to `index2`.
    juce::ValueTree node;
    juce::Identifier type;
    int index = 0, index2 = 0;
};

struct Step
{
    juce::String name;
    std::vector<Op> ops;
};

/** Where `node` sits under `root` (empty for root itself). */
Path pathOf (const juce::ValueTree& root, juce::ValueTree node);
/** The node a path names, or an invalid tree. */
juce::ValueTree resolve (const juce::ValueTree& root, const Path&);
/** `child`'s position among `parent`'s children of the same type. */
int indexAmongType (const juce::ValueTree& parent, const juce::ValueTree& child);
/** Same, for the child at absolute `childIndex`. */
int indexAmongType (const juce::ValueTree& parent, int childIndex);

/** Plays a step forward (redo) or backward (undo) on `root`, without an UndoManager. With
    `check`, every value it overwrites must be the one recorded; returns false at the first one
    that is not, or a node that cannot be found (the tree may then be half changed). */
bool apply (const juce::ValueTree& root, const Step&, bool forward, bool check);

/** Values equal after a trip through the journal file (objects by content, numbers by value). */
bool sameValue (const juce::var& a, const juce::var& b);

/** The journal as written to disk: gzipped JSON. `forFileHash` is the SHA-256 of the session or
    autosave file it belongs to. */
juce::Result writeFile (const juce::File&, const std::vector<Step>&, const juce::String& forFileHash);
/** Reads one back. Fails on anything it does not understand. */
juce::Result readFile (const juce::File&, std::vector<Step>& steps, juce::String& forFileHash);

/** The plain-JSON forms (exposed for the tests). */
juce::var toJson (const std::vector<Step>&);
bool fromJson (const juce::var&, std::vector<Step>&);
} // namespace campus::journal
