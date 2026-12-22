// LKA Campus session model: new-song defaults. AGPLv3.
#include "NewSong.h"
#include "Editor.h"
#include "Ids.h"

namespace campus
{
const std::vector<StartingRow>& startingKitRows()
{
    // Pads A1-A8 in order. Note rows start on C1 (808, MIDI 36) and C3 (Keys, MIDI 60).
    static const std::vector<StartingRow> rows {
        { "Kick",       RowKind::hit,  "A1", 60 },
        { "Snare",      RowKind::hit,  "A2", 60 },
        { "Clap",       RowKind::hit,  "A3", 60 },
        { "Closed hat", RowKind::hit,  "A4", 60 },
        { "Open hat",   RowKind::hit,  "A5", 60 },
        { "Perc",       RowKind::hit,  "A6", 60 },
        { "808",        RowKind::note, "A7", 36 },
        { "Keys",       RowKind::note, "A8", 60 },
    };
    return rows;
}

namespace
{
juce::ValueTree skeleton (const NewSongOptions& o)
{
    juce::ValueTree song (NodeType::Song);
    song.setProperty (P::id, Ids::make (IdPrefix::song), nullptr)
        .setProperty (P::name, o.name, nullptr)
        .setProperty (P::sampleRate, (juce::int64) (o.sampleRate == 44100 ? 44100 : 48000), nullptr);

    juce::ValueTree tempo (P::tempo), point (NodeType::TempoPoint);
    point.setProperty (P::bar, (juce::int64) 1, nullptr).setProperty (P::bpm, 140.0, nullptr);
    tempo.appendChild (point, nullptr);
    song.appendChild (tempo, nullptr);

    juce::ValueTree sigs (P::timeSignature), sig (NodeType::TimeSig);
    sig.setProperty (P::bar, (juce::int64) 1, nullptr)
       .setProperty (P::numerator, (juce::int64) 4, nullptr)
       .setProperty (P::denominator, (juce::int64) 4, nullptr);
    sigs.appendChild (sig, nullptr);
    song.appendChild (sigs, nullptr);

    juce::ValueTree key (NodeType::Key);
    key.setProperty (P::root, "C", nullptr).setProperty (P::scale, "major", nullptr); // owner, 11 Dec 2026
    song.appendChild (key, nullptr);

    juce::ValueTree loop (NodeType::Loop);
    loop.setProperty (P::enabled, false, nullptr)
        .setProperty (P::start, (juce::int64) 0, nullptr)
        .setProperty (P::end, ticksPerQuarter * 4, nullptr);
    song.appendChild (loop, nullptr);

    song.appendChild (juce::ValueTree (P::markers), nullptr);
    song.setProperty (P::patternLink, false, nullptr)   // copies are independent by default (Spec 1)
        .setProperty (P::playMode, toString (PlayMode::pattern), nullptr)
        .setProperty (P::passCount, (juce::int64) 0, nullptr);
    song.appendChild (juce::ValueTree (P::audioPool), nullptr);
    song.appendChild (juce::ValueTree (P::patterns), nullptr);

    // Mix bus and master always exist (Spec 1, Spec 10).
    juce::ValueTree tracks (P::tracks);
    auto makeBus = [] (TrackType type, const char* name, const juce::String& output)
    {
        juce::ValueTree t (NodeType::Track);
        t.setProperty (P::id, Ids::make (IdPrefix::track), nullptr)
         .setProperty (P::type, toString (type), nullptr)
         .setProperty (P::name, name, nullptr)
         .setProperty (P::color, "#FFFAF0", nullptr)
         .setProperty (P::group, juce::var(), nullptr);
        if (type == TrackType::bus)
            t.setProperty (P::busKind, toString (BusKind::mix), nullptr);
        t.setProperty (P::input, "", nullptr)
         .setProperty (P::output, output, nullptr)
         .setProperty (P::armed, false, nullptr)
         .setProperty (P::monitor, "auto", nullptr)
         .setProperty (P::mute, false, nullptr)
         .setProperty (P::solo, false, nullptr);
        juce::ValueTree strip (NodeType::Strip);
        strip.setProperty (P::fader, 0.0, nullptr).setProperty (P::pan, 0.0, nullptr);
        strip.appendChild (juce::ValueTree (P::inserts), nullptr);
        strip.appendChild (juce::ValueTree (P::sends), nullptr);
        t.appendChild (strip, nullptr);
        return t;
    };
    auto master = makeBus (TrackType::master, "Master", "out1+2");
    auto mix = makeBus (TrackType::bus, "Mix bus", master[P::id]);
    tracks.appendChild (mix, nullptr);
    tracks.appendChild (master, nullptr);
    song.appendChild (tracks, nullptr);
    return song;
}
} // namespace

std::unique_ptr<SongDocument> createNewSong (const NewSongOptions& o)
{
    auto doc = std::make_unique<SongDocument> (skeleton (o));
    SongEditor ed (*doc);
    auto song = doc->getSong();

    if (o.withLkaChain)
    {
        ed.setInsert (song.getMixBus().getId(), 0, InsertType::assembly);
        ed.setInsert (song.getMaster().getId(), 0, InsertType::honorRoll);
    }

    if (o.withKit)
    {
        // Talent Show with the starter kit (Spec 7). The kit's pad files are filled in when the
        // instrument loads; the rows below say which pad each one plays.
        const auto kit = ed.addTrack (TrackType::instrument, "Kit");
        for (auto& r : startingKitRows())
            ed.addRow (kit, r.name, r.kind, r.pad, r.root);
        ed.addPattern (kit, "Beat 1");
    }

    if (o.withLkaChain && o.withEffectBuses)
    {
        // Spec 25: A Reverb and B Delay, with a send knob for each on every strip at -inf dB.
        ed.addEffectBus (InsertType::reverb);
        ed.addEffectBus (InsertType::delay);
    }

    doc->clearUndoHistory();
    doc->markSaved();
    return doc;
}
} // namespace campus
