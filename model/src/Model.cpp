// LKA Campus session model: typed read access. AGPLv3.
#include "Model.h"

namespace campus
{
namespace
{
template <typename Enum, size_t N>
juce::String nameOf (Enum e, const char* const (&names)[N])
{
    const auto i = (size_t) e;
    return i < N ? names[i] : "";
}

template <typename Enum, size_t N>
Enum valueOf (const juce::String& s, const char* const (&names)[N], Enum fallback)
{
    for (size_t i = 0; i < N; ++i)
        if (s == names[i])
            return (Enum) i;
    return fallback;
}

const char* const trackTypes[] { "audio", "vocal", "instrument", "bus", "group", "master" };
const char* const busKinds[]   { "", "plain", "fx", "cue", "mix" };
const char* const lockModes[]  { "beat", "time" };
const char* const clipKinds[]  { "audio", "pattern" };
const char* const rowKinds[]   { "hit", "note" };
const char* const playModes[]  { "pattern", "song" };

template <typename T>
std::vector<T> wrap (const juce::ValueTree& parent, const juce::Identifier& key)
{
    std::vector<T> out;
    for (auto& t : listItems (parent, key))
        out.emplace_back (t);
    return out;
}

juce::ValueTree findIn (const juce::ValueTree& t, const juce::String& id)
{
    if (t[P::id].toString() == id)
        return t;
    for (auto c : t)
        if (auto f = findIn (c, id); f.isValid())
            return f;
    return {};
}
} // namespace

juce::String toString (TrackType e) { return nameOf (e, trackTypes); }
juce::String toString (BusKind e)   { return nameOf (e, busKinds); }
juce::String toString (LockMode e)  { return nameOf (e, lockModes); }
juce::String toString (ClipKind e)  { return nameOf (e, clipKinds); }
juce::String toString (RowKind e)   { return nameOf (e, rowKinds); }
juce::String toString (PlayMode e)  { return nameOf (e, playModes); }
TrackType trackTypeFrom (const juce::String& s) { return valueOf (s, trackTypes, TrackType::audio); }
BusKind   busKindFrom (const juce::String& s)   { return valueOf (s, busKinds, BusKind::none); }
LockMode  lockModeFrom (const juce::String& s)  { return valueOf (s, lockModes, LockMode::beat); }
ClipKind  clipKindFrom (const juce::String& s)  { return valueOf (s, clipKinds, ClipKind::audio); }
RowKind   rowKindFrom (const juce::String& s)   { return valueOf (s, rowKinds, RowKind::hit); }
PlayMode  playModeFrom (const juce::String& s)  { return valueOf (s, playModes, PlayMode::pattern); }

std::vector<juce::ValueTree> listItems (const juce::ValueTree& parent, const juce::Identifier& key)
{
    std::vector<juce::ValueTree> out;
    for (auto c : parent.getChildWithName (key))
        out.push_back (c);
    return out;
}

std::vector<Note> Pattern::getNotes() const { return wrap<Note> (state, P::notes); }
std::vector<Clip> Lane::getClips() const    { return wrap<Clip> (state, P::clips); }

juce::int64 Clip::getStartSamples (const TempoMap& map) const
{
    return getLock() == LockMode::beat ? map.ticksToSamples (getStart()) : getStart();
}

std::vector<Insert> Strip::getInserts() const { return wrap<Insert> (state, P::inserts); }
std::vector<Send> Strip::getSends() const     { return wrap<Send> (state, P::sends); }

Insert Strip::getInsertInSlot (int slot) const
{
    for (auto& i : getInserts())
        if (i.getSlot() == slot)
            return i;
    return {};
}

std::vector<Row> Track::getRows() const   { return wrap<Row> (state, P::rows); }
std::vector<Lane> Track::getLanes() const { return wrap<Lane> (state, P::lanes); }
std::vector<Take> Track::getTakes() const { return wrap<Take> (state, P::takes); }

std::vector<CompSegment> Track::getComp() const
{
    std::vector<CompSegment> out;
    for (auto& s : listItems (state, P::comp))
        out.push_back ({ (juce::int64) s[P::start], (juce::int64) s[P::length], s[P::take].toString(),
                         s.hasProperty (P::fade) ? (juce::int64) s[P::fade] : (juce::int64) -1 });
    return out;
}

double Song::getBpm() const { return state.getChildWithName (P::tempo).getChild (0).getProperty (P::bpm, 140.0); }
juce::String Song::getKeyRoot() const  { return state.getChildWithName (NodeType::Key)[P::root]; }
juce::String Song::getKeyScale() const { return state.getChildWithName (NodeType::Key)[P::scale]; }

std::vector<Track> Song::getTracks() const          { return wrap<Track> (state, P::tracks); }
std::vector<Pattern> Song::getPatterns() const      { return wrap<Pattern> (state, P::patterns); }
std::vector<AudioFile> Song::getAudioFiles() const  { return wrap<AudioFile> (state, P::audioPool); }

Track Song::getMixBus() const
{
    for (auto& t : getTracks())
        if (t.getType() == TrackType::bus && t.getBusKind() == BusKind::mix)
            return t;
    return {};
}

Track Song::getMaster() const
{
    for (auto& t : getTracks())
        if (t.getType() == TrackType::master)
            return t;
    return {};
}

std::vector<Track> Song::getFxBuses() const
{
    std::vector<Track> out;
    for (auto& t : getTracks())
        if (t.getType() == TrackType::bus && (t.getBusKind() == BusKind::fx || t.getBusKind() == BusKind::cue))
            out.push_back (t);
    return out;
}

Track Song::findTrack (const juce::String& id) const
{
    return Track (state.getChildWithName (P::tracks).getChildWithProperty (P::id, id));
}

Pattern Song::findPattern (const juce::String& id) const
{
    return Pattern (state.getChildWithName (P::patterns).getChildWithProperty (P::id, id));
}

AudioFile Song::findAudioFile (const juce::String& id) const
{
    return AudioFile (state.getChildWithName (P::audioPool).getChildWithProperty (P::id, id));
}

juce::ValueTree Song::findById (const juce::String& id) const
{
    return id.isEmpty() ? juce::ValueTree() : findIn (state, id);
}
} // namespace campus
