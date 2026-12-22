// LKA Campus session model: the open song, its undo history and change notifications (Spec 1). AGPLv3.
#pragma once
#include "Model.h"
#include "UndoJournal.h"
#include <functional>

namespace campus
{
/** Owns the one in-memory copy of a song. Message thread only (Spec 1, rule 1).

    - Every change is an undoable command (SongEditor). One command or one gesture = one undo step.
    - History is capped at 1,000 steps. It is also mirrored as plain operations (UndoJournal.h),
      so a save can write it next to the song and the next open can bring it back.
    - After each change it marks the song unsaved and tells listeners whether the change was
      structural (rebuild the playback graph) or a parameter move (send a parameter update). */
class SongDocument : private juce::ValueTree::Listener
{
public:
    static constexpr int maxUndoSteps = 1000;

    explicit SongDocument (juce::ValueTree songTree);
    ~SongDocument() override;

    Song getSong() const { return Song (song); }
    juce::ValueTree& getTree() { return song; }
    juce::UndoManager& getUndoManager() { return undo; }

    bool undoLast();
    bool redoLast();
    /** Forgets every undo step (a repair that is not an edit, a new song). */
    void clearUndoHistory();

    // ---- Undo journal (UndoJournal.h) ----
    /** The steps that can be undone now, oldest first, or nothing if the journal lost track of
        the undo history (then no journal is written and the next open starts with no undo). */
    std::vector<journal::Step> getUndoJournal();
    /** Rebuilds the undo history from a journal written for exactly this song state. Every step
        is first undone on a copy and must match; returns false (and changes nothing) if not. */
    bool restoreUndoJournal (const std::vector<journal::Step>&);

    /** A gesture (a fader drag, a knob turn, a swipe) merges every change into one undo step.
        Call begin on mouse-down and end on mouse-up. */
    void beginGesture (const juce::String& name);
    void endGesture();
    bool isInGesture() const { return gestureOpen; }

    bool isDirty() const { return dirty; }
    void markSaved() { dirty = false; }
    void markDirty() { dirty = true; ++changeCount; }
    /** Goes up on every change to the song (autosave compares it). */
    juce::uint64 getChangeCount() const { return changeCount; }

    /** Set when the file came from a newer Campus (Spec 2): every command is refused. */
    bool isReadOnly() const { return readOnly; }
    void setReadOnly (bool r) { readOnly = r; }

    /** The format version of the file this song was loaded from; 0 for a new song. */
    int getLoadedFormatVersion() const { return loadedFormatVersion; }
    void setLoadedFormatVersion (int v) { loadedFormatVersion = v; }

    /** Called after a change that needs a playback-graph rebuild (Spec 3). */
    std::function<void()> onStructureChanged;
    /** Called after a change that only moves a parameter (fader, pan, send level, mute, solo,
        bypass, plug-in parameter): no rebuild. */
    std::function<void (const juce::ValueTree& node, const juce::Identifier& property)> onParameterChanged;

    /** True if changing this property on this node is a parameter move, not a structural change. */
    static bool isParameterChange (const juce::ValueTree& node, const juce::Identifier& property);

private:
    friend class ScopedCommand;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override;
    void structureChanged();
    bool canRecord (const juce::Identifier& property = {}) const;
    void record (journal::Op);
    void syncSteps();
    void markNewStep (const juce::String& name) { newStepPending = true; pendingStepName = name; }
    juce::ValueTree shadowOf (const juce::ValueTree& node);
    void resetShadow();
    friend struct JournalAction;

    juce::ValueTree song;
    juce::UndoManager undo { 1, maxUndoSteps }; // 1 unit + a minimum of 1,000 steps = exactly 1,000 steps
    bool gestureOpen = false, dirty = false, readOnly = false;
    int commandDepth = 0, loadedFormatVersion = 0;
    juce::uint64 changeCount = 0;

    // The undo journal's mirror of the undo history: steps[0, stepPos) can be undone.
    juce::ValueTree shadow;                 // the song as it was before the change being heard
    std::vector<journal::Step> steps;
    size_t stepPos = 0;
    bool newStepPending = false, replaying = false, journalLost = false;
    juce::String pendingStepName;
};

/** Marks the start of one command. Nested commands join the outermost one, and every command
    inside an open gesture joins the gesture, so compound actions are one undo step. */
class ScopedCommand
{
public:
    ScopedCommand (SongDocument& d, const juce::String& name);
    ~ScopedCommand();
    juce::UndoManager* um() const { return &doc.undo; }

private:
    SongDocument& doc;
    JUCE_DECLARE_NON_COPYABLE (ScopedCommand)
};
} // namespace campus
