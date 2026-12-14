// LKA Campus mixer logic. AGPLv3.
#include "MixerLogic.h"
#include <cmath>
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
    const auto id = ed.addSend (fromId, toId, false);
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

juce::String addFxBus (SongDocument& doc)
{
    int n = 0;
    for (auto& b : doc.getSong().getFxBuses())
        if (b.getBusKind() == BusKind::fx) ++n;
    const juce::String name = n == 0 ? "Reverb" : n == 1 ? "Delay" : "FX " + juce::String (n + 1);
    return SongEditor (doc).addTrack (TrackType::bus, name, BusKind::fx);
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
