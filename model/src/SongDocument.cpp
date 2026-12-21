// LKA Campus session model: the open song. AGPLv3.
#include "SongDocument.h"

namespace campus
{
namespace
{
/** A copy without the runtime-only keys (VST3 state bytes can be large and are never undone). */
juce::ValueTree strippedCopy (const juce::ValueTree& t)
{
    juce::ValueTree c (t.getType());
    for (int i = 0; i < t.getNumProperties(); ++i)
        if (const auto n = t.getPropertyName (i); ! P::isRuntimeOnly (n))
            c.setProperty (n, t[n], nullptr);
    for (int i = 0; i < t.getNumChildren(); ++i)
        c.appendChild (strippedCopy (t.getChild (i)), nullptr);
    return c;
}
} // namespace

/** A step brought back from an undo journal: already done when it is added (the song is in the
    state after it), so its first perform does nothing. */
struct JournalAction final : juce::UndoableAction
{
    JournalAction (SongDocument& d, std::shared_ptr<const journal::Step> s) : doc (d), step (std::move (s)) {}
    bool perform() override
    {
        if (std::exchange (alreadyDone, false)) return true;
        return journal::apply (doc.song, *step, true, false);
    }
    bool undo() override { return journal::apply (doc.song, *step, false, false); }
    int getSizeInUnits() override { return 10; }

    SongDocument& doc;
    std::shared_ptr<const journal::Step> step;
    bool alreadyDone = true;
};

SongDocument::SongDocument (juce::ValueTree t) : song (std::move (t))
{
    jassert (song.hasType (NodeType::Song));
    resetShadow();
    song.addListener (this);
}

void SongDocument::resetShadow() { shadow = strippedCopy (song); }

bool SongDocument::undoLast()
{
    if (readOnly) return false;
    const juce::ScopedValueSetter<bool> svs (replaying, true);
    newStepPending = false;
    if (! undo.undo()) return false;
    if (stepPos > 0) --stepPos;
    return true;
}

bool SongDocument::redoLast()
{
    if (readOnly) return false;
    const juce::ScopedValueSetter<bool> svs (replaying, true);
    newStepPending = false;
    if (! undo.redo()) return false;
    if (stepPos < steps.size()) ++stepPos;
    else journalLost = true;
    return true;
}

void SongDocument::clearUndoHistory()
{
    undo.clearUndoHistory();
    steps.clear();
    stepPos = 0;
    newStepPending = false;
    journalLost = false;
}

// ---- Undo journal --------------------------------------------------------------------------------

bool SongDocument::canRecord (const juce::Identifier& p) const
{
    return ! replaying && ! journalLost && (commandDepth > 0 || gestureOpen) && (p.isNull() || ! P::isRuntimeOnly (p));
}

void SongDocument::syncSteps()
{
    // JUCE keeps the newest 1,000 steps; so does the journal.
    while (steps.size() > (size_t) maxUndoSteps && stepPos > 0)
    {
        steps.erase (steps.begin());
        --stepPos;
    }
    // A command whose changes were all made without the undo manager left no undo step: drop
    // the journal's step for it too. The other way round (an undo step the journal never saw)
    // can't be repaired, so the journal stops until the history is cleared.
    const auto undoable = (size_t) undo.getUndoDescriptions().size();
    while (stepPos > undoable)
    {
        steps.erase (steps.begin() + (std::ptrdiff_t) stepPos - 1);
        --stepPos;
    }
    if (stepPos < undoable) journalLost = true;
}

void SongDocument::record (journal::Op op)
{
    if (newStepPending || stepPos == 0 || stepPos != steps.size())
    {
        // While JUCE performs the first change of a new step, that step is not in its list yet,
        // so this compares the steps before it.
        syncSteps();
        if (journalLost) return;
        steps.resize (stepPos);
        steps.push_back ({ newStepPending ? pendingStepName : juce::String ("Edit"), {} });
        stepPos = steps.size();
        newStepPending = false;
    }
    auto& ops = steps.back().ops;
    // A drag sets the same property many times in one step: keep the first value before and the last after.
    if (op.kind == journal::Op::Kind::set && ! ops.empty())
    {
        auto& last = ops.back();
        if (last.kind == journal::Op::Kind::set && last.name == op.name && last.at.size() == op.at.size()
            && std::equal (last.at.begin(), last.at.end(), op.at.begin(), [] (const journal::PathElem& a, const journal::PathElem& b)
                           { return a.type == b.type && a.id == b.id && a.index == b.index; }))
        {
            last.after = op.after;
            last.hasAfter = op.hasAfter;
            return;
        }
    }
    ops.push_back (std::move (op));
}

juce::ValueTree SongDocument::shadowOf (const juce::ValueTree& node)
{
    return journal::resolve (shadow, journal::pathOf (song, node));
}

std::vector<journal::Step> SongDocument::getUndoJournal()
{
    newStepPending = false;
    syncSteps();
    if (journalLost || stepPos == 0) return {};
    return { steps.begin(), steps.begin() + (std::ptrdiff_t) stepPos };
}

bool SongDocument::restoreUndoJournal (const std::vector<journal::Step>& in)
{
    if (readOnly || in.empty() || in.size() > (size_t) maxUndoSteps) return false;
    {
        // Undo every step on a copy, newest first: each must find what it recorded.
        auto copy = song.createCopy();
        for (auto it = in.rbegin(); it != in.rend(); ++it)
            if (! journal::apply (copy, *it, false, true)) return false;
    }
    clearUndoHistory();
    for (auto& s : in)
    {
        undo.beginNewTransaction (s.name);
        undo.perform (new JournalAction (*this, std::make_shared<const journal::Step> (s)));
    }
    steps = in;
    stepPos = steps.size();
    return true;
}

SongDocument::~SongDocument()
{
    song.removeListener (this);
}

void SongDocument::beginGesture (const juce::String& name)
{
    undo.beginNewTransaction (name);
    markNewStep (name);
    gestureOpen = true;
}

void SongDocument::endGesture()
{
    gestureOpen = false;
}

bool SongDocument::isParameterChange (const juce::ValueTree& node, const juce::Identifier& p)
{
    if (node.hasType (NodeType::Strip))
        return p == P::fader || p == P::pan;
    if (node.hasType (NodeType::Send))
        return p == P::level;
    if (node.hasType (NodeType::Track))
        return p == P::mute || p == P::solo;
    if (node.hasType (NodeType::Insert) || node.hasType (NodeType::Instrument))
        return p == P::bypass || p == P::params;
    return false;
}

void SongDocument::valueTreePropertyChanged (juce::ValueTree& node, const juce::Identifier& p)
{
    if (P::isRuntimeOnly (p))
        return;
    // Undo journal: the value before comes from the shadow, which then takes the new one.
    auto sh = shadowOf (node);
    if (! sh.isValid())
    {
        if (canRecord (p)) journalLost = true;
        resetShadow();
    }
    else
    {
        if (canRecord (p))
        {
            journal::Op op;
            op.kind = journal::Op::Kind::set;
            op.at = journal::pathOf (song, node);
            op.name = p;
            op.hadBefore = sh.hasProperty (p);
            op.before = sh[p];
            op.hasAfter = node.hasProperty (p);
            op.after = node[p];
            record (std::move (op));
        }
        if (node.hasProperty (p)) sh.setProperty (p, node[p], nullptr);
        else sh.removeProperty (p, nullptr);
    }
    markDirty();
    if (isParameterChange (node, p))
    {
        if (onParameterChanged)
            onParameterChanged (node, p);
    }
    else
    {
        structureChanged();
    }
}

void SongDocument::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    auto sh = shadowOf (parent);
    if (! sh.isValid()) { if (canRecord()) journalLost = true; resetShadow(); }
    else
    {
        if (canRecord())
        {
            journal::Op op;
            op.kind = journal::Op::Kind::add;
            op.at = journal::pathOf (song, parent);
            op.index = journal::indexAmongType (parent, child);
            op.node = child.createCopy();
            record (std::move (op));
        }
        sh.addChild (strippedCopy (child), parent.indexOf (child), nullptr);
    }
    structureChanged();
}

void SongDocument::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index)
{
    auto sh = shadowOf (parent);
    if (! sh.isValid() || index >= sh.getNumChildren()) { if (canRecord()) journalLost = true; resetShadow(); }
    else
    {
        if (canRecord())
        {
            journal::Op op;
            op.kind = journal::Op::Kind::remove;
            op.at = journal::pathOf (song, parent);
            op.index = journal::indexAmongType (sh, index);
            op.node = child.createCopy();
            record (std::move (op));
        }
        sh.removeChild (index, nullptr);
    }
    structureChanged();
}

void SongDocument::valueTreeChildOrderChanged (juce::ValueTree& parent, int oldIndex, int newIndex)
{
    auto sh = shadowOf (parent);
    if (! sh.isValid() || oldIndex >= sh.getNumChildren() || newIndex >= sh.getNumChildren())
    {
        if (canRecord()) journalLost = true;
        resetShadow();
    }
    else
    {
        journal::Op op;
        op.kind = journal::Op::Kind::move;
        op.at = journal::pathOf (song, parent);
        op.type = sh.getChild (oldIndex).getType();
        op.index = journal::indexAmongType (sh, oldIndex);
        sh.moveChild (oldIndex, newIndex, nullptr);
        op.index2 = journal::indexAmongType (sh, newIndex);
        if (canRecord()) record (std::move (op));
    }
    structureChanged();
}

void SongDocument::structureChanged()
{
    markDirty();
    if (onStructureChanged)
        onStructureChanged();
}

ScopedCommand::ScopedCommand (SongDocument& d, const juce::String& name) : doc (d)
{
    if (doc.commandDepth++ == 0 && ! doc.gestureOpen)
    {
        doc.undo.beginNewTransaction (name);
        doc.markNewStep (name);
    }
}

ScopedCommand::~ScopedCommand()
{
    --doc.commandDepth;
}
} // namespace campus
