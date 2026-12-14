// LKA Campus session model: typed read access. AGPLv3.
#include "Model.h"
#include <algorithm>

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
std::vector<Clip> Take::getClips() const    { return wrap<Clip> (state, P::clips); }

Pass Take::getPass() const
{
    const auto id = getPassId();
    if (id.isEmpty()) return {};
    return Pass (state.getRoot().getChildWithName (P::passes).getChildWithProperty (P::id, id));
}

juce::String Take::getColour() const
{
    const auto own = state[P::color].toString();
    if (own.isNotEmpty()) return own;
    auto pass = getPass();
    return pass.isValid() ? pass.getColour() : juce::String();
}

juce::int64 Take::getStart() const
{
    auto clips = getClips();
    if (clips.empty()) return 0;
    auto s = clips.front().getStart();
    for (auto& c : clips) s = juce::jmin (s, c.getStart());
    return s;
}

juce::int64 Take::getEnd() const
{
    auto clips = getClips();
    if (clips.empty()) return 0;
    auto e = clips.front().getStart() + clips.front().getLength();
    for (auto& c : clips) e = juce::jmax (e, c.getStart() + c.getLength());
    return e;
}

bool Take::covers (juce::int64 start, juce::int64 end) const
{
    std::vector<std::pair<juce::int64, juce::int64>> spans;
    for (auto& c : getClips())
        if (c.getKind() == ClipKind::audio && ! c.isMuted())
            spans.push_back ({ c.getStart(), c.getStart() + c.getLength() });
    std::sort (spans.begin(), spans.end());
    auto at = start;
    for (auto& [a, b] : spans)
    {
        if (a > at) break;
        at = juce::jmax (at, b);
        if (at >= end) return true;
    }
    return at >= end;
}

Clip Take::clipAt (juce::int64 position) const
{
    Clip found;
    for (auto& c : getClips())
        if (c.getKind() == ClipKind::audio && position >= c.getStart() && position < c.getStart() + c.getLength())
            found = c;
    return found;
}

juce::String Take::getAudioId() const
{
    auto clips = getClips();
    return clips.empty() ? juce::String() : clips.front().getSource();
}

juce::int64 Take::getOffset() const
{
    auto clips = getClips();
    return clips.empty() ? 0 : clips.front().getOffset();
}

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

std::vector<FxRange> Track::getFxRanges() const
{
    auto r = wrap<FxRange> (state, P::clipFx);
    std::stable_sort (r.begin(), r.end(), [] (const FxRange& a, const FxRange& b) { return a.getStart() < b.getStart(); });
    return r;
}

std::vector<AutoClip> AutoLane::getClips() const
{
    auto c = wrap<AutoClip> (state, P::clips);
    std::stable_sort (c.begin(), c.end(), [] (const AutoClip& a, const AutoClip& b) { return a.getStart() < b.getStart(); });
    return c;
}

autom::Lane AutoLane::read (const autom::Range& range) const
{
    autom::Lane l;
    l.range = range;
    l.points = getPoints();
    for (auto& c : getClips())
    {
        autom::ClipData d;
        d.id = c.getId();
        d.start = (double) c.getStart();
        d.length = (double) c.getLength();
        d.points = c.getPoints();
        d.lfo = c.getLfo();
        autom::prepareClip (d, range);
        l.clips.push_back (std::move (d));
    }
    return l;
}

std::vector<AutoLane> Track::getAutomation() const { return wrap<AutoLane> (state, P::automation); }

AutoLane Track::findAutoLane (const juce::String& param, const juce::String& insertId) const
{
    for (auto& l : getAutomation())
        if (l.getParam() == param && l.getInsertId() == insertId) return l;
    return {};
}

bool isInsertOwner (const juce::ValueTree& owner)
{
    return owner.hasType (NodeType::Track) || owner.hasType (NodeType::Clip) || owner.hasType (NodeType::FxRange);
}

juce::ValueTree insertListOf (const juce::ValueTree& owner)
{
    if (owner.hasType (NodeType::Track)) return owner.getChildWithName (NodeType::Strip).getChildWithName (P::inserts);
    if (owner.hasType (NodeType::Clip)) return owner.getChildWithName (P::clipFx);
    if (owner.hasType (NodeType::FxRange)) return owner.getChildWithName (P::inserts);
    return {};
}

int insertSlotsOf (const juce::ValueTree& owner)
{
    if (owner.hasType (NodeType::Track)) return insertSlotsPerStrip;
    if (owner.hasType (NodeType::Clip) || owner.hasType (NodeType::FxRange)) return clipFxSlots;
    return 0;
}

std::vector<Insert> insertsOf (const juce::ValueTree& owner)
{
    std::vector<Insert> out;
    for (auto c : insertListOf (owner))
        out.emplace_back (c);
    return out;
}

Insert insertInSlot (const juce::ValueTree& owner, int slot)
{
    for (auto& i : insertsOf (owner))
        if (i.getSlot() == slot)
            return i;
    return {};
}

juce::ValueTree ownerOfInsert (const juce::ValueTree& insert)
{
    if (! insert.hasType (NodeType::Insert)) return {};
    for (auto p = insert.getParent(); p.isValid(); p = p.getParent())
        if (isInsertOwner (p))
            return p;
    return {};
}

std::vector<Row> Track::getRows() const   { return wrap<Row> (state, P::rows); }
std::vector<Lane> Track::getLanes() const { return wrap<Lane> (state, P::lanes); }
std::vector<Take> Track::getTakes() const { return wrap<Take> (state, P::takes); }

std::vector<Lane> Track::getClipLanes() const
{
    auto out = getLanes();
    for (auto& t : listItems (state, P::takes))
        out.push_back (Lane (t));
    return out;
}

bool isClipLane (const juce::ValueTree& v)
{
    return v.hasType (NodeType::Lane) || v.hasType (NodeType::Take);
}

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

std::vector<Pass> Song::getPasses() const { return wrap<Pass> (state, P::passes); }

Pass Song::findPass (const juce::String& id) const
{
    return Pass (state.getChildWithName (P::passes).getChildWithProperty (P::id, id));
}

juce::ValueTree Song::findById (const juce::String& id) const
{
    return id.isEmpty() ? juce::ValueTree() : findIn (state, id);
}
} // namespace campus
