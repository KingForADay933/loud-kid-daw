// LKA Campus mixer logic. AGPLv3.
#include "MixerLogic.h"
#include "DuckParams.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace campus::mixer
{
double faderPosToDb (double pos)
{
    if (pos <= 0.001) return -std::numeric_limits<double>::infinity();
    if (pos >= 0.8) return juce::jmin (faderMaxDb, (pos - 0.8) / 0.2 * faderMaxDb);
    return -60.0 * (0.8 - pos) / 0.8;
}

double dbToFaderPos (double db)
{
    if (! std::isfinite (db) || db <= -60.0) return db <= -60.0 && std::isfinite (db) ? 0.0013 : 0.0;
    if (db >= 0.0) return 0.8 + juce::jmin (db, faderMaxDb) / faderMaxDb * 0.2;
    return 0.8 + db / 60.0 * 0.8;
}

juce::String formatDb (double db)
{
    if (! std::isfinite (db) || db < -144.0) return "-inf";
    const double r = std::round (db * 10.0) / 10.0;
    if (std::abs (r) < 0.05) return "0.0";
    return (r > 0 ? "+" : "") + juce::String (r, 1);
}

juce::String panText (double pan)
{
    const int v = juce::roundToInt (juce::jlimit (-1.0, 1.0, pan) * 50.0);
    if (v == 0) return "C";
    return (v < 0 ? "L" : "R") + juce::String (std::abs (v));
}

StripOrder stripOrder (const Song& song)
{
    StripOrder o;
    for (auto& t : song.getTracks())
    {
        if (t.getType() == TrackType::master || t.getBusKind() == BusKind::mix) continue;
        o.scrolling.push_back (t);
    }
    if (auto mix = song.getMixBus(); mix.isValid()) o.pinned.push_back (mix);
    if (auto master = song.getMaster(); master.isValid()) o.pinned.push_back (master);
    return o;
}

bool isSoloSafe (const Track& t)
{
    return t.getType() == TrackType::master || t.getBusKind() == BusKind::mix || t.getBusKind() == BusKind::cue;
}

bool isDeletable (const Track& t)
{
    return t.getType() != TrackType::master && t.getBusKind() != BusKind::mix;
}

juce::String fxLetter (const Song& song, const juce::String& busId)
{
    int i = 0;
    for (auto& b : song.getFxBuses())
    {
        if (b.getId() == busId)
            return juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (i, 25)));
        ++i;
    }
    return {};
}

juce::String sendLabel (const Song& song, const Send& send)
{
    auto target = song.findTrack (send.getTarget());
    const auto name = target.isValid() ? target.getName() : juce::String ("(missing)");
    if (send.isSidechainOnly()) return "SC " + name;
    if (target.getBusKind() == BusKind::fx)
        return fxLetter (song, target.getId()) + " " + name;
    return name;
}

juce::String outputLabel (const Song& song, const Track& t)
{
    const auto out = t.getOutput();
    if (auto target = song.findTrack (out); target.isValid())
        return target.getType() == TrackType::master ? juce::String ("Master") : target.getName();
    if (out.startsWith ("out"))
        return "Main outs " + out.fromFirstOccurrenceOf ("out", false, false).replace ("+", "-");
    return out.isEmpty() ? juce::String ("None") : out;
}

std::vector<Track> outputTargets (const Song& song, const juce::String& fromId)
{
    std::vector<Track> v;
    auto from = song.findTrack (fromId);
    if (! from.isValid() || from.getType() == TrackType::master) return v;
    for (auto& t : song.getTracks())
        if (t.isBus() && t.getId() != fromId && t.getBusKind() != BusKind::cue && ! routeWouldLoop (song, fromId, t.getId()))
            v.push_back (t);
    return v;
}

std::vector<Track> arrowTargets (const Song& song, const juce::String& fromId)
{
    std::vector<Track> v;
    auto from = song.findTrack (fromId);
    if (! from.isValid() || from.getType() == TrackType::master) return v;
    std::set<juce::String> fed { from.getOutput() };
    for (auto& s : from.getStrip().getSends())
        if (! s.isSidechainOnly()) fed.insert (s.getTarget());
    for (auto& t : outputTargets (song, fromId))
        if (! fed.count (t.getId()) && t.getType() != TrackType::master)
            v.push_back (t);
    return v;
}

std::vector<Track> sidechainTargets (const Song& song, const juce::String& fromId)
{
    std::vector<Track> v;
    auto from = song.findTrack (fromId);
    if (! from.isValid() || from.getType() == TrackType::master) return v;
    for (auto& t : song.getTracks())
        if (t.getId() != fromId && ! routeWouldLoop (song, fromId, t.getId()))
            v.push_back (t);
    return v;
}

std::vector<Insert> sidechainInserts (const Track& t)
{
    std::vector<Insert> v;
    for (auto& i : t.getStrip().getInserts())
        if (i.getType() == InsertType::duck)
            v.push_back (i);
    return v;
}

std::vector<Cable> cablesFor (const Song& song, const juce::String& selectedId)
{
    std::vector<Cable> v;
    auto sel = song.findTrack (selectedId);
    if (! sel.isValid()) return v;
    if (song.findTrack (sel.getOutput()).isValid())
        v.push_back ({ selectedId, sel.getOutput(), Cable::Kind::output, 0.0, {}, false });
    for (auto& s : sel.getStrip().getSends())
        v.push_back ({ selectedId, s.getTarget(), s.isSidechainOnly() ? Cable::Kind::sidechain : Cable::Kind::send,
                       s.getLevelDb(), s.getId(), false });
    for (auto& t : song.getTracks())
    {
        if (t.getId() == selectedId) continue;
        if (t.getOutput() == selectedId)
            v.push_back ({ t.getId(), selectedId, Cable::Kind::output, 0.0, {}, true });
        for (auto& s : t.getStrip().getSends())
            if (s.getTarget() == selectedId)
                v.push_back ({ t.getId(), selectedId, s.isSidechainOnly() ? Cable::Kind::sidechain : Cable::Kind::send,
                               s.getLevelDb(), s.getId(), true });
    }
    return v;
}

juce::String addSendAt0dB (SongDocument& doc, const juce::String& fromId, const juce::String& toId)
{
    ScopedCommand cmd (doc, "Add send");
    SongEditor ed (doc);
    // An FX bus's knob is already there, turned down: turn it up instead of adding a second send.
    juce::String id;
    for (auto& s : doc.getSong().findTrack (fromId).getStrip().getSends())
        if (! s.isSidechainOnly() && s.getTarget() == toId) id = s.getId();
    if (id.isEmpty()) id = ed.addSend (fromId, toId, false);
    if (id.isNotEmpty())
        ed.setSendLevel (fromId, id, 0.0);
    return id;
}

juce::String sidechainTo (SongDocument& doc, const juce::String& fromId, const juce::String& toId)
{
    ScopedCommand cmd (doc, "Sidechain to this");
    SongEditor ed (doc);
    const auto id = ed.addSend (fromId, toId, true);
    if (id.isEmpty()) return {};
    auto target = doc.getSong().findTrack (toId);
    if (sidechainInserts (target).empty())
        for (int slot = 0; slot < insertSlotsPerStrip; ++slot)
            if (! target.getStrip().getInsertInSlot (slot).isValid())
            {
                ed.setInsert (toId, slot, InsertType::duck);
                break;
            }
    return id;
}

bool isSidechained (const Song& song, const juce::String& fromId, const juce::String& toId)
{
    auto from = song.findTrack (fromId);
    if (! from.isValid()) return false;
    for (auto& s : from.getStrip().getSends())
        if (s.isSidechainOnly() && s.getTarget() == toId) return true;
    return false;
}

namespace
{
/** A Duck nobody has set up: every setting at its default and no automation lane. */
bool isUntouchedDuck (const Track& t, const Insert& duck)
{
    const auto params = duck.getParams();
    for (auto& p : duckParams)
        if (params.hasProperty (p.id) && std::abs ((double) params[p.id] - p.def) > 1.0e-6)
            return false;
    for (auto& lane : t.getAutomation())
        if (lane.getInsertId() == duck.getId()) return false;
    return true;
}
} // namespace

SidechainRemoval removeSidechain (SongDocument& doc, const juce::String& fromId, const juce::String& toId)
{
    if (! isSidechained (doc.getSong(), fromId, toId)) return SidechainRemoval::none;
    ScopedCommand cmd (doc, "Remove sidechain");
    SongEditor ed (doc);
    for (auto& s : doc.getSong().findTrack (fromId).getStrip().getSends())
        if (s.isSidechainOnly() && s.getTarget() == toId) ed.removeSend (fromId, s.getId());

    auto song = doc.getSong();
    if (isSidechained (song, fromId, toId)) return SidechainRemoval::none;   // the song can't be edited
    for (auto& t : song.getTracks())
        if (isSidechained (song, t.getId(), toId)) return SidechainRemoval::removed;

    auto target = song.findTrack (toId);
    const auto ducks = sidechainInserts (target);
    if (ducks.empty()) return SidechainRemoval::removed;
    // sidechainTo only ever adds one, so two or more are the user's own.
    if (ducks.size() > 1 || ! isUntouchedDuck (target, ducks.front())) return SidechainRemoval::duckKept;
    ed.removeInsert (toId, locateInsert (song, ducks.front().getId()).second);
    return SidechainRemoval::duckRemoved;
}

namespace
{
/** FX and cue buses have a knob on every strip: their sends are turned down, never removed. */
bool isKnobBus (const Track& t) { return t.getBusKind() == BusKind::fx || t.getBusKind() == BusKind::cue; }

/** The normal send from one strip to another that lets sound through (a knob at -inf doesn't). */
Send openSend (const Song& song, const juce::String& fromId, const juce::String& toId)
{
    auto from = song.findTrack (fromId);
    if (from.isValid())
        for (auto& s : from.getStrip().getSends())
            if (! s.isSidechainOnly() && s.getTarget() == toId && std::isfinite (s.getLevelDb())) return s;
    return {};
}

bool canDropOutput (const Track& t)
{
    return t.getType() != TrackType::master && t.getBusKind() != BusKind::mix && t.getBusKind() != BusKind::cue;
}
} // namespace

juce::Result routeOnlyTo (SongDocument& doc, const juce::String& fromId, const juce::String& toId)
{
    ScopedCommand cmd (doc, "Route to this channel only");
    SongEditor ed (doc);
    if (auto r = ed.setOutput (fromId, toId); r.failed()) return r;
    auto song = doc.getSong();
    for (auto& s : song.findTrack (fromId).getStrip().getSends())
    {
        if (s.isSidechainOnly()) continue;
        if (! isKnobBus (song.findTrack (s.getTarget()))) ed.removeSend (fromId, s.getId());
        else if (s.getTarget() == toId) ed.setSendLevel (fromId, s.getId(), -std::numeric_limits<double>::infinity());
    }
    return juce::Result::ok();
}

std::vector<RouteOption> routeOptions (const Song& song, const juce::String& selectedId, const juce::String& otherId)
{
    std::vector<RouteOption> v;
    auto sel = song.findTrack (selectedId), other = song.findTrack (otherId);
    if (! sel.isValid() || ! other.isValid() || selectedId == otherId) return v;
    auto has = [&] (const std::vector<Track>& ts) { return std::any_of (ts.begin(), ts.end(), [&] (auto& t) { return t.getId() == otherId; }); };

    const bool isOutput = sel.getOutput() == otherId;
    const bool sends = openSend (song, selectedId, otherId).isValid();
    if (has (outputTargets (song, selectedId)))
    {
        bool alone = isOutput;
        for (auto& s : sel.getStrip().getSends())
            if (! s.isSidechainOnly() && (s.getTarget() == otherId ? std::isfinite (s.getLevelDb()) : ! isKnobBus (song.findTrack (s.getTarget()))))
                alone = false;
        v.push_back ({ RouteAction::only, selectedId, otherId, alone });
        if (! isOutput && ! sends && other.getType() != TrackType::master) v.push_back ({ RouteAction::send, selectedId, otherId });
    }
    if (isOutput && canDropOutput (sel)) v.push_back ({ RouteAction::removeOutput, selectedId, otherId });
    if (sends) v.push_back ({ RouteAction::removeSend, selectedId, otherId });
    if (isSidechained (song, selectedId, otherId)) v.push_back ({ RouteAction::removeSidechain, selectedId, otherId });
    else if (has (sidechainTargets (song, selectedId))) v.push_back ({ RouteAction::sidechain, selectedId, otherId });

    if (other.getOutput() == selectedId && canDropOutput (other)) v.push_back ({ RouteAction::removeOutput, otherId, selectedId });
    if (openSend (song, otherId, selectedId).isValid()) v.push_back ({ RouteAction::removeSend, otherId, selectedId });
    if (isSidechained (song, otherId, selectedId)) v.push_back ({ RouteAction::removeSidechain, otherId, selectedId });
    return v;
}

juce::String routeOptionText (const Song& song, const RouteOption& o, const juce::String& selectedId)
{
    const auto from = song.findTrack (o.from).getName(), to = song.findTrack (o.to).getName();
    const bool outgoing = o.from == selectedId;
    switch (o.action)
    {
        case RouteAction::only:            return "Route to this channel only";
        case RouteAction::send:            return "Also send to this channel (0 dB)";
        case RouteAction::sidechain:       return "Sidechain to this channel";
        case RouteAction::removeOutput:    return outgoing ? "Remove routing to " + to : "Remove " + from + "'s routing to " + to;
        case RouteAction::removeSend:      return outgoing ? "Remove send to " + to : "Remove " + from + "'s send to " + to;
        case RouteAction::removeSidechain: return outgoing ? "Remove sidechain to " + to : "Remove sidechain from " + from;
    }
    return {};
}

juce::String addFxBus (SongDocument& doc)
{
    int n = 0;
    bool reverb = false, delay = false;
    for (auto& b : doc.getSong().getFxBuses())
    {
        if (b.getBusKind() != BusKind::fx) continue;
        ++n;
        reverb = reverb || b.getName() == "Reverb";
        delay = delay || b.getName() == "Delay";
        for (auto& i : b.getStrip().getInserts())
        {
            reverb = reverb || i.getType() == InsertType::reverb;
            delay = delay || i.getType() == InsertType::delay;
        }
    }
    if (! reverb || ! delay) return SongEditor (doc).addEffectBus (! reverb ? InsertType::reverb : InsertType::delay);
    return SongEditor (doc).addTrack (TrackType::bus, "FX " + juce::String (n + 1), BusKind::fx);
}

juce::String addPlainBus (SongDocument& doc)
{
    int n = 1;
    for (auto& t : doc.getSong().getTracks())
        if (t.getType() == TrackType::bus && t.getBusKind() == BusKind::plain) ++n;
    return SongEditor (doc).addTrack (TrackType::bus, "Bus " + juce::String (n), BusKind::plain);
}

std::pair<juce::String, int> locateInsert (const Song& song, const juce::String& insertId)
{
    auto node = song.findById (insertId);
    auto owner = ownerOfInsert (node); // a track, or a clip / comp range with clip FX (Spec 17)
    if (! owner.isValid()) return { {}, -1 };
    return { owner[P::id].toString(), (int) node[P::slot] };
}

juce::String insertOwnerName (const Song& song, const juce::String& ownerId)
{
    auto owner = song.findById (ownerId);
    juce::ValueTree track = owner;
    while (track.isValid() && ! track.hasType (NodeType::Track)) track = track.getParent();
    const auto trackName = Track (track).getName();
    if (owner.hasType (NodeType::Clip))
    {
        auto pool = song.findAudioFile (Clip (owner).getSource());
        const auto clipName = Clip (owner).getName().isNotEmpty() ? Clip (owner).getName()
                                                                  : pool.getFile().fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
        return trackName + " / " + clipName + " (clip FX)";
    }
    if (owner.hasType (NodeType::FxRange))
        return trackName + " (comp FX)";
    return trackName;
}
} // namespace campus::mixer
