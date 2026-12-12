// LKA Campus session model: commands. AGPLv3.
#include "Editor.h"
#include "Ids.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace campus
{
namespace
{
constexpr double maxFaderDb = 6.0;
constexpr double silenceDb = -144.0; // at or below this a level is saved as -inf

double clampLevel (double db)
{
    if (std::isnan (db) || db <= silenceDb)
        return -std::numeric_limits<double>::infinity();
    return juce::jmin (db, maxFaderDb);
}

void collectIds (const juce::ValueTree& t, std::map<juce::String, juce::String>& map)
{
    const auto id = t[P::id].toString();
    if (id.isNotEmpty())
        map[id] = Ids::make (Ids::prefixOf (id).toRawUTF8());
    for (auto c : t)
        collectIds (c, map);
}

void remap (juce::ValueTree t, const std::map<juce::String, juce::String>& map)
{
    for (int i = 0; i < t.getNumProperties(); ++i)
    {
        const auto name = t.getPropertyName (i);
        const auto& v = t[name];
        if (v.isString())
            if (auto it = map.find (v.toString()); it != map.end())
                t.setProperty (name, it->second, nullptr);
    }
    for (auto c : t)
        remap (c, map);
}

juce::ValueTree makeFade (const juce::Identifier& type)
{
    juce::ValueTree f (type);
    f.setProperty (P::length, (juce::int64) 0, nullptr)
     .setProperty (P::curve, 0.0, nullptr)
     .setProperty (P::crossover, 0.0, nullptr)
     .setProperty (P::manual, false, nullptr);
    return f;
}
} // namespace

juce::ValueTree copyWithNewIds (const juce::ValueTree& source, std::map<juce::String, juce::String>* idMap)
{
    std::map<juce::String, juce::String> local;
    auto& map = idMap != nullptr ? *idMap : local;
    auto copy = source.createCopy();
    collectIds (copy, map);
    remap (copy, map);
    return copy;
}

// ---- helpers ---------------------------------------------------------------------------------

juce::ValueTree SongEditor::list (juce::ValueTree parent, const juce::Identifier& key, juce::UndoManager* um)
{
    auto c = parent.getChildWithName (key);
    if (! c.isValid())
    {
        c = juce::ValueTree (key);
        parent.appendChild (c, um);
    }
    return c;
}

juce::ValueTree SongEditor::trackOf (const juce::ValueTree& node) const
{
    auto t = node;
    while (t.isValid() && ! t.hasType (NodeType::Track))
        t = t.getParent();
    return t;
}

juce::String SongEditor::nextColour() const
{
    return Colours::accents[(int) song().getTracks().size() % Colours::accents.size()];
}

juce::String SongEditor::nextPatternName (const juce::String& base) const
{
    auto stem = base.trim();
    const auto lastWord = stem.fromLastOccurrenceOf (" ", false, false);
    if (stem.containsChar (' ') && lastWord.containsOnly ("0123456789"))
        stem = stem.upToLastOccurrenceOf (" ", false, false);

    int highest = 0;
    for (auto& p : song().getPatterns())
    {
        const auto n = p.getName();
        if (n == stem)
            highest = juce::jmax (highest, 1);
        else if (n.startsWith (stem + " ") && n.substring (stem.length() + 1).containsOnly ("0123456789"))
            highest = juce::jmax (highest, n.substring (stem.length() + 1).getIntValue());
    }
    return stem + " " + juce::String (highest + 1);
}

juce::ValueTree SongEditor::newStrip (const juce::ValueTree&, juce::UndoManager*)
{
    juce::ValueTree s (NodeType::Strip);
    s.setProperty (P::fader, 0.0, nullptr).setProperty (P::pan, 0.0, nullptr);
    s.appendChild (juce::ValueTree (P::inserts), nullptr);
    s.appendChild (juce::ValueTree (P::sends), nullptr);
    return s;
}

juce::ValueTree SongEditor::newInsert (const juce::String& type, int slot)
{
    juce::ValueTree i (NodeType::Insert);
    i.setProperty (P::id, Ids::make (IdPrefix::insert), nullptr)
     .setProperty (P::slot, (juce::int64) slot, nullptr)
     .setProperty (P::type, type, nullptr)
     .setProperty (P::bypass, false, nullptr)
     .setProperty (P::enabled, true, nullptr);
    if (type.startsWith ("lka."))
    {
        // stateVersion 0 + empty params = the plug-in's own defaults; the processor fills in
        // its real version and values the first time it reports its state.
        i.setProperty (P::stateVersion, (juce::int64) 0, nullptr)
         .setProperty (P::params, juce::var (new juce::DynamicObject()), nullptr)
         .setProperty (P::extra, juce::var (new juce::DynamicObject()), nullptr);
    }
    else
    {
        i.setProperty (P::stateFile, "Plugins/" + i[P::id].toString() + ".vst3state", nullptr);
    }
    return i;
}

void SongEditor::addFxSendsTo (juce::ValueTree track, juce::UndoManager* um)
{
    const auto kind = busKindFrom (track[P::busKind]);
    const auto type = trackTypeFrom (track[P::type]);
    if (type == TrackType::master || kind == BusKind::fx || kind == BusKind::cue || kind == BusKind::mix)
        return;

    auto sends = list (track.getChildWithName (NodeType::Strip), P::sends, um);
    for (auto& bus : song().getFxBuses())
    {
        if (sends.getChildWithProperty (P::target, bus.getId()).isValid())
            continue;
        juce::ValueTree s (NodeType::Send);
        s.setProperty (P::id, Ids::make (IdPrefix::send), nullptr)
         .setProperty (P::target, bus.getId(), nullptr)
         .setProperty (P::level, -std::numeric_limits<double>::infinity(), nullptr)
         .setProperty (P::preFader, (bool) bus.state[P::sendsPreFader], nullptr)
         .setProperty (P::sidechainOnly, false, nullptr);
        sends.appendChild (s, um);
    }
}

void SongEditor::addSendToEveryStrip (const juce::ValueTree&, juce::UndoManager* um)
{
    for (auto& t : song().getTracks())
        addFxSendsTo (t.state, um);
}

juce::String SongEditor::insertTrack (juce::ValueTree track, juce::UndoManager* um)
{
    auto tracks = list (doc.getTree(), P::tracks, um);
    auto mix = song().getMixBus();
    const int index = mix.isValid() ? tracks.indexOf (mix.state) : -1;
    tracks.addChild (track, index, um);
    return track[P::id];
}

bool SongEditor::wouldLoop (const juce::String& from, const juce::String& to) const
{
    return routeWouldLoop (song(), from, to);
}

bool routeWouldLoop (const Song& s, const juce::String& from, const juce::String& to)
{
    if (from == to)
        return true;
    std::set<juce::String> seen;
    std::vector<juce::String> todo { to };
    while (! todo.empty())
    {
        auto id = todo.back();
        todo.pop_back();
        if (id == from)
            return true;
        if (! seen.insert (id).second)
            continue;
        auto t = s.findTrack (id);
        if (! t.isValid())
            continue;
        todo.push_back (t.getOutput());
        for (auto& send : t.getStrip().getSends())
            todo.push_back (send.getTarget());
    }
    return false;
}

juce::ValueTree SongEditor::copyPattern (const juce::ValueTree& pattern, const juce::String& newTrackId, juce::UndoManager* um)
{
    auto copy = copyWithNewIds (pattern);
    copy.setProperty (P::name, nextPatternName (pattern[P::name]), nullptr);
    if (newTrackId.isNotEmpty())
        copy.setProperty (P::track, newTrackId, nullptr);
    list (doc.getTree(), P::patterns, um).appendChild (copy, um);
    return copy;
}

void SongEditor::writeComp (juce::ValueTree track, const std::vector<CompSegment>& segments, juce::UndoManager* um)
{
    if (Track (track).getComp() == segments)
        return;
    auto comp = list (track, P::comp, um);
    comp.removeAllChildren (um);
    for (auto& s : segments)
    {
        juce::ValueTree n (NodeType::CompSegment);
        n.setProperty (P::start, s.start, nullptr)
         .setProperty (P::length, s.length, nullptr)
         .setProperty (P::take, s.take.isEmpty() ? juce::var() : juce::var (s.take), nullptr);
        if (s.fade >= 0)
            n.setProperty (P::fade, s.fade, nullptr);
        comp.appendChild (n, um);
    }
}

juce::ValueTree SongEditor::findInsert (const juce::String& trackId, int slot) const
{
    return song().findTrack (trackId).getStrip().getInsertInSlot (slot).state;
}

namespace
{
/** Inserts a clip so the lane stays in time order. */
void insertClipSorted (juce::ValueTree clips, juce::ValueTree clip, const TempoMap& map, juce::UndoManager* um)
{
    const auto at = Clip (clip).getStartSamples (map);
    int index = clips.getNumChildren();
    for (int i = 0; i < clips.getNumChildren(); ++i)
        if (Clip (clips.getChild (i)).getStartSamples (map) > at)
        {
            index = i;
            break;
        }
    clips.addChild (clip, index, um);
}
} // namespace

// ---- Song ------------------------------------------------------------------------------------

juce::Result SongEditor::setTempo (double bpm)
{
    if (! canEdit()) return juce::Result::fail ("This song is read-only.");
    if (! (bpm >= 20.0 && bpm <= 999.0)) return juce::Result::fail ("Tempo must be 20 to 999 BPM.");
    ScopedCommand cmd (doc, "Change tempo");
    auto tempo = list (doc.getTree(), P::tempo, cmd.um());
    if (tempo.getNumChildren() == 0)
    {
        juce::ValueTree p (NodeType::TempoPoint);
        p.setProperty (P::bar, (juce::int64) 1, nullptr);
        tempo.appendChild (p, cmd.um());
    }
    tempo.getChild (0).setProperty (P::bpm, bpm, cmd.um());
    return juce::Result::ok();
}

juce::Result SongEditor::setKey (const juce::String& root, const juce::String& scale)
{
    static const juce::StringArray roots { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (! canEdit()) return juce::Result::fail ("This song is read-only.");
    if (! roots.contains (root)) return juce::Result::fail ("Unknown key root: " + root);
    if (scale.isEmpty()) return juce::Result::fail ("No scale given.");
    ScopedCommand cmd (doc, "Change key");
    auto key = doc.getTree().getChildWithName (NodeType::Key);
    if (! key.isValid())
    {
        key = juce::ValueTree (NodeType::Key);
        doc.getTree().appendChild (key, cmd.um());
    }
    key.setProperty (P::root, root, cmd.um()).setProperty (P::scale, scale, cmd.um());
    return juce::Result::ok();
}

void SongEditor::setPatternLink (bool on)
{
    if (! canEdit()) return;
    ScopedCommand cmd (doc, "Pattern link");
    doc.getTree().setProperty (P::patternLink, on, cmd.um());
}

void SongEditor::setPlayMode (PlayMode m)
{
    if (! canEdit()) return;
    ScopedCommand cmd (doc, "Pattern / Song mode");
    doc.getTree().setProperty (P::playMode, toString (m), cmd.um());
}

void SongEditor::setLoop (juce::int64 startTick, juce::int64 endTick, bool enabled)
{
    if (! canEdit() || endTick <= startTick) return;
    ScopedCommand cmd (doc, "Loop range");
    auto loop = doc.getTree().getChildWithName (NodeType::Loop);
    if (! loop.isValid())
    {
        loop = juce::ValueTree (NodeType::Loop);
        doc.getTree().appendChild (loop, cmd.um());
    }
    loop.setProperty (P::enabled, enabled, cmd.um())
        .setProperty (P::start, startTick, cmd.um())
        .setProperty (P::end, endTick, cmd.um());
}

void SongEditor::setPunch (juce::int64 startTick, juce::int64 endTick, bool enabled)
{
    if (! canEdit() || endTick <= startTick) return;
    ScopedCommand cmd (doc, enabled ? "Punch markers" : "Punch off");
    auto punch = doc.getTree().getChildWithName (NodeType::Punch);
    if (! punch.isValid())
    {
        punch = juce::ValueTree (NodeType::Punch);
        // Saved right after the loop (Spec 2 key order comes from the schema, not the tree).
        doc.getTree().appendChild (punch, cmd.um());
    }
    punch.setProperty (P::enabled, enabled, cmd.um())
         .setProperty (P::start, startTick, cmd.um())
         .setProperty (P::end, endTick, cmd.um());
}

juce::String SongEditor::addMarker (juce::int64 tick, const juce::String& name)
{
    if (! canEdit()) return {};
    ScopedCommand cmd (doc, "Add marker");
    auto markers = list (doc.getTree(), P::markers, cmd.um());
    juce::int64 number = 0;
    for (auto m : markers)
        number = juce::jmax (number, (juce::int64) m[P::number]);
    ++number;

    juce::ValueTree m (NodeType::Marker);
    m.setProperty (P::id, Ids::make (IdPrefix::marker), nullptr)
     .setProperty (P::number, number, nullptr)
     .setProperty (P::name, name.isNotEmpty() ? name : "Marker " + juce::String (number), nullptr)
     .setProperty (P::tick, tick, nullptr);

    int index = markers.getNumChildren();
    for (int i = 0; i < markers.getNumChildren(); ++i)
        if ((juce::int64) markers.getChild (i)[P::tick] > tick) { index = i; break; }
    markers.addChild (m, index, cmd.um());
    return m[P::id];
}

void SongEditor::removeMarker (const juce::String& markerId)
{
    if (! canEdit()) return;
    auto m = song().findById (markerId);
    if (! m.hasType (NodeType::Marker)) return;
    ScopedCommand cmd (doc, "Delete marker");
    m.getParent().removeChild (m, cmd.um());
}

// ---- Tracks ----------------------------------------------------------------------------------

juce::String SongEditor::addTrack (TrackType type, const juce::String& name, BusKind busKind)
{
    if (! canEdit() || type == TrackType::master || busKind == BusKind::mix)
        return {};
    if (type == TrackType::bus && busKind == BusKind::none)
        busKind = BusKind::plain;
    if (type != TrackType::bus)
        busKind = BusKind::none;

    ScopedCommand cmd (doc, "Add track");
    auto* um = cmd.um();
    juce::ValueTree t (NodeType::Track);
    t.setProperty (P::id, Ids::make (IdPrefix::track), nullptr)
     .setProperty (P::type, toString (type), nullptr)
     .setProperty (P::name, name, nullptr)
     .setProperty (P::color, nextColour(), nullptr)
     .setProperty (P::group, juce::var(), nullptr);
    if (busKind != BusKind::none)
        t.setProperty (P::busKind, toString (busKind), nullptr);
    if (busKind == BusKind::fx || busKind == BusKind::cue)
        t.setProperty (P::sendsPreFader, busKind == BusKind::cue, nullptr); // FX: post, cue: pre (Spec 10)

    auto mix = song().getMixBus();
    t.setProperty (P::input, "", nullptr)
     .setProperty (P::output, busKind == BusKind::cue ? juce::String ("out3+4") : mix.getId(), nullptr)
     .setProperty (P::armed, false, nullptr)
     .setProperty (P::monitor, "auto", nullptr)
     .setProperty (P::mute, false, nullptr)
     .setProperty (P::solo, false, nullptr);

    if (type == TrackType::instrument)
    {
        juce::ValueTree inst (NodeType::Instrument);
        inst.copyPropertiesAndChildrenFrom (newInsert (InsertType::talentShow, 0), nullptr);
        inst.removeProperty (P::slot, nullptr);
        t.appendChild (inst, nullptr);
        t.appendChild (juce::ValueTree (P::rows), nullptr);
    }
    if (type == TrackType::audio || type == TrackType::vocal || type == TrackType::instrument)
    {
        juce::ValueTree lanes (P::lanes), lane (NodeType::Lane);
        lane.setProperty (P::id, Ids::make (IdPrefix::lane), nullptr);
        lane.appendChild (juce::ValueTree (P::clips), nullptr);
        lanes.appendChild (lane, nullptr);
        t.appendChild (lanes, nullptr);
    }
    if (type == TrackType::vocal)
    {
        t.appendChild (juce::ValueTree (P::takes), nullptr);
        t.appendChild (juce::ValueTree (P::comp), nullptr);
    }

    auto strip = newStrip (t, nullptr);
    if (type == TrackType::vocal)
        strip.getChildWithName (P::inserts).appendChild (newInsert (InsertType::vstrip, 0), nullptr);
    t.appendChild (strip, nullptr);
    addFxSendsTo (t, nullptr);

    insertTrack (t, um);
    if (busKind == BusKind::fx || busKind == BusKind::cue)
        addSendToEveryStrip (t, um);
    return t[P::id];
}

juce::Result SongEditor::deleteTrack (const juce::String& trackId)
{
    if (! canEdit()) return juce::Result::fail ("This song is read-only.");
    auto s = song();
    auto track = s.findTrack (trackId);
    if (! track.isValid()) return juce::Result::fail ("No such track.");
    if (track.getType() == TrackType::master || track.getBusKind() == BusKind::mix)
        return juce::Result::fail ("The mix bus and master cannot be deleted.");

    ScopedCommand cmd (doc, "Delete track");
    auto* um = cmd.um();
    const auto mixId = s.getMixBus().getId();
    for (auto& t : s.getTracks())
    {
        if (t.getId() == trackId) continue;
        auto sends = t.state.getChildWithName (NodeType::Strip).getChildWithName (P::sends);
        for (int i = sends.getNumChildren(); --i >= 0;)
            if (sends.getChild (i)[P::target].toString() == trackId)
                sends.removeChild (i, um);
        if (t.getOutput() == trackId)
            t.state.setProperty (P::output, mixId, um);
        if (t.getGroupId() == trackId)
            t.state.setProperty (P::group, juce::var(), um);
    }
    auto patterns = doc.getTree().getChildWithName (P::patterns);
    for (int i = patterns.getNumChildren(); --i >= 0;)
        if (patterns.getChild (i)[P::track].toString() == trackId)
            patterns.removeChild (i, um);
    track.state.getParent().removeChild (track.state, um);
    return juce::Result::ok();
}

juce::String SongEditor::duplicateTrack (const juce::String& trackId)
{
    if (! canEdit()) return {};
    auto s = song();
    auto track = s.findTrack (trackId);
    if (! track.isValid() || track.getType() == TrackType::master || track.getBusKind() == BusKind::mix)
        return {};

    ScopedCommand cmd (doc, "Duplicate track");
    auto* um = cmd.um();
    auto copy = copyWithNewIds (track.state);
    copy.setProperty (P::name, track.getName() + " copy", nullptr);
    const auto newId = copy[P::id].toString();

    // Patterns belong to one track (M2): the copy gets its own copies of them.
    std::map<juce::String, juce::String> patternMap;
    for (auto& p : s.getPatterns())
        if (p.getTrackId() == trackId)
            patternMap[p.getId()] = copyPattern (p.state, newId, um)[P::id].toString();
    remap (copy, patternMap);

    auto tracks = doc.getTree().getChildWithName (P::tracks);
    tracks.addChild (copy, tracks.indexOf (track.state) + 1, um);
    if (track.getBusKind() == BusKind::fx || track.getBusKind() == BusKind::cue)
        addSendToEveryStrip (copy, um);
    return newId;
}

void SongEditor::renameTrack (const juce::String& id, const juce::String& name)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid()) return;
    ScopedCommand cmd (doc, "Rename track");
    t.state.setProperty (P::name, name, cmd.um());
}

void SongEditor::setTrackColour (const juce::String& id, const juce::String& colour)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid()) return;
    ScopedCommand cmd (doc, "Track colour");
    t.state.setProperty (P::color, colour, cmd.um());
}

void SongEditor::setMute (const juce::String& id, bool on)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid()) return;
    ScopedCommand cmd (doc, on ? "Mute" : "Unmute");
    t.state.setProperty (P::mute, on, cmd.um());
}

void SongEditor::setSolo (const juce::String& id, bool on)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid()) return;
    ScopedCommand cmd (doc, on ? "Solo" : "Unsolo");
    t.state.setProperty (P::solo, on, cmd.um());
}

void SongEditor::setArmed (const juce::String& id, bool on)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid() || t.isBus()) return;
    ScopedCommand cmd (doc, on ? "Arm" : "Disarm");
    t.state.setProperty (P::armed, on, cmd.um());
}

void SongEditor::setMonitor (const juce::String& id, const juce::String& mode)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid() || ! juce::StringArray { "auto", "on", "off" }.contains (mode)) return;
    ScopedCommand cmd (doc, "Monitor");
    t.state.setProperty (P::monitor, mode, cmd.um());
}

void SongEditor::setInput (const juce::String& id, const juce::String& input)
{
    auto t = song().findTrack (id);
    if (! canEdit() || ! t.isValid()) return;
    ScopedCommand cmd (doc, "Input");
    t.state.setProperty (P::input, input, cmd.um());
}

juce::Result SongEditor::setOutput (const juce::String& trackId, const juce::String& targetId)
{
    if (! canEdit()) return juce::Result::fail ("This song is read-only.");
    auto s = song();
    auto t = s.findTrack (trackId);
    auto target = s.findTrack (targetId);
    if (! t.isValid() || ! target.isValid() || ! target.isBus())
        return juce::Result::fail ("A track can only output to a bus, a group or the master.");
    if (t.getType() == TrackType::master)
        return juce::Result::fail ("The master goes to the main outputs.");
    if (wouldLoop (trackId, targetId))
        return juce::Result::fail ("That route would make a loop.");
    ScopedCommand cmd (doc, "Output");
    t.state.setProperty (P::output, targetId, cmd.um());
    return juce::Result::ok();
}

juce::String SongEditor::groupTracks (const juce::StringArray& trackIds, const juce::String& name)
{
    if (! canEdit() || trackIds.isEmpty()) return {};
    auto s = song();
    std::vector<Track> members;
    for (auto& id : trackIds)
    {
        auto t = s.findTrack (id);
        if (! t.isValid() || t.getType() == TrackType::master || t.getBusKind() == BusKind::mix)
            return {};
        members.push_back (t);
    }

    ScopedCommand cmd (doc, "Group tracks");
    auto* um = cmd.um();
    const auto groupId = addTrack (TrackType::group, name.isNotEmpty() ? name : "Group");
    auto group = song().findTrack (groupId);
    // Move the group header above the first member.
    auto tracks = doc.getTree().getChildWithName (P::tracks);
    int first = tracks.getNumChildren();
    for (auto& m : members)
        first = juce::jmin (first, tracks.indexOf (m.state));
    tracks.moveChild (tracks.indexOf (group.state), first, um);

    for (auto& m : members)
    {
        m.state.setProperty (P::group, groupId, um);
        m.state.setProperty (P::output, groupId, um);
    }
    return groupId;
}

juce::String SongEditor::addVocalBooth (const juce::String& name, const juce::String& input,
                                        bool withCueBus, bool directMonitoring)
{
    BoothOptions o;
    o.name = name;
    o.input = input;
    o.withCueBus = withCueBus;
    o.directMonitoring = directMonitoring;
    return addVocalBooth (o);
}

juce::String SongEditor::addVocalBooth (const BoothOptions& o)
{
    const auto& name = o.name;
    const auto& input = o.input;
    const bool withCueBus = o.withCueBus, directMonitoring = o.directMonitoring;
    if (! canEdit()) return {};
    ScopedCommand cmd (doc, "Add vocal booth");
    auto* um = cmd.um();

    if (withCueBus)
    {
        bool haveCue = false;
        for (auto& b : song().getFxBuses())
            haveCue = haveCue || b.getBusKind() == BusKind::cue;
        if (! haveCue)
            addTrack (TrackType::bus, "Cue", BusKind::cue);
    }

    const auto id = addTrack (TrackType::vocal, name.isNotEmpty() ? name : "Lead Vox");
    auto t = song().findTrack (id);
    t.state.setProperty (P::input, input, um)
           .setProperty (P::monitor, directMonitoring ? "off" : "auto", um)
           .setProperty (P::armed, o.arm, um);
    if (o.colour.isNotEmpty())
        t.state.setProperty (P::color, o.colour, um);

    // VStrip in slot 1 on the chosen preset: its values replace the defaults, and the preset's
    // name is kept in `extra` so the mixer can show it. "Off" leaves VStrip in place, bypassed.
    auto vstrip = findInsert (id, 0);
    if (vstrip.isValid() && vstrip[P::type].toString() == InsertType::vstrip)
    {
        if (o.vstripParams.getDynamicObject() != nullptr)
            vstrip.setProperty (P::params, o.vstripParams.clone(), um);
        if (o.vstripPreset.isNotEmpty())
        {
            auto* extra = new juce::DynamicObject();
            if (auto* old = vstrip[P::extra].getDynamicObject())
                for (auto& p : old->getProperties()) extra->setProperty (p.name, p.value);
            extra->setProperty ("preset", o.vstripPreset);
            vstrip.setProperty (P::extra, juce::var (extra), um);
        }
        if (o.vstripOff)
            vstrip.setProperty (P::bypass, true, um);
    }
    return id;
}

// ---- Mixer -----------------------------------------------------------------------------------

void SongEditor::setFader (const juce::String& trackId, double db)
{
    auto strip = song().findTrack (trackId).getStrip();
    if (! canEdit() || ! strip.isValid()) return;
    ScopedCommand cmd (doc, "Fader");
    strip.state.setProperty (P::fader, clampLevel (db), cmd.um());
}

void SongEditor::setPan (const juce::String& trackId, double pan)
{
    auto strip = song().findTrack (trackId).getStrip();
    if (! canEdit() || ! strip.isValid()) return;
    ScopedCommand cmd (doc, "Pan");
    strip.state.setProperty (P::pan, juce::jlimit (-1.0, 1.0, pan), cmd.um());
}

void SongEditor::setSendLevel (const juce::String& trackId, const juce::String& sendId, double db)
{
    auto send = song().findTrack (trackId).getStrip().state.getChildWithName (P::sends).getChildWithProperty (P::id, sendId);
    if (! canEdit() || ! send.isValid()) return;
    ScopedCommand cmd (doc, "Send level");
    send.setProperty (P::level, clampLevel (db), cmd.um());
}

void SongEditor::setSendPreFader (const juce::String& trackId, const juce::String& sendId, bool pre)
{
    auto send = song().findTrack (trackId).getStrip().state.getChildWithName (P::sends).getChildWithProperty (P::id, sendId);
    if (! canEdit() || ! send.isValid()) return;
    ScopedCommand cmd (doc, "Send pre/post");
    send.setProperty (P::preFader, pre, cmd.um());
}

juce::String SongEditor::addSend (const juce::String& trackId, const juce::String& targetId, bool sidechainOnly)
{
    auto s = song();
    auto t = s.findTrack (trackId);
    auto target = s.findTrack (targetId);
    // A normal send feeds a bus; a sidechain-only send can feed any strip's plug-in (Spec 10:
    // "a plug-in's sidechain picker lists every strip"), e.g. the kit ducking an 808 track.
    if (! canEdit() || ! t.isValid() || ! target.isValid() || t.getType() == TrackType::master)
        return {};
    if (! sidechainOnly && ! target.isBus())
        return {};
    // A sidechain-only send is not heard on the target, so it cannot make an audible loop,
    // but the graph would still have a cycle; refuse both.
    if (wouldLoop (trackId, targetId))
        return {};
    ScopedCommand cmd (doc, sidechainOnly ? "Sidechain to this" : "Add send");
    juce::ValueTree send (NodeType::Send);
    send.setProperty (P::id, Ids::make (IdPrefix::send), nullptr)
        .setProperty (P::target, targetId, nullptr)
        .setProperty (P::level, sidechainOnly ? 0.0 : -std::numeric_limits<double>::infinity(), nullptr)
        .setProperty (P::preFader, (bool) target.state.getProperty (P::sendsPreFader, false), nullptr)
        .setProperty (P::sidechainOnly, sidechainOnly, nullptr);
    list (t.state.getChildWithName (NodeType::Strip), P::sends, cmd.um()).appendChild (send, cmd.um());
    return send[P::id];
}

void SongEditor::removeSend (const juce::String& trackId, const juce::String& sendId)
{
    auto sends = song().findTrack (trackId).getStrip().state.getChildWithName (P::sends);
    auto send = sends.getChildWithProperty (P::id, sendId);
    if (! canEdit() || ! send.isValid()) return;
    ScopedCommand cmd (doc, "Remove send");
    sends.removeChild (send, cmd.um());
}

juce::String SongEditor::setInsert (const juce::String& trackId, int slot, const juce::String& type)
{
    auto strip = song().findTrack (trackId).getStrip();
    if (! canEdit() || ! strip.isValid() || ! juce::isPositiveAndBelow (slot, insertSlotsPerStrip) || type.isEmpty())
        return {};
    ScopedCommand cmd (doc, "Insert");
    auto* um = cmd.um();
    auto inserts = list (strip.state, P::inserts, um);
    if (auto old = inserts.getChildWithProperty (P::slot, (juce::int64) slot); old.isValid())
        inserts.removeChild (old, um);

    auto ins = newInsert (type, slot);
    int index = inserts.getNumChildren();
    for (int i = 0; i < inserts.getNumChildren(); ++i)
        if ((int) inserts.getChild (i)[P::slot] > slot) { index = i; break; }
    inserts.addChild (ins, index, um);
    return ins[P::id];
}

namespace
{
void applyPluginRef (juce::ValueTree ins, const PluginRef& ref)
{
    ins.setProperty (P::classId, ref.classId, nullptr)
       .setProperty (P::name, ref.name, nullptr)
       .setProperty (P::vendor, ref.vendor, nullptr)
       .setProperty (P::version, ref.version, nullptr);
}
} // namespace

juce::String SongEditor::setInsertPlugin (const juce::String& trackId, int slot, const PluginRef& ref)
{
    if (ref.classId.isEmpty()) return {};
    ScopedCommand cmd (doc, "Insert");
    const auto id = setInsert (trackId, slot, InsertType::vst3);
    if (id.isNotEmpty())
        applyPluginRef (song().findById (id), ref);   // the node is new in this step: no undo of its own
    return id;
}

juce::String SongEditor::setInstrument (const juce::String& trackId, const PluginRef& ref)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || track.getType() != TrackType::instrument) return {};
    ScopedCommand cmd (doc, "Instrument");
    auto* um = cmd.um();
    juce::ValueTree inst (NodeType::Instrument);
    inst.copyPropertiesAndChildrenFrom (newInsert (ref.classId.isEmpty() ? InsertType::talentShow : InsertType::vst3, 0), nullptr);
    inst.removeProperty (P::slot, nullptr);
    if (ref.classId.isNotEmpty())
        applyPluginRef (inst, ref);
    auto old = track.state.getChildWithName (NodeType::Instrument);
    const int index = old.isValid() ? track.state.indexOf (old) : 0;
    if (old.isValid())
        track.state.removeChild (old, um);
    track.state.addChild (inst, index, um);
    return inst[P::id];
}

void SongEditor::setExportSettings (const juce::var& settings)
{
    if (! canEdit()) return;
    song().state.setProperty (P::exportSettings, settings, nullptr);
    doc.markDirty();
}

void SongEditor::removeInsert (const juce::String& trackId, int slot)
{
    auto ins = findInsert (trackId, slot);
    if (! canEdit() || ! ins.isValid()) return;
    ScopedCommand cmd (doc, "Remove insert");
    ins.getParent().removeChild (ins, cmd.um());
}

void SongEditor::moveInsert (const juce::String& trackId, int fromSlot, int toSlot)
{
    auto from = findInsert (trackId, fromSlot);
    if (! canEdit() || ! from.isValid() || fromSlot == toSlot || ! juce::isPositiveAndBelow (toSlot, insertSlotsPerStrip))
        return;
    ScopedCommand cmd (doc, "Move insert");
    auto* um = cmd.um();
    auto inserts = from.getParent();
    if (auto to = findInsert (trackId, toSlot); to.isValid()) // occupied: the two swap
        to.setProperty (P::slot, (juce::int64) fromSlot, um);
    from.setProperty (P::slot, (juce::int64) toSlot, um);

    // Keep the list in slot order so the file reads top to bottom.
    for (int i = 0; i < inserts.getNumChildren(); ++i)
        for (int j = i + 1; j < inserts.getNumChildren(); ++j)
            if ((int) inserts.getChild (j)[P::slot] < (int) inserts.getChild (i)[P::slot])
                inserts.moveChild (j, i, um);
}

void SongEditor::setInsertBypass (const juce::String& trackId, int slot, bool bypass)
{
    auto ins = findInsert (trackId, slot);
    if (! canEdit() || ! ins.isValid()) return;
    ScopedCommand cmd (doc, bypass ? "Bypass" : "Un-bypass");
    ins.setProperty (P::bypass, bypass, cmd.um());
}

void SongEditor::setInsertParam (const juce::String& trackId, int slot, const juce::String& paramId, double value)
{
    auto ins = findInsert (trackId, slot);
    if (! canEdit() || ! ins.isValid() || ! Insert (ins).isBuiltIn()) return;
    ScopedCommand cmd (doc, "Plug-in parameter");
    auto params = ins[P::params].clone(); // a new object, so undo keeps the old one intact
    if (params.getDynamicObject() == nullptr)
        params = juce::var (new juce::DynamicObject());
    params.getDynamicObject()->setProperty (paramId, value);
    ins.setProperty (P::params, params, cmd.um());
}

void SongEditor::setVst3State (const juce::String& insertId, const juce::MemoryBlock& state)
{
    auto ins = song().findById (insertId);
    if (! canEdit() || ! (ins.hasType (NodeType::Insert) || ins.hasType (NodeType::Instrument))) return;
    if (auto* old = ins[P::vst3State].getBinaryData(); old != nullptr && *old == state)
        return;   // unchanged: the song is not marked unsaved
    ins.setProperty (P::vst3State, juce::var (state), nullptr);
    doc.markDirty();
}

// ---- Patterns and rows -----------------------------------------------------------------------

juce::String SongEditor::addPattern (const juce::String& trackId, const juce::String& name)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || track.getType() != TrackType::instrument) return {};
    ScopedCommand cmd (doc, "New pattern");
    juce::ValueTree p (NodeType::Pattern);
    p.setProperty (P::id, Ids::make (IdPrefix::pattern), nullptr)
     .setProperty (P::name, name.isNotEmpty() ? name : nextPatternName ("Beat"), nullptr)
     .setProperty (P::track, trackId, nullptr)
     .setProperty (P::color, Colours::accents[(int) song().getPatterns().size() % Colours::accents.size()], nullptr)
     .setProperty (P::lengthTicks, song().getTempoMap().ticksPerBar(), nullptr)
     .setProperty (P::stepTicks, ticksPerQuarter / 4, nullptr) // 16 steps per bar (Spec 6)
     .setProperty (P::swing, 0.0, nullptr);
    p.appendChild (juce::ValueTree (P::notes), nullptr);
    list (doc.getTree(), P::patterns, cmd.um()).appendChild (p, cmd.um());
    return p[P::id];
}

juce::String SongEditor::clonePattern (const juce::String& patternId)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return {};
    ScopedCommand cmd (doc, "Clone pattern");
    return copyPattern (p.state, {}, cmd.um())[P::id];
}

void SongEditor::renamePattern (const juce::String& patternId, const juce::String& name)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid() || name.trim().isEmpty()) return;
    ScopedCommand cmd (doc, "Rename pattern");
    p.state.setProperty (P::name, name.trim(), cmd.um());
}

juce::Result SongEditor::setPatternBars (const juce::String& patternId, int bars)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return juce::Result::fail ("No such pattern.");
    if (bars < 1 || bars > 16) return juce::Result::fail ("Patterns are 1 to 16 bars.");
    ScopedCommand cmd (doc, "Pattern length");
    const auto oldLength = p.getLengthTicks();
    const auto newLength = (juce::int64) bars * song().getTempoMap().ticksPerBar();
    p.state.setProperty (P::lengthTicks, newLength, cmd.um());
    // Clips that were exactly one pattern long stay exactly one pattern long.
    for (auto& t : song().getTracks())
        for (auto& lane : t.getLanes())
            for (auto& c : lane.getClips())
                if (c.getSource() == patternId && c.getLength() == oldLength && c.getOffset() == 0)
                    c.state.setProperty (P::length, newLength, cmd.um());
    return juce::Result::ok();
}

juce::Result SongEditor::doublePattern (const juce::String& patternId)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return juce::Result::fail ("No such pattern.");
    const auto bar = song().getTempoMap().ticksPerBar();
    const auto oldLength = p.getLengthTicks();
    if (oldLength * 2 > 16 * bar) return juce::Result::fail ("Patterns are at most 16 bars.");

    ScopedCommand cmd (doc, "Double pattern");
    auto notes = list (p.state, P::notes, cmd.um());
    const int n = notes.getNumChildren();
    for (int i = 0; i < n; ++i)
    {
        auto copy = notes.getChild (i).createCopy();
        copy.setProperty (P::tick, (juce::int64) copy[P::tick] + oldLength, nullptr);
        notes.appendChild (copy, cmd.um());
    }
    setPatternBars (patternId, (int) (oldLength * 2 / bar));
    return juce::Result::ok();
}

void SongEditor::deletePattern (const juce::String& patternId)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return;
    ScopedCommand cmd (doc, "Delete pattern");
    for (auto& t : song().getTracks())
        for (auto& lane : t.getLanes())
            for (auto& c : lane.getClips())
                if (c.getSource() == patternId)
                    c.state.getParent().removeChild (c.state, cmd.um());
    p.state.getParent().removeChild (p.state, cmd.um());
}

juce::String SongEditor::addRow (const juce::String& trackId, const juce::String& name, RowKind kind,
                                 const juce::String& padTarget, int rootNote)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || track.getType() != TrackType::instrument) return {};
    ScopedCommand cmd (doc, "Add row");
    juce::ValueTree r (NodeType::Row);
    r.setProperty (P::id, Ids::make (IdPrefix::row), nullptr)
     .setProperty (P::name, name, nullptr)
     .setProperty (P::kind, toString (kind), nullptr)
     .setProperty (P::target, padTarget, nullptr)
     .setProperty (P::root, (juce::int64) juce::jlimit (0, 127, rootNote), nullptr)
     .setProperty (P::color, juce::var(), nullptr)
     .setProperty (P::mute, false, nullptr)
     .setProperty (P::solo, false, nullptr);
    list (track.state, P::rows, cmd.um()).appendChild (r, cmd.um());
    return r[P::id];
}

void SongEditor::deleteRow (const juce::String& trackId, const juce::String& rowId)
{
    auto track = song().findTrack (trackId);
    auto row = track.state.getChildWithName (P::rows).getChildWithProperty (P::id, rowId);
    if (! canEdit() || ! row.isValid()) return;
    ScopedCommand cmd (doc, "Delete row");
    for (auto& p : song().getPatterns())
    {
        if (p.getTrackId() != trackId) continue;
        auto notes = p.state.getChildWithName (P::notes);
        for (int i = notes.getNumChildren(); --i >= 0;)
            if (notes.getChild (i)[P::row].toString() == rowId)
                notes.removeChild (i, cmd.um());
    }
    row.getParent().removeChild (row, cmd.um());
}

void SongEditor::setStep (const juce::String& patternId, const juce::String& rowId, int step, bool on, int velocity)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid() || step < 0) return;
    const auto stepTicks = juce::jmax<juce::int64> (1, p.getStepTicks());
    const auto tick = (juce::int64) step * stepTicks;
    if (tick >= p.getLengthTicks()) return;

    auto notes = p.state.getChildWithName (P::notes);
    std::vector<int> existing;
    for (int i = 0; i < notes.getNumChildren(); ++i)
    {
        const auto t = (juce::int64) notes.getChild (i)[P::tick];
        if (notes.getChild (i)[P::row].toString() == rowId && t >= tick && t < tick + stepTicks)
            existing.push_back (i);
    }

    if (on == ! existing.empty()) return;
    ScopedCommand cmd (doc, on ? "Step on" : "Step off");
    if (on)
        addNote (patternId, rowId, tick, stepTicks, velocity);
    else
        for (auto it = existing.rbegin(); it != existing.rend(); ++it)
            notes.removeChild (*it, cmd.um());
}

void SongEditor::addNote (const juce::String& patternId, const juce::String& rowId, juce::int64 tick,
                          juce::int64 lengthTicks, int velocity, int note, bool slide)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid() || tick < 0 || lengthTicks <= 0) return;
    auto row = song().findTrack (p.getTrackId()).state.getChildWithName (P::rows).getChildWithProperty (P::id, rowId);
    if (! row.isValid()) return; // rows belong to the pattern's own track

    ScopedCommand cmd (doc, "Add note");
    juce::ValueTree n (NodeType::Note);
    n.setProperty (P::row, rowId, nullptr)
     .setProperty (P::tick, tick, nullptr)
     .setProperty (P::lengthTicks, lengthTicks, nullptr)
     .setProperty (P::velocity, (juce::int64) juce::jlimit (1, 127, velocity), nullptr);
    if (Row (row).getKind() == RowKind::note)
    {
        n.setProperty (P::note, (juce::int64) juce::jlimit (0, 127, note >= 0 ? note : Row (row).getRoot()), nullptr)
         .setProperty (P::slide, slide, nullptr);
    }

    auto notes = list (p.state, P::notes, cmd.um());
    int index = notes.getNumChildren();
    for (int i = 0; i < notes.getNumChildren(); ++i)
        if ((juce::int64) notes.getChild (i)[P::tick] > tick) { index = i; break; }
    notes.addChild (n, index, cmd.um());
}

void SongEditor::removeNote (const juce::String& patternId, int noteIndex)
{
    auto notes = song().findPattern (patternId).state.getChildWithName (P::notes);
    if (! canEdit() || ! juce::isPositiveAndBelow (noteIndex, notes.getNumChildren())) return;
    ScopedCommand cmd (doc, "Delete note");
    notes.removeChild (noteIndex, cmd.um());
}

NoteData NoteData::from (const Note& n)
{
    NoteData d;
    d.row = n.getRow();
    d.tick = n.getTick();
    d.length = n.getLengthTicks();
    d.velocity = n.getVelocity();
    d.note = n.hasNote() ? n.getNote() : -1;
    d.slide = n.getSlide();
    return d;
}

juce::ValueTree SongEditor::findRow (const juce::String& trackId, const juce::String& rowId) const
{
    return song().findTrack (trackId).state.getChildWithName (P::rows).getChildWithProperty (P::id, rowId);
}

juce::Result SongEditor::setPatternStepTicks (const juce::String& patternId, juce::int64 stepTicks)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return juce::Result::fail ("No such pattern.");
    if (stepTicks != 120 && stepTicks != 160 && stepTicks != 240 && stepTicks != 480)
        return juce::Result::fail ("Steps are 1/8, 1/16, 1/32 or 1/16 triplets.");
    if (p.getStepTicks() == stepTicks) return juce::Result::ok();
    ScopedCommand cmd (doc, "Step size");
    p.state.setProperty (P::stepTicks, stepTicks, cmd.um());
    return juce::Result::ok();
}

void SongEditor::setPatternSwing (const juce::String& patternId, double percent)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid()) return;
    ScopedCommand cmd (doc, "Swing");
    p.state.setProperty (P::swing, juce::jlimit (0.0, 100.0, percent), cmd.um());
}

void SongEditor::renameRow (const juce::String& trackId, const juce::String& rowId, const juce::String& name)
{
    auto row = findRow (trackId, rowId);
    if (! canEdit() || ! row.isValid() || name.trim().isEmpty()) return;
    ScopedCommand cmd (doc, "Rename row");
    row.setProperty (P::name, name.trim(), cmd.um());
}

void SongEditor::setRowMute (const juce::String& trackId, const juce::String& rowId, bool on)
{
    auto row = findRow (trackId, rowId);
    if (! canEdit() || ! row.isValid()) return;
    ScopedCommand cmd (doc, on ? "Mute row" : "Unmute row");
    row.setProperty (P::mute, on, cmd.um());
}

void SongEditor::setRowSolo (const juce::String& trackId, const juce::String& rowId, bool on)
{
    auto row = findRow (trackId, rowId);
    if (! canEdit() || ! row.isValid()) return;
    ScopedCommand cmd (doc, on ? "Solo row" : "Unsolo row");
    row.setProperty (P::solo, on, cmd.um());
}

void SongEditor::setRowKind (const juce::String& trackId, const juce::String& rowId, RowKind kind)
{
    auto row = findRow (trackId, rowId);
    if (! canEdit() || ! row.isValid() || Row (row).getKind() == kind) return;
    ScopedCommand cmd (doc, kind == RowKind::note ? "Make note row" : "Make hit row");
    row.setProperty (P::kind, toString (kind), cmd.um());
    const auto root = (juce::int64) Row (row).getRoot();
    for (auto& p : song().getPatterns())
    {
        if (p.getTrackId() != trackId) continue;
        for (auto n : p.state.getChildWithName (P::notes))
        {
            if (n[P::row].toString() != rowId) continue;
            if (kind == RowKind::note)
            {
                n.setProperty (P::note, root, cmd.um());
                n.setProperty (P::slide, false, cmd.um());
            }
            else
            {
                n.removeProperty (P::note, cmd.um());
                n.removeProperty (P::slide, cmd.um());
            }
        }
    }
}

void SongEditor::setRowTarget (const juce::String& trackId, const juce::String& rowId, const juce::String& pad, int rootNote)
{
    auto row = findRow (trackId, rowId);
    if (! canEdit() || ! row.isValid()) return;
    ScopedCommand cmd (doc, "Change row sound");
    row.setProperty (P::target, pad, cmd.um());
    row.setProperty (P::root, (juce::int64) juce::jlimit (0, 127, rootNote), cmd.um());
}

void SongEditor::setInstrumentPad (const juce::String& trackId, const juce::String& pad, const juce::var& entry)
{
    auto inst = song().findTrack (trackId).getInstrument();
    if (! canEdit() || ! inst.isValid() || pad.isEmpty()) return;
    // A fresh object, so the old value stays intact for undo.
    auto* e = new juce::DynamicObject();
    auto* pads = new juce::DynamicObject();
    const auto extra = inst.getExtra();
    if (auto* old = extra.getDynamicObject())
        for (auto& prop : old->getProperties())
            e->setProperty (prop.name, prop.value);
    if (auto* old = extra.getProperty ("pads", {}).getDynamicObject())
        for (auto& prop : old->getProperties())
            pads->setProperty (prop.name, prop.value);
    if (entry.isVoid()) pads->removeProperty (pad);
    else pads->setProperty (pad, entry);
    e->setProperty ("pads", juce::var (pads));
    ScopedCommand cmd (doc, "Pad sound");
    inst.state.setProperty (P::extra, juce::var (e), cmd.um());
}

void SongEditor::writeNote (juce::ValueTree n, const NoteData& d, const Pattern& p, juce::UndoManager* um)
{
    const auto len = juce::jmax<juce::int64> (1, p.getLengthTicks());
    const auto tick = juce::jlimit<juce::int64> (0, len - 1, d.tick);
    const auto length = juce::jlimit<juce::int64> (1, len - tick, d.length);
    auto row = findRow (p.getTrackId(), d.row);
    n.setProperty (P::row, d.row, um)
     .setProperty (P::tick, tick, um)
     .setProperty (P::lengthTicks, length, um)
     .setProperty (P::velocity, (juce::int64) juce::jlimit (1, 127, d.velocity), um);
    if (Row (row).getKind() == RowKind::note)
    {
        n.setProperty (P::note, (juce::int64) juce::jlimit (0, 127, d.note >= 0 ? d.note : Row (row).getRoot()), um)
         .setProperty (P::slide, d.slide, um);
    }
}

namespace
{
struct ByTick
{
    static int compareElements (const juce::ValueTree& a, const juce::ValueTree& b)
    {
        const auto ta = (juce::int64) a[P::tick], tb = (juce::int64) b[P::tick];
        return ta < tb ? -1 : (ta > tb ? 1 : 0);
    }
};
} // namespace

std::vector<int> SongEditor::sortNotes (juce::ValueTree notes, const std::vector<juce::ValueTree>& follow, juce::UndoManager* um)
{
    bool sorted = true;
    for (int i = 1; i < notes.getNumChildren() && sorted; ++i)
        sorted = ByTick::compareElements (notes.getChild (i - 1), notes.getChild (i)) <= 0;
    if (! sorted)
    {
        ByTick cmp;
        notes.sort (cmp, um, true);
    }
    std::vector<int> out;
    for (auto& t : follow) out.push_back (notes.indexOf (t));
    return out;
}

std::vector<int> SongEditor::addNotes (const juce::String& patternId, const std::vector<NoteData>& data)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid() || data.empty()) return {};
    ScopedCommand cmd (doc, data.size() == 1 ? "Add note" : "Add notes");
    auto notes = list (p.state, P::notes, cmd.um());
    std::vector<juce::ValueTree> made;
    for (auto& d : data)
    {
        if (! findRow (p.getTrackId(), d.row).isValid()) { made.push_back ({}); continue; }
        juce::ValueTree n (NodeType::Note);
        writeNote (n, d, p, nullptr);
        notes.appendChild (n, cmd.um());
        made.push_back (n);
    }
    return sortNotes (notes, made, cmd.um());
}

std::vector<int> SongEditor::updateNotes (const juce::String& patternId, const std::vector<int>& indices, const std::vector<NoteData>& data)
{
    auto p = song().findPattern (patternId);
    if (! canEdit() || ! p.isValid() || indices.size() != data.size() || indices.empty()) return {};
    auto notes = p.state.getChildWithName (P::notes);
    std::vector<juce::ValueTree> follow;
    for (int i : indices) follow.push_back (notes.getChild (i));
    ScopedCommand cmd (doc, indices.size() == 1 ? "Edit note" : "Edit notes");
    for (size_t k = 0; k < follow.size(); ++k)
        if (follow[k].isValid() && findRow (p.getTrackId(), data[k].row).isValid())
            writeNote (follow[k], data[k], p, cmd.um());
    return sortNotes (notes, follow, cmd.um());
}

void SongEditor::removeNotes (const juce::String& patternId, std::vector<int> indices)
{
    auto notes = song().findPattern (patternId).state.getChildWithName (P::notes);
    if (! canEdit() || ! notes.isValid() || indices.empty()) return;
    std::sort (indices.begin(), indices.end());
    indices.erase (std::unique (indices.begin(), indices.end()), indices.end());
    ScopedCommand cmd (doc, indices.size() == 1 ? "Delete note" : "Delete notes");
    for (auto it = indices.rbegin(); it != indices.rend(); ++it)
        if (juce::isPositiveAndBelow (*it, notes.getNumChildren()))
            notes.removeChild (*it, cmd.um());
}

// ---- Clips -----------------------------------------------------------------------------------

juce::String SongEditor::addPatternClip (const juce::String& laneId, const juce::String& patternId, juce::int64 startTick)
{
    auto s = song();
    auto lane = s.findById (laneId);
    auto p = s.findPattern (patternId);
    if (! canEdit() || ! lane.hasType (NodeType::Lane) || ! p.isValid() || startTick < 0) return {};
    if (trackOf (lane)[P::id].toString() != p.getTrackId()) return {}; // M2: clips stay on the pattern's track

    ScopedCommand cmd (doc, "Add pattern clip");
    juce::ValueTree c (NodeType::Clip);
    c.setProperty (P::id, Ids::make (IdPrefix::clip), nullptr)
     .setProperty (P::kind, toString (ClipKind::pattern), nullptr)
     .setProperty (P::lock, toString (LockMode::beat), nullptr)
     .setProperty (P::start, startTick, nullptr)
     .setProperty (P::length, p.getLengthTicks(), nullptr)
     .setProperty (P::source, patternId, nullptr)
     .setProperty (P::offset, (juce::int64) 0, nullptr)
     .setProperty (P::gain, 0.0, nullptr)
     .setProperty (P::muted, false, nullptr);
    insertClipSorted (list (lane, P::clips, cmd.um()), c, s.getTempoMap(), cmd.um());
    return c[P::id];
}

juce::String SongEditor::addAudioClip (const juce::String& laneId, const juce::String& audioId, juce::int64 start, LockMode lock)
{
    auto s = song();
    auto lane = s.findById (laneId);
    auto audio = s.findAudioFile (audioId);
    if (! canEdit() || ! lane.hasType (NodeType::Lane) || ! audio.isValid() || start < 0) return {};

    ScopedCommand cmd (doc, "Add audio clip");
    juce::ValueTree c (NodeType::Clip);
    c.setProperty (P::id, Ids::make (IdPrefix::clip), nullptr)
     .setProperty (P::kind, toString (ClipKind::audio), nullptr)
     .setProperty (P::lock, toString (lock), nullptr)
     .setProperty (P::start, start, nullptr)
     .setProperty (P::length, audio.getLength(), nullptr)
     .setProperty (P::source, audioId, nullptr)
     .setProperty (P::offset, (juce::int64) 0, nullptr)
     .setProperty (P::gain, 0.0, nullptr)
     .setProperty (P::muted, false, nullptr);
    c.appendChild (makeFade (NodeType::FadeIn), nullptr);
    c.appendChild (makeFade (NodeType::FadeOut), nullptr);
    insertClipSorted (list (lane, P::clips, cmd.um()), c, s.getTempoMap(), cmd.um());
    return c[P::id];
}

juce::String SongEditor::duplicateClip (const juce::String& clipId, juce::int64 newStart)
{
    auto s = song();
    auto clip = s.findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip) || newStart < 0) return {};

    ScopedCommand cmd (doc, "Duplicate clip");
    auto copy = copyWithNewIds (clip);
    copy.setProperty (P::start, newStart, nullptr);
    if (Clip (clip).getKind() == ClipKind::pattern && ! s.isPatternLinkOn())
    {
        auto pattern = s.findPattern (Clip (clip).getSource());
        if (pattern.isValid())
            copy.setProperty (P::source, copyPattern (pattern.state, {}, cmd.um())[P::id], nullptr);
    }
    insertClipSorted (clip.getParent(), copy, s.getTempoMap(), cmd.um());
    return copy[P::id];
}

juce::String SongEditor::makeUnique (const juce::String& clipId)
{
    auto s = song();
    auto clip = s.findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip) || Clip (clip).getKind() != ClipKind::pattern) return {};
    auto pattern = s.findPattern (Clip (clip).getSource());
    if (! pattern.isValid()) return {};
    ScopedCommand cmd (doc, "Make unique");
    const auto newId = copyPattern (pattern.state, {}, cmd.um())[P::id].toString();
    clip.setProperty (P::source, newId, cmd.um());
    return newId;
}

juce::Result SongEditor::moveClip (const juce::String& clipId, juce::int64 newStart, const juce::String& newLaneId)
{
    auto s = song();
    auto clip = s.findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip) || newStart < 0) return juce::Result::fail ("Cannot move that clip.");
    auto lane = newLaneId.isNotEmpty() ? s.findById (newLaneId) : clip.getParent().getParent();
    if (! lane.hasType (NodeType::Lane)) return juce::Result::fail ("No such lane.");
    if (Clip (clip).getKind() == ClipKind::pattern && trackOf (lane) != trackOf (clip))
        return juce::Result::fail ("A pattern clip stays on its own track.");

    ScopedCommand cmd (doc, "Move clip");
    clip.getParent().removeChild (clip, cmd.um());
    clip.setProperty (P::start, newStart, cmd.um());
    insertClipSorted (list (lane, P::clips, cmd.um()), clip, s.getTempoMap(), cmd.um());
    return juce::Result::ok();
}

void SongEditor::setClipBounds (const juce::String& clipId, juce::int64 start, juce::int64 length, juce::int64 offset)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip) || start < 0 || length <= 0 || offset < 0) return;
    ScopedCommand cmd (doc, "Trim clip");
    auto lane = clip.getParent();
    lane.removeChild (clip, cmd.um());
    clip.setProperty (P::start, start, cmd.um())
        .setProperty (P::length, length, cmd.um())
        .setProperty (P::offset, offset, cmd.um());
    insertClipSorted (lane, clip, song().getTempoMap(), cmd.um());
}

void SongEditor::setClipLock (const juce::String& clipId, LockMode mode)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip)) return;
    Clip c (clip);
    if (c.getKind() == ClipKind::pattern || c.getLock() == mode) return; // pattern clips are always beat-locked
    ScopedCommand cmd (doc, "Lock mode");
    const auto map = song().getTempoMap();
    const auto start = mode == LockMode::time ? map.ticksToSamples (c.getStart()) : map.samplesToTicks (c.getStart());
    clip.setProperty (P::lock, toString (mode), cmd.um()).setProperty (P::start, start, cmd.um());
}

void SongEditor::setClipGain (const juce::String& clipId, double db)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip)) return;
    ScopedCommand cmd (doc, "Clip gain");
    clip.setProperty (P::gain, clampLevel (db), cmd.um());
}

void SongEditor::setClipMuted (const juce::String& clipId, bool muted)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip)) return;
    ScopedCommand cmd (doc, muted ? "Mute clip" : "Unmute clip");
    clip.setProperty (P::muted, muted, cmd.um());
}

void SongEditor::setFade (const juce::String& clipId, bool fadeIn, juce::int64 lengthSamples, double curve, bool manual)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip) || Clip (clip).getKind() != ClipKind::audio) return;
    ScopedCommand cmd (doc, "Fade");
    const auto& type = fadeIn ? NodeType::FadeIn : NodeType::FadeOut;
    auto fade = clip.getChildWithName (type);
    if (! fade.isValid())
    {
        fade = makeFade (type);
        clip.appendChild (fade, cmd.um());
    }
    fade.setProperty (P::length, juce::jlimit<juce::int64> (0, Clip (clip).getLength(), lengthSamples), cmd.um())
        .setProperty (P::curve, juce::jlimit (-1.0, 1.0, curve), cmd.um())
        .setProperty (P::manual, manual, cmd.um());
}

void SongEditor::deleteClip (const juce::String& clipId)
{
    auto clip = song().findById (clipId);
    if (! canEdit() || ! clip.hasType (NodeType::Clip)) return;
    ScopedCommand cmd (doc, "Delete clip");
    clip.getParent().removeChild (clip, cmd.um());
}

// ---- Audio pool, takes and comps -------------------------------------------------------------

juce::String SongEditor::addAudioFile (const RecordedFile& f)
{
    if (! canEdit() || f.file.isEmpty()) return {};
    ScopedCommand cmd (doc, "Import audio");
    juce::ValueTree a (NodeType::AudioFile);
    a.setProperty (P::id, Ids::make (IdPrefix::audioFile), nullptr)
     .setProperty (P::file, f.file.replaceCharacter ('\\', '/'), nullptr)
     .setProperty (P::hash, f.hash, nullptr)
     .setProperty (P::sampleRate, (juce::int64) song().getSampleRate(), nullptr)
     .setProperty (P::channels, (juce::int64) f.channels, nullptr)
     .setProperty (P::length, f.length, nullptr);
    list (doc.getTree(), P::audioPool, cmd.um()).appendChild (a, cmd.um());
    return a[P::id];
}

bool SongEditor::relinkAudioFile (const juce::String& audioId, const RecordedFile& f)
{
    auto a = song().findAudioFile (audioId);
    if (! canEdit() || ! a.isValid() || f.file.isEmpty()) return false;
    ScopedCommand cmd (doc, "Convert audio to the song's rate");
    auto t = a.state;
    t.setProperty (P::file, f.file.replaceCharacter ('\\', '/'), cmd.um());
    t.setProperty (P::hash, f.hash, cmd.um());
    t.setProperty (P::sampleRate, (juce::int64) song().getSampleRate(), cmd.um());
    t.setProperty (P::channels, (juce::int64) f.channels, cmd.um());
    t.setProperty (P::length, f.length, cmd.um());
    t.removeProperty (P::missing, cmd.um());
    return true;
}

juce::String SongEditor::allocatePass (int* passNumber)
{
    // Not an undo step: pass numbers name files, and a name is never reused (Spec 2).
    const auto n = (int) (juce::int64) doc.getTree()[P::passCount] + 1;
    doc.getTree().setProperty (P::passCount, (juce::int64) n, nullptr);
    if (passNumber != nullptr)
        *passNumber = n;
    return Ids::make (IdPrefix::pass);
}

juce::StringArray SongEditor::recordPass (const juce::String& trackId, const RecordedFile& file,
                                          const std::vector<TakeRange>& ranges, const juce::String& passId)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || ranges.empty() || ! (track.getType() == TrackType::vocal || track.getType() == TrackType::audio))
        return {};

    ScopedCommand cmd (doc, "Record");
    auto* um = cmd.um();
    const auto audioId = addAudioFile (file);
    juce::StringArray takeIds;

    if (track.getType() == TrackType::audio)
    {
        // Audio tracks have no take lanes: the last range becomes a time-locked clip on the first lane.
        auto lanes = track.getLanes();
        if (lanes.empty()) return {};
        const auto& r = ranges.back();
        const auto clipId = addAudioClip (lanes.front().getId(), audioId, r.start, LockMode::time);
        setClipBounds (clipId, r.start, r.length, r.offset);
        takeIds.add (clipId);
        return takeIds;
    }

    auto takes = list (track.state, P::takes, um);
    auto comp = track.getComp();
    const auto created = juce::Time::getCurrentTime().toISO8601 (true);
    for (auto& r : ranges)
    {
        if (r.length <= 0) continue;
        juce::ValueTree t (NodeType::Take);
        t.setProperty (P::id, Ids::make (IdPrefix::take), nullptr)
         .setProperty (P::audio, audioId, nullptr)
         .setProperty (P::pass, passId, nullptr)
         .setProperty (P::start, r.start, nullptr)
         .setProperty (P::offset, r.offset, nullptr)
         .setProperty (P::length, r.length, nullptr)
         .setProperty (P::rating, (juce::int64) 0, nullptr)
         .setProperty (P::color, Colours::accents[takes.getNumChildren() % Colours::accents.size()], nullptr)
         .setProperty (P::created, created, nullptr);
        takes.appendChild (t, um);
        takeIds.add (t[P::id]);
        comp = Comp::assign (comp, r.start, r.length, t[P::id]); // the new pass wins its range
    }
    writeComp (track.state, comp, um);
    return takeIds;
}

void SongEditor::swipeComp (const juce::String& trackId, juce::int64 start, juce::int64 length, const juce::String& takeId)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || track.getType() != TrackType::vocal || length <= 0) return;
    if (takeId.isNotEmpty() && ! track.state.getChildWithName (P::takes).getChildWithProperty (P::id, takeId).isValid())
        return;
    ScopedCommand cmd (doc, "Comp");
    writeComp (track.state, Comp::assign (track.getComp(), start, length, takeId), cmd.um());
}

void SongEditor::moveCompBoundary (const juce::String& trackId, int index, juce::int64 position)
{
    auto track = song().findTrack (trackId);
    if (! canEdit() || track.getType() != TrackType::vocal) return;
    const auto comp = track.getComp();
    const auto moved = Comp::moveBoundary (comp, (size_t) juce::jmax (0, index), position,
                                           (juce::int64) (0.005 * juce::jmax (1, song().getSampleRate())));
    if (moved == comp) return;
    ScopedCommand cmd (doc, "Move comp boundary");
    writeComp (track.state, moved, cmd.um());
}

void SongEditor::setCompFade (const juce::String& trackId, int index, juce::int64 lengthSamples)
{
    auto track = song().findTrack (trackId);
    auto comp = track.getComp();
    if (! canEdit() || index <= 0 || index >= (int) comp.size()) return;
    const auto maxLen = (juce::int64) juce::jmax (1, song().getSampleRate()); // up to 1 s (X2)
    auto& seg = comp[(size_t) index];
    seg.fade = lengthSamples < 0 ? -1 : juce::jlimit<juce::int64> (0, maxLen, lengthSamples);
    ScopedCommand cmd (doc, "Comp crossfade");
    writeComp (track.state, comp, cmd.um());
}

void SongEditor::renameTake (const juce::String& takeId, const juce::String& name)
{
    auto take = song().findById (takeId);
    if (! canEdit() || ! take.hasType (NodeType::Take)) return;
    ScopedCommand cmd (doc, "Rename take");
    if (name.trim().isEmpty()) take.removeProperty (P::name, cmd.um());
    else take.setProperty (P::name, name.trim(), cmd.um());
}

void SongEditor::rateTake (const juce::String& takeId, int rating)
{
    auto take = song().findById (takeId);
    if (! canEdit() || ! take.hasType (NodeType::Take)) return;
    ScopedCommand cmd (doc, "Rate take");
    take.setProperty (P::rating, (juce::int64) juce::jlimit (0, 5, rating), cmd.um());
}

void SongEditor::setTakeColour (const juce::String& takeId, const juce::String& colour)
{
    auto take = song().findById (takeId);
    if (! canEdit() || ! take.hasType (NodeType::Take)) return;
    ScopedCommand cmd (doc, "Take colour");
    take.setProperty (P::color, colour, cmd.um());
}

void SongEditor::deleteTake (const juce::String& takeId)
{
    auto take = song().findById (takeId);
    if (! canEdit() || ! take.hasType (NodeType::Take)) return;
    auto track = trackOf (take);
    ScopedCommand cmd (doc, "Delete take");
    writeComp (track, Comp::silenceTake (Track (track).getComp(), takeId), cmd.um());
    take.getParent().removeChild (take, cmd.um());
}
} // namespace campus
