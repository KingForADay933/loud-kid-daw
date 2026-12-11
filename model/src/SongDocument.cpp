// LKA Campus session model: the open song. AGPLv3.
#include "SongDocument.h"

namespace campus
{
SongDocument::SongDocument (juce::ValueTree t) : song (std::move (t))
{
    jassert (song.hasType (NodeType::Song));
    song.addListener (this);
}

SongDocument::~SongDocument()
{
    song.removeListener (this);
}

void SongDocument::beginGesture (const juce::String& name)
{
    undo.beginNewTransaction (name);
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

void SongDocument::valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&)          { structureChanged(); }
void SongDocument::valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int)   { structureChanged(); }
void SongDocument::valueTreeChildOrderChanged (juce::ValueTree&, int, int)           { structureChanged(); }

void SongDocument::structureChanged()
{
    markDirty();
    if (onStructureChanged)
        onStructureChanged();
}

ScopedCommand::ScopedCommand (SongDocument& d, const juce::String& name) : doc (d)
{
    if (doc.commandDepth++ == 0 && ! doc.gestureOpen)
        doc.undo.beginNewTransaction (name);
}

ScopedCommand::~ScopedCommand()
{
    --doc.commandDepth;
}
} // namespace campus
