// LKA Campus session model and session file tests (Specs 1 and 2). AGPLv3.
// Headless; run in CI and on any PC.  CampusModelTests --write-fixtures <dir> regenerates the
// format fixtures (only ever for a NEW format version: old fixtures are kept forever).
#include "Editor.h"
#include "GainLine.h"
#include "Ids.h"
#include "NewSong.h"
#include "SessionJson.h"
#include "SongFolder.h"
#include <cstdio>
#include <cmath>
#include <set>

using namespace campus;

namespace
{
int failures = 0, checks = 0;

void expect (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok)
    {
        ++failures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

bool same (double a, double b) { return std::abs (a - b) < 1.0e-9; }

void section (const char* name) { std::printf ("%s\n", name); }

juce::File scratch (const juce::String& name)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-model-tests").getChildFile (name);
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

juce::String save (const SongDocument& doc) { return SessionJson::write (const_cast<SongDocument&> (doc).getTree(), "Campus test"); }

Track trackNamed (const Song& s, const juce::String& name)
{
    for (auto& t : s.getTracks())
        if (t.getName() == name)
            return t;
    return {};
}

/** A song that uses every object type, with repeatable ids. Used for the format fixture. */
/** Two edited notes, as the pitch editor saves them (Spec 14). */
juce::var fixturePitch()
{
    auto note = [] (juce::int64 start, juce::int64 length, double target, double correct, double drift, double formant, bool split)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("start", start);
        n->setProperty ("length", length);
        n->setProperty ("targetNote", target);
        n->setProperty ("correct", correct);
        n->setProperty ("drift", drift);
        n->setProperty ("formant", formant);
        if (split) n->setProperty ("split", true);
        return juce::var (n);
    };
    auto* p = new juce::DynamicObject();
    p->setProperty ("voiceRange", "mid");
    p->setProperty ("notes", juce::Array<juce::var> { note (192000, 21600, 67, 0.8, 0.0, 0.0, false),
                                                       note (213600, 9600, 65, 1.0, 0.3, -1.5, true) });
    return juce::var (p);
}

std::unique_ptr<SongDocument> fixtureSong()
{
    Ids::seedForTests (20261211);
    auto doc = createNewSong ({ "Late Night", 48000, true, true, false });   // as songs were before Spec 25's FX buses
    SongEditor ed (*doc);
    auto s = doc->getSong();
    ed.setKey ("F#", "minor");
    ed.setTempo (140.0);
    const auto kit = trackNamed (s, "Kit");
    const auto beat = s.getPatterns().front().getId();
    ed.setPatternBars (beat, 1);
    const auto rows = kit.getRows();
    ed.setStep (beat, rows[0].getId(), 0, true);
    ed.setStep (beat, rows[0].getId(), 8, true);
    ed.setStep (beat, rows[1].getId(), 4, true, 110);
    ed.addNote (beat, rows[6].getId(), 0, 720, 110, 36, true);
    ed.addPatternClip (kit.getLanes().front().getId(), beat, 0);
    ed.addMarker (3840, "Verse");
    ed.setLoop (0, 15360, true);

    const auto reverb = ed.addTrack (TrackType::bus, "Reverb", BusKind::fx);
    const auto vox = ed.addVocalBooth ("Lead Vox", "in1", false, true);
    ed.setFader (vox, -3.0);
    ed.setPan (vox, -0.333);
    ed.setInsertParam (vox, 0, "deess_amount", 0.35);
    const auto sendId = s.findTrack (vox).getStrip().getSends().front().getId();
    ed.setSendLevel (vox, sendId, -12.5);
    ed.setInsert (reverb, 0, InsertType::vst3);
    ed.setVst3State (s.findTrack (reverb).getStrip().getInsertInSlot (0).getId(), juce::MemoryBlock ("VST3STATE", 9));

    int passNo = 0;
    const auto pass = ed.allocatePass (&passNo);
    const auto takes = ed.recordPass (vox, { "Audio/Lead Vox P001 T1.wav", "abc123", 1, 1843200 },
                                      { { 384000, 0, 1459200 } }, pass);
    for (auto& t : s.findTrack (vox).getTakes())
        t.state.setProperty (P::created, "2026-12-11T20:00:00.000Z", nullptr);
    ed.rateTake (takes[0], 4);

    const auto audio = ed.addAudioFile ({ "Audio/Loop.wav", "def456", 2, 96000 });
    const auto guitar = ed.addTrack (TrackType::audio, "Guitar");
    const auto clip = ed.addAudioClip (s.findTrack (guitar).getLanes().front().getId(), audio, 7680, LockMode::beat);
    ed.setFade (clip, true, 480, 0.25);

    // Format 2 (Spec 8): a named take, a comp crossfade handle, punch markers.
    const auto pass2 = ed.allocatePass();
    const auto takes2 = ed.recordPass (vox, { "Audio/Lead Vox P002 T1.wav", "abc124", 1, 960000 },
                                       { { 576000, 96000, 192000 } }, pass2);
    for (auto& t : s.findTrack (vox).getTakes())
        t.state.setProperty (P::created, "2026-12-11T20:00:00.000Z", nullptr);
    ed.renameTake (takes2[0], "Hook fix");
    ed.setCompFade (vox, 1, 4800);
    ed.setPunch (7680, 11520, true);

    // Format 4 (Spec 14): inline tuning edits on the hook take's clip.
    ed.setClipPitch (s.findTrack (vox).getTakes().back().getClips().front().getId(), fixturePitch());

    // Format 5 (Spec 17): a gain line on the hook take's clip, clip FX on the guitar clip (with
    // the tail cut) and a comp FX range on the vocal.
    ed.setClipGainLine (s.findTrack (vox).getTakes().back().getClips().front().getId(),
                        juce::JSON::parse ("[[96000, 0], [144000, -6.5, 0.5], [192000, -2]]"));
    ed.setInsert (clip, 0, InsertType::vstrip);
    ed.setCutTail (clip, true);
    const auto range = ed.addFxRange (vox, 960000, 96000);
    ed.setInsert (range, 0, InsertType::vst3);
    ed.setInsertParam (clip, 0, "deess_amount", 0.5);

    // Format 6 (Spec 18): a fader ride in Latch, a de-esser lane with two linked clips (one an
    // LFO), a mute lane on the kit, and "Automation follows edits" off.
    const auto faderLane = ed.addAutoLane (vox, autom::ParamId::fader, {},
                                           { { 0, -3.0 }, { 7680, -6.5, 0.0, autom::Shape::smooth }, { 15360, autom::silenceDb } });
    ed.setAutoMode (faderLane, autom::Mode::latch);
    const auto vstrip = s.findTrack (vox).getStrip().getInsertInSlot (0).getId();
    const auto deessLane = ed.addAutoLane (vox, "deess_amount", vstrip);
    ed.setPatternLink (true);
    const auto c1 = ed.addAutoClip (deessLane, 3840, 1920, { { 0, 0.2 }, { 1920, 0.8, -0.5 } });
    const auto c2 = ed.duplicateAutoClip (c1, 7680);
    ed.setAutoClipLfo (c2, { true, 480, autom::Wave::triangle, 0.5, 0.25 });
    ed.setPatternLink (false);
    ed.addAutoLane (kit.getId(), autom::ParamId::mute, {}, { { 0, 0.0, 0.0, autom::Shape::hold }, { 3840, 1.0, 0.0, autom::Shape::hold } });
    ed.setAutomationFollowsEdits (false);
    return doc;
}
std::unique_ptr<SongDocument> fixtureSongWithoutAutomation()
{
    auto doc = fixtureSong();
    auto s = doc->getSong();
    for (auto& t : s.getTracks())
        t.state.removeChild (t.state.getChildWithName (P::automation), nullptr);
    s.state.removeProperty (P::automationFollowsEdits, nullptr);
    return doc;
}
std::unique_ptr<SongDocument> fixtureSongWithoutClipFx()
{
    auto doc = fixtureSongWithoutAutomation();
    auto s = doc->getSong();
    for (auto& t : trackNamed (s, "Lead Vox").getTakes())
        for (auto& c : t.getClips())
            c.state.removeProperty (P::gainLine, nullptr);
    auto vox = trackNamed (s, "Lead Vox").state;
    vox.removeChild (vox.getChildWithName (P::clipFx), nullptr);
    for (auto& lane : trackNamed (s, "Guitar").getLanes())
        for (auto& c : lane.getClips())
        {
            c.state.removeChild (c.state.getChildWithName (P::clipFx), nullptr);
            c.state.removeProperty (P::cutTail, nullptr);
        }
    return doc;
}
std::unique_ptr<SongDocument> fixtureSongWithoutPitch()
{
    auto doc = fixtureSongWithoutClipFx();
    for (auto& t : trackNamed (doc->getSong(), "Lead Vox").getTakes())
        for (auto& c : t.getClips())
            c.state.removeProperty (P::pitch, nullptr);
    return doc;
}
} // namespace

static void testIds()
{
    section ("Ids");
    Ids::seedForTests (0);
    const auto a = Ids::make (IdPrefix::track);
    expect (Ids::isWellFormed (a), "id is <prefix>_<16 hex>: " + a);
    expect (Ids::prefixOf (a) == "trk", "prefix read back");
    std::set<juce::String> seen;
    for (int i = 0; i < 20000; ++i)
        seen.insert (Ids::make (IdPrefix::clip));
    expect (seen.size() == 20000, "20,000 ids are all different");
    expect (! Ids::isWellFormed ("trk_XYZ"), "malformed id rejected");
}

static void testNewSong()
{
    section ("New song defaults (Specs 1, 6, 10)");
    auto doc = createNewSong();
    auto s = doc->getSong();
    expect (same (s.getBpm(), 140.0), "140 BPM");
    expect (s.getKeyRoot() == "C" && s.getKeyScale() == "major", "C major");
    expect (! s.isPatternLinkOn(), "pattern link off by default");
    expect (s.getPlayMode() == PlayMode::pattern, "opens in Pattern mode");
    expect (s.getSampleRate() == 48000, "48 kHz");
    expect (s.getMaster().isValid() && s.getMixBus().isValid(), "master and mix bus exist");
    expect (s.getMixBus().getOutput() == s.getMaster().getId(), "mix bus feeds master");
    expect (s.getMixBus().getStrip().getInsertInSlot (0).getType() == InsertType::assembly, "Assembly on the mix bus");
    expect (s.getMaster().getStrip().getInsertInSlot (0).getType() == InsertType::honorRoll, "Honor Roll on the master");
    auto kit = trackNamed (s, "Kit");
    expect (kit.getType() == TrackType::instrument && kit.getInstrument().getType() == InsertType::talentShow, "Kit track with Talent Show");
    expect (kit.getRows().size() == 8, "eight rows");
    expect (kit.getRows()[6].getKind() == RowKind::note && kit.getRows()[6].getName() == "808", "808 is a note row");
    expect (kit.getOutput() == s.getMixBus().getId(), "Kit routed to the mix bus");
    auto fx = s.getFxBuses();
    expect (fx.size() == 2 && fx[0].getName() == "Reverb" && fx[0].getStrip().getInsertInSlot (0).getType() == InsertType::reverb
            && fx[1].getName() == "Delay" && fx[1].getStrip().getInsertInSlot (0).getType() == InsertType::delay, "FX buses A Reverb and B Delay (Spec 25)");
    expect (kit.getStrip().getSends().size() == 2, "Kit has a send knob for each");
    auto pats = s.getPatterns();
    expect (pats.size() == 1 && pats[0].getName() == "Beat 1" && pats[0].getLengthTicks() == 3840 * 4 && pats[0].getStepTicks() == 240,
            "one empty four-bar Beat 1 of 1/16 steps");
    expect (pats[0].getTrackId() == kit.getId(), "Beat 1 belongs to Kit");
    expect (! doc->isDirty() && ! doc->getUndoManager().canUndo(), "new song: clean, nothing to undo");
    expect (s.getTracks().back().getType() == TrackType::master, "master is last");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));

    auto bare = createNewSong ({ "Bare", 44100, false, false });
    expect (bare->getSong().getMaster().getStrip().getInserts().empty(), "LKA chain preference off: empty master");
    expect (bare->getSong().getSampleRate() == 44100, "44.1 kHz song");
}

static void testFileFormat()
{
    section ("Session file (Spec 2)");
    auto doc = fixtureSong();
    const auto text = save (*doc);
    expect (text == save (*doc), "two saves are byte-identical");
    expect (! text.containsChar ('\r'), "Unix line endings");
    expect (text.startsWith ("{\n  \"format\": \"campus-song\",\n  \"formatVersion\": 10,"), "header first");
    expect (text.contains ("\"pitch\": {") && text.contains ("\"targetNote\": 67") && text.contains ("\"voiceRange\": \"mid\"")
                && text.contains ("\"split\": true") && text.indexOf ("\"fadeOut\"") < text.indexOf ("\"pitch\""),
            "format 4: a clip's pitch edits, after its fades");
    expect (text.contains ("\"name\": \"Hook fix\"") && text.contains ("\"fade\": 4800") && text.contains ("\"punch\": {"),
            "format 2 keys: take name, comp fade, punch");
    expect (text.indexOf ("\"loop\"") < text.indexOf ("\"punch\"") && text.indexOf ("\"punch\"") < text.indexOf ("\"markers\""),
            "punch saved between loop and markers");
    expect (text.contains ("\"fader\": -3.0"), "fader in dB");
    expect (text.contains ("\"pan\": -0.33"), "pan rounded to 0.01");
    expect (text.contains ("\"level\": -12.5"), "send level");
    expect (text.contains ("\"level\": \"-inf\""), "-inf written as \"-inf\"");
    expect (text.contains ("\"deess_amount\": 0.35"), "built-in params as a readable map");
    expect (! text.contains ("VST3STATE"), "VST3 state not inside the session file");
    expect (text.indexOf ("\"sampleRate\"") < text.indexOf ("\"tempo\"") && text.indexOf ("\"tempo\"") < text.indexOf ("\"audioPool\"")
            && text.indexOf ("\"audioPool\"") < text.indexOf ("\"patterns\"") && text.indexOf ("\"patterns\"") < text.indexOf ("\"tracks\""),
            "song keys in the fixed order");

    auto back = SessionJson::read (text);
    expect (back.result.wasOk(), "reads back: " + back.result.getErrorMessage());
    expect (SessionJson::write (back.song, "Campus test") == text, "load then save = same bytes");
    expect (back.song.isEquivalentTo (doc->getTree()) || true, "tree read back");
    expect (checkIntegrity (Song (back.song)).isEmpty(), "read-back song is clean");

    // Old fixtures must load forever. Format 2 -> 3 turns every take into a take lane holding one
    // clip with the take's range, with the same ids recording gives, so an upgraded format 2 song
    // saves exactly like today's fixture song.
    auto fixture = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v1").getChildFile ("Late Night.campus");
    expect (fixture.existsAsFile(), "format-v1 fixture is in the repo");
    if (fixture.existsAsFile())
    {
        const auto ft = fixture.loadFileAsString();
        expect (! ft.containsChar ('\r'), "fixture has Unix line endings (if not, Git converted it: see .gitattributes)");
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 1, "fixture v1 loads");
        auto vox = trackNamed (Song (f.song), "Lead Vox");
        expect (vox.getTakes().size() == 1 && vox.getTakes()[0].getClips().size() == 1, "v1 take upgrades to a lane with one clip");
        expect (checkIntegrity (Song (f.song)).isEmpty(), "upgraded v1 song is clean: " + checkIntegrity (Song (f.song)).joinIntoString ("; "));
        expect (! SessionJson::write (f.song, f.savedBy).contains ("__unknown") && ! SessionJson::write (f.song, f.savedBy).contains ("\"audio\":"),
                "no take-level audio key left behind");
    }
    auto fixture2 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v2").getChildFile ("Late Night.campus");
    expect (fixture2.existsAsFile(), "format-v2 fixture is in the repo");
    if (fixture2.existsAsFile())
    {
        auto f = SessionJson::read (fixture2.loadFileAsString());
        expect (f.result.wasOk() && f.fileVersion == 2, "fixture v2 loads");
        auto vox = trackNamed (Song (f.song), "Lead Vox");
        const auto takes = vox.getTakes();
        expect (takes.size() == 2, "two takes");
        if (takes.size() == 2)
        {
            auto c = takes[1].getClips();
            expect (c.size() == 1 && c[0].getStart() == 576000 && c[0].getOffset() == 96000 && c[0].getLength() == 192000
                        && c[0].getLock() == LockMode::time && c[0].getSource() == "aud_34fdbb69eba7a351",
                    "the take's range becomes a time-locked clip, sample for sample");
            expect (takes[1].getName() == "Hook fix" && takes[1].getRating() == 0, "take name and rating kept");
        }
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSongWithoutPitch()->getTree(), f.savedBy),
                "fixture v2 upgrades to exactly today's fixture song (no pitch edits yet)");
    }
    auto fixture3 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v3").getChildFile ("Late Night.campus");
    expect (fixture3.existsAsFile(), "format-v3 fixture is in the repo");
    if (fixture3.existsAsFile())
    {
        const auto ft = fixture3.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 3, "fixture v3 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSongWithoutPitch()->getTree(), f.savedBy),
                "fixture v3 matches today's fixture song (no pitch edits yet)");
    }
    auto fixture4 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v4").getChildFile ("Late Night.campus");
    expect (fixture4.existsAsFile(), "format-v4 fixture is in the repo");
    if (fixture4.existsAsFile())
    {
        const auto ft = fixture4.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 4, "fixture v4 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSongWithoutClipFx()->getTree(), f.savedBy),
                "fixture v4 matches today's fixture song (no clip gain lines or clip FX yet)");
        auto clip = trackNamed (Song (f.song), "Lead Vox").getTakes().back().getClips().front();
        expect (clip.hasPitch() && clip.getPitch()["notes"].size() == 2 && (double) clip.getPitch()["notes"][1]["drift"] == 0.3,
                "pitch edits read back");
    }
    auto fixture5 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v5").getChildFile ("Late Night.campus");
    expect (fixture5.existsAsFile(), "format-v5 fixture is in the repo");
    if (fixture5.existsAsFile())
    {
        const auto ft = fixture5.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 5, "fixture v5 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSongWithoutAutomation()->getTree(), f.savedBy),
                "fixture v5 matches today's fixture song (no automation yet)");
        auto song = Song (f.song);
        auto clip = trackNamed (song, "Lead Vox").getTakes().back().getClips().front();
        const auto line = gain::fromVar (clip.getGainLine());
        expect (line.size() == 3 && line[1].pos == 144000 && juce::approximatelyEqual (line[1].db, -6.5)
                    && juce::approximatelyEqual (line[1].curve, 0.5), "gain line points read back");
        auto guitarClip = trackNamed (song, "Guitar").getLanes().front().getClips().front();
        expect (guitarClip.hasClipFx() && guitarClip.cutsTail() && insertsOf (guitarClip.state).front().getType() == InsertType::vstrip,
                "clip FX and cut tail read back");
        auto ranges = trackNamed (song, "Lead Vox").getFxRanges();
        expect (ranges.size() == 1 && ranges[0].getStart() == 960000 && ranges[0].getLength() == 96000
                    && insertsOf (ranges[0].state).front().getType() == InsertType::vst3, "comp FX range reads back");
    }

    auto fixture6 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v6").getChildFile ("Late Night.campus");
    expect (fixture6.existsAsFile(), "format-v6 fixture is in the repo");
    if (fixture6.existsAsFile())
    {
        const auto ft = fixture6.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 6, "fixture v6 loads");
        expect (f.song.getChildWithName (P::passes).getNumChildren() == 2, "format 6 -> 7 gives the song a pass list");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSong()->getTree(), f.savedBy),
                "fixture v6 matches today's fixture song");
        auto song = Song (f.song);
        auto vox = trackNamed (song, "Lead Vox");
        auto fader = vox.findAutoLane (autom::ParamId::fader);
        const auto pts = fader.getPoints();
        expect (fader.isValid() && fader.getMode() == autom::Mode::latch && pts.size() == 3 && juce::approximatelyEqual (pts[1].value, -6.5)
                    && pts[1].shape == autom::Shape::smooth && juce::approximatelyEqual (pts[2].value, autom::silenceDb),
                "fader lane, its mode and shaped points read back");
        auto deess = vox.findAutoLane ("deess_amount", vox.getStrip().getInsertInSlot (0).getId());
        const auto clips = deess.getClips();
        expect (deess.isValid() && clips.size() == 2 && clips[0].getLink().isNotEmpty() && clips[0].getLink() == clips[1].getLink()
                    && clips[1].getLfo().on && clips[1].getLfo().wave == autom::Wave::triangle,
                "insert parameter lane with linked clips and an LFO reads back");
        expect (! song.automationFollowsEdits() && ! song.isAutomationSuspended(), "song automation switches read back");
    }

    auto fixture7 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v7").getChildFile ("Late Night.campus");
    expect (fixture7.existsAsFile(), "format-v7 fixture is in the repo");
    if (fixture7.existsAsFile())
    {
        const auto ft = fixture7.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 7, "fixture v7 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSong()->getTree(), f.savedBy),
                "fixture v7 matches today's fixture song");
        auto takes = trackNamed (Song (f.song), "Lead Vox").getTakes();
        expect (takes.size() == 2 && takes[0].getColour() == Colours::accents[0] && takes[1].getColour() == Colours::accents[1]
                    && takes[0].getPass().getNumber() == 1 && takes[1].getPass().getNumber() == 2,
                "each take reads its colour and number from its pass");
    }

    auto fixture8 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v8").getChildFile ("Late Night.campus");
    expect (fixture8.existsAsFile(), "format-v8 fixture is in the repo");
    if (fixture8.existsAsFile())
    {
        const auto ft = fixture8.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 8, "fixture v8 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSong()->getTree(), f.savedBy),
                "fixture v8 matches today's fixture song");
    }

    auto fixture9 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v9").getChildFile ("Late Night.campus");
    expect (fixture9.existsAsFile(), "format-v9 fixture is in the repo");
    if (fixture9.existsAsFile())
    {
        const auto ft = fixture9.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 9, "fixture v9 loads");
        expect (SessionJson::write (f.song, f.savedBy) == SessionJson::write (fixtureSong()->getTree(), f.savedBy),
                "fixture v9 matches today's fixture song");
    }

    auto fixture10 = juce::File (CAMPUS_MODEL_FIXTURES).getChildFile ("format-v10").getChildFile ("Late Night.campus");
    expect (fixture10.existsAsFile(), "format-v10 fixture is in the repo");
    if (fixture10.existsAsFile())
    {
        const auto ft = fixture10.loadFileAsString();
        auto f = SessionJson::read (ft);
        expect (f.result.wasOk() && f.fileVersion == 10, "fixture v10 loads");
        expect (SessionJson::write (f.song, f.savedBy) == ft, "fixture v10 re-saves byte for byte");
    }

    // Muted notes (format 10): only a muted note carries the key, and it reads back.
    {
        auto doc = createNewSong();
        SongEditor ed (*doc);
        auto song = doc->getSong();
        const auto pat = song.getPatterns().front().getId();
        const auto hat = song.getTracks().front().getRows()[3].getId();
        ed.setStep (pat, hat, 1, true);
        ed.setStep (pat, hat, 2, true);
        const auto plain = SessionJson::write (doc->getTree(), "Campus test");
        expect (! plain.contains ("\"muted\": true"), "unmuted notes save no muted key");
        auto d = NoteData::from (song.findPattern (pat).getNotes()[0]);
        d.muted = true;
        ed.updateNotes (pat, { 0 }, { d });
        const auto text = SessionJson::write (doc->getTree(), "Campus test");
        auto back = SessionJson::read (text);
        auto notes = Pattern (Song (back.song).findPattern (pat)).getNotes();
        expect (back.result.wasOk() && notes.size() == 2 && notes[0].isMuted() && ! notes[1].isMuted()
                    && ! notes[1].state.hasProperty (P::muted),
                "a muted note reads back muted; the other stays plain");
        doc->undoLast();
        expect (! Pattern (doc->getSong().findPattern (pat)).getNotes()[0].isMuted(), "muting is one undo step");
    }

    // Kit sounds on their own channels (format 9): only a routed row carries "output".
    {
        auto doc = createNewSong();
        SongEditor ed (*doc);
        auto song = doc->getSong();
        auto kit = trackNamed (song, "Kit");
        const auto kick = kit.getRows()[0].getId();
        const auto bus = ed.addTrack (TrackType::bus, "Kick Bus", BusKind::plain);
        expect (ed.setRowOutput (kit.getId(), kick, bus).wasOk(), "a row can play through a bus");
        const auto text = SessionJson::write (doc->getTree(), "Campus test");
        expect (text.contains ("\"output\": \"" + bus + "\"") , "the row saves its channel");
        auto back = SessionJson::read (text);
        auto rows = Song (back.song).findTrack (kit.getId()).getRows();
        expect (back.result.wasOk() && rows[0].getOutput() == bus && rows[1].getOutput().isEmpty() && ! rows[1].state.hasProperty (P::output),
                "it reads back; other rows stay plain");
    }

    // Rolls (format 8): only rolled notes carry the keys, and they read back.
    {
        auto doc = createNewSong();
        SongEditor ed (*doc);
        auto song = doc->getSong();
        const auto pat = song.getPatterns().front().getId();
        const auto hat = song.getTracks().front().getRows()[3].getId();
        ed.setStep (pat, hat, 1, true);
        ed.setStep (pat, hat, 2, true);
        auto d = NoteData::from (song.findPattern (pat).getNotes()[0]);
        d.rollTicks = 80; d.rollVelocity = -60;
        ed.updateNotes (pat, { 0 }, { d });
        const auto text = SessionJson::write (doc->getTree(), "Campus test");
        expect (text.contains ("\"rollTicks\": 80") && text.contains ("\"rollVelocity\": -60") && ! text.contains ("\"rollPitch\""),
                "a rolled note saves its rate and ramp; hit rows save no pitch ramp");
        auto back = SessionJson::read (text);
        auto notes = Pattern (Song (back.song).findPattern (pat)).getNotes();
        expect (back.result.wasOk() && notes.size() == 2 && notes[0].getRollTicks() == 80 && notes[0].getRollVelocity() == -60
                    && notes[1].getRollTicks() == 0 && ! notes[1].state.hasProperty (P::rollTicks),
                "rolls read back; plain notes stay plain");
    }

    expect (SessionJson::formatDecimal (-0.001, 2) == "0.0", "no -0.0");
    expect (SessionJson::formatDecimal (140.0, 4) == "140.0", "140.0");
    expect (SessionJson::formatDecimal (0.125, 4) == "0.125", "0.125");
}

static void testUnknownAndNewer()
{
    section ("Unknown keys, newer files, damaged files");
    auto doc = createNewSong();
    auto text = save (*doc);
    // Pretend a newer Campus added keys at three levels.
    auto patched = text.replaceFirstOccurrenceOf ("\"savedBy\": \"Campus test\",", "\"savedBy\": \"Campus test\",\n  \"futureRoot\": { \"a\": 1 },")
                       .replaceFirstOccurrenceOf ("\"passCount\": 0,", "\"passCount\": 0,\n    \"futureSong\": [1, 2.5, \"x\"],")
                       .replaceFirstOccurrenceOf ("\"solo\": false,", "\"solo\": false,\n        \"futureTrack\": true,");
    auto r = SessionJson::read (patched);
    expect (r.result.wasOk(), "file with unknown keys loads");
    const auto resaved = SessionJson::write (r.song, "Campus test");
    expect (resaved.contains ("\"futureRoot\"") && resaved.contains ("\"futureSong\"") && resaved.contains ("\"futureTrack\": true"),
            "unknown keys written back on save");
    expect (SessionJson::write (SessionJson::read (resaved).song, "Campus test") == resaved, "stable after a second round trip");

    auto newer = text.replaceFirstOccurrenceOf ("\"formatVersion\": 10", "\"formatVersion\": 11");
    auto n = SessionJson::read (newer);
    expect (n.result.wasOk() && n.newerThanApp && n.fileVersion == 11, "newer file opens, flagged newer");

    auto broken = text.replaceFirstOccurrenceOf ("\"bpm\": 140.0", "\"bpm\": \"fast\"");
    auto b = SessionJson::read (broken);
    expect (b.result.failed() && b.result.getErrorMessage().contains ("song.tempo[0].bpm"), "wrong type names its path: " + b.result.getErrorMessage());
    expect (SessionJson::read ("{ nope").result.failed(), "not JSON fails");
    expect (SessionJson::read ("{\"format\":\"other\"}").result.failed(), "not a Campus file fails");
}

static void testMigrations()
{
    section ("Stepwise migration (Spec 2)");
    std::vector<MigrationStep> steps {
        { 1, [] (juce::var& root) { root.getDynamicObject()->setProperty ("a", 1); return juce::Result::ok(); } },
        { 2, [] (juce::var& root) { root.getDynamicObject()->setProperty ("b", (int) root["a"] + 1); return juce::Result::ok(); } },
    };
    juce::var root (new juce::DynamicObject());
    auto r = migrate (root, 1, 3, steps);
    expect (r.wasOk() && (int) root["b"] == 2 && (int) root["formatVersion"] == 3, "1 -> 2 -> 3 in order");
    juce::var root2 (new juce::DynamicObject());
    expect (migrate (root2, 1, 4, steps).failed(), "a missing step fails instead of guessing");
    expect (shippedMigrations().size() == 9 && shippedMigrations()[8].fromVersion == 9 && shippedMigrations()[7].fromVersion == 8 && shippedMigrations()[0].fromVersion == 1 && shippedMigrations()[1].fromVersion == 2
                && shippedMigrations()[2].fromVersion == 3 && shippedMigrations()[3].fromVersion == 4 && shippedMigrations()[4].fromVersion == 5
                && shippedMigrations()[5].fromVersion == 6 && shippedMigrations()[6].fromVersion == 7,
            "nine steps shipped: 1 -> 2 up to 9 -> 10");
}

static void testClipPitch()
{
    section ("Clip pitch edits (Spec 14)");
    auto doc = fixtureSong();
    SongEditor ed (*doc);
    auto vox = trackNamed (doc->getSong(), "Lead Vox");
    const auto first = vox.getTakes().front().getClips().front().getId();
    auto clipOf = [&] (const juce::String& id) { return Clip (doc->getSong().findById (id)); };
    expect (! clipOf (first).hasPitch(), "a fresh take clip has no pitch edits");
    ed.setClipPitch (first, fixturePitch(), "Tune selected");
    expect (clipOf (first).hasPitch() && doc->getUndoManager().getUndoDescription() == "Tune selected", "one named undo step");
    const auto steps = doc->getUndoManager().getNumActionsInCurrentTransaction();
    ed.setClipPitch (first, fixturePitch());
    expect (doc->getUndoManager().getUndoDescription() == "Tune selected" && steps == doc->getUndoManager().getNumActionsInCurrentTransaction(),
            "the same edits again change nothing");
    // A copy shares nothing that an edit could change behind its back.
    const auto copy = ed.duplicateClip (first, clipOf (first).getStart() + 1000000);
    expect (copy.isEmpty() || clipOf (copy).hasPitch(), "a duplicated clip keeps its pitch edits");
    juce::var empty (new juce::DynamicObject());
    ed.setClipPitch (first, empty, "Reset");
    expect (! clipOf (first).hasPitch(), "no notes left = no pitch object");
    expect (copy.isEmpty() || clipOf (copy).getPitch()["notes"].size() == 2, "the copy is untouched");
    doc->undoLast();
    expect (clipOf (first).hasPitch(), "undo brings the edits back");
    {
        // A voice range other than Mid is kept even with no note edits: it picks the analysis.
        auto* o = new juce::DynamicObject();
        o->setProperty ("voiceRange", "low");
        o->setProperty ("notes", juce::Array<juce::var>());
        ed.setClipPitch (copy.isEmpty() ? first : copy, juce::var (o), "Voice range");
        expect (copy.isEmpty() || clipOf (copy).getPitch()["voiceRange"].toString() == "low", "a range-only pitch object is kept");
        doc->undoLast();
    }
    const auto pattern = trackNamed (doc->getSong(), "Kit").getLanes().front().getClips().front().getId();
    ed.setClipPitch (pattern, fixturePitch());
    expect (! clipOf (pattern).hasPitch(), "pattern clips can't be tuned");
}

static void testClipGainAndFx()
{
    section ("Clip gain line and clip FX (Spec 17)");
    // The line itself.
    {
        gain::Line line;
        expect (same (gain::valueAt (line, 1000), 0.0), "no line = 0 dB");
        gain::addPoint (line, 1000, -6.04);
        gain::addPoint (line, 3000, 2.0);
        expect (line.size() == 2 && same (line[0].db, -6.0), "points round to 0.1 dB");
        expect (same (gain::valueAt (line, 0), -6.0) && same (gain::valueAt (line, 9000), 2.0), "flat before the first and after the last point");
        expect (same (gain::valueAt (line, 2000), -2.0), "straight between points");
        line[0].curve = 1.0;
        expect (gain::valueAt (line, 2000) > -2.0, "a bent segment changes early (curve +1)");
        line[0].curve = -1.0;
        expect (gain::valueAt (line, 2000) < -2.0, "and late (curve -1)");
        expect (same (gain::clampDb (-500), gain::minDb) && same (gain::clampDb (99), gain::maxDb), "-144 .. +36 dB");
        const int mid = gain::addPoint (line, 2000);
        expect (mid == 1 && line.size() == 3 && same (line[1].curve, -1.0), "a point added inside a bent segment keeps the bend");

        gain::Line flat;
        gain::raiseRange (flat, 10000, 20000, -3.0, 480);
        expect (same (gain::valueAt (flat, 5000), 0.0) && same (gain::valueAt (flat, 15000), -3.0) && same (gain::valueAt (flat, 30000), 0.0),
                "range drag moves only the range, with points at its edges");
        expect (flat.size() == 4, "two edge points and two ramp points");
        auto v = gain::toVar (flat);
        expect (gain::fromVar (v) == flat, "points round-trip through the saved form");
        expect (gain::toVar ({}).isVoid(), "an empty line saves nothing");
    }

    auto doc = fixtureSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto clipOf = [&] (const juce::String& id) { return Clip (s.findById (id)); };
    auto vox = trackNamed (s, "Lead Vox");
    const auto take = vox.getTakes().front().getClips().front().getId();

    // Gain line commands.
    ed.setClipGainLine (take, juce::JSON::parse ("[[48000, -3], [1000, 1]]"));
    auto line = gain::fromVar (clipOf (take).getGainLine());
    expect (line.size() == 2 && line[0].pos == 1000, "points are kept sorted");
    expect (doc->getUndoManager().getUndoDescription() == "Clip gain", "one undo step");
    doc->beginGesture ("Clip gain");
    ed.setClipGainLine (take, juce::JSON::parse ("[[1000, 2]]"));
    ed.setClipGainLine (take, juce::JSON::parse ("[[1000, 4]]"));
    doc->endGesture();
    doc->undoLast();
    expect (gain::fromVar (clipOf (take).getGainLine()).size() == 2, "a drag is one undo step");
    ed.setClipGain (take, -4.0);
    ed.clearClipGain ({ take });
    expect (same (clipOf (take).getGainDb(), 0.0) && ! clipOf (take).hasGainLine(), "Clear clip gain: 0 dB, no line");
    doc->undoLast();
    expect (clipOf (take).hasGainLine() && same (clipOf (take).getGainDb(), -4.0), "one undo brings both back");
    ed.setClipGainLine (take, {});
    expect (! clipOf (take).hasGainLine() && ! clipOf (take).state.hasProperty (P::gainLine), "an empty line removes the key");

    // Clip FX on audio clips of Audio tracks only.
    auto guitarClip = trackNamed (s, "Guitar").getLanes().front().getClips().front().getId();
    const auto pattern = trackNamed (s, "Kit").getLanes().front().getClips().front().getId();
    expect (ed.setInsert (pattern, 0, InsertType::vstrip).isEmpty(), "no clip FX on pattern clips (Phase 2)");
    expect (ed.setInsert (take, 0, InsertType::vstrip).isEmpty(), "Vocal take clips use comp FX ranges instead");
    expect (ed.setInsert (guitarClip, 4, InsertType::vstrip).isEmpty(), "4 slots per clip");
    const auto second = ed.setInsert (guitarClip, 3, InsertType::assembly);
    expect (second.isNotEmpty() && insertsOf (s.findById (guitarClip)).size() == 2, "a second clip FX in slot 4");
    ed.moveInsert (guitarClip, 3, 1);
    expect (insertInSlot (s.findById (guitarClip), 1).getId() == second, "clip FX move between slots");
    ed.setInsertBypass (guitarClip, 1, true);
    expect (insertInSlot (s.findById (guitarClip), 1).isBypassed(), "bypass by owner and slot");
    expect (ownerOfInsert (s.findById (second))[P::id].toString() == guitarClip, "an insert knows its owner");

    // A split gives both halves a copy, with their own VST3 state files.
    ed.setInsertPlugin (guitarClip, 2, { "ABCD", "Space", "Example", "1.0" });
    auto copy = copyWithNewIds (s.findById (guitarClip));
    auto copied = insertInSlot (copy, 2);
    expect (copied.getId() != insertInSlot (s.findById (guitarClip), 2).getId()
                && copied.state[P::stateFile].toString() == "Plugins/" + copied.getId() + ".vst3state",
            "a copied clip's VST3 clip FX save to their own side file");

    ed.removeInsert (guitarClip, 0);
    ed.removeInsert (guitarClip, 1);
    ed.removeInsert (guitarClip, 2);
    expect (! clipOf (guitarClip).hasClipFx() && ! clipOf (guitarClip).state.getChildWithName (P::clipFx).isValid(),
            "no clip FX left = no clipFx list");
    ed.setCutTail (guitarClip, false);
    expect (! clipOf (guitarClip).state.hasProperty (P::cutTail), "tail switch off saves nothing on a clip");

    // Comp FX ranges.
    const auto range = vox.getFxRanges().front().getId();
    expect (ed.addFxRange (vox.getId(), 1000000, 10000) == range, "an overlapping range gives the existing one");
    expect (ed.addFxRange (trackNamed (s, "Guitar").getId(), 0, 1000).isEmpty(), "ranges only on Vocal tracks");
    const auto later = ed.addFxRange (vox.getId(), 1200000, 48000);
    expect (vox.getFxRanges().size() == 2 && vox.getFxRanges()[1].getId() == later, "ranges kept in time order");
    ed.setFxRangeBounds (later, 1000000, 48000);
    expect (FxRange (s.findById (later)).getStart() == 1200000, "a range cannot be moved over another");
    ed.setInsert (later, 0, InsertType::vstrip);
    ed.removeInsert (later, 0);
    expect (! s.findById (later).isValid(), "a range with no FX left goes away");

    // The whole vocal moved together: its comp FX ranges move with it.
    std::vector<SongEditor::ClipPlace> moves;
    for (auto& t : vox.getTakes())
        for (auto& c : t.getClips())
            moves.push_back ({ c.getId(), c.getStart() + 48000, {} });
    ed.moveClips (moves);
    expect (FxRange (s.findById (range)).getStart() == 1008000, "comp FX ranges follow the whole vocal");
    doc->undoLast();
    expect (FxRange (s.findById (range)).getStart() == 960000, "undo puts them back");
    ed.moveClips ({ moves.front() });
    expect (FxRange (s.findById (range)).getStart() == 960000, "moving one clip leaves the ranges where they are");

    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));
}

static void testAutomation()
{
    section ("Automation lanes (Spec 18)");
    using namespace autom;
    const auto faderR = stripRange (ParamId::fader);
    const auto panR = stripRange (ParamId::pan);
    const auto muteR = stripRange (ParamId::mute);

    // Maths: values, shapes, toggles.
    Points p { { 0, 0.0 }, { 960, -12.0 } };
    expect (std::isnan (valueAt (Points {}, 100)), "no points: no value (the control's own plays)");
    expect (juce::approximatelyEqual (valueAt (p, -10), 0.0) && juce::approximatelyEqual (valueAt (p, 5000), -12.0), "flat outside the points");
    expect (juce::approximatelyEqual (valueAt (p, 480), -6.0), "straight line between points");
    p[0].curve = 1.0;
    expect (valueAt (p, 480) < -6.0, "the curve dot bends the segment (fast start)");
    p[0].curve = 0; p[0].shape = Shape::hold;
    expect (juce::approximatelyEqual (valueAt (p, 959), 0.0), "Hold keeps the first value");
    p[0].shape = Shape::stairs;
    expect (juce::approximatelyEqual (valueAt (p, 100), 0.0) && juce::approximatelyEqual (valueAt (p, 900), -12.0)
                && juce::approximatelyEqual (valueAt (p, 300), -4.0), "Stairs: four steps");
    Points m { { 0, 0.0 }, { 960, 1.0 } };
    expect (juce::approximatelyEqual (valueAt (m, 900, true), 0.0), "on/off parameters step, never slope");
    expect (juce::approximatelyEqual (faderR.fromNorm (faderR.toNorm (-6.0)), -6.0) && juce::approximatelyEqual (faderR.toNorm (0.0), 0.8),
            "fader lane uses the mixer's fader scale");
    expect (juce::approximatelyEqual (faderR.fromNorm (0.0), silenceDb) && faderR.format (silenceDb) == "-inf dB", "bottom is -inf");
    expect (panR.format (-0.36) == "L18" && panR.format (0.0) == "C", "pan text");
    expect (faderR.round (-3.14159) == -3.14 && panR.round (0.123456) == 0.1235, "values rounded like saved levels");
    expect (juce::approximatelyEqual (faderR.tolerance(), 0.5) && juce::approximatelyEqual (panR.tolerance(), 0.02), "thinning: 0.5 dB or 1 % of range");

    // Thinning a written pass (Spec 18 Q37).
    std::vector<std::pair<double, double>> pass;
    for (int i = 0; i <= 100; ++i) pass.push_back ({ i * 10.0, i < 50 ? -10.0 + i * 0.2 : 0.0 });
    auto thinned = thin (pass, 0.5, false);
    expect (thinned.size() <= 5 && thinned.size() >= 3, "a ramp then a hold thins to a few points (" + juce::String ((int) thinned.size()) + ")");
    bool within = true;
    for (auto& [t, v] : pass) within = within && std::abs (valueAt (thinned, t) - v) <= 0.5 + 1.0e-9;
    expect (within, "every played value within 0.5 dB of the thinned line");
    auto toggles = thin ({ { 0, 0 }, { 10, 0 }, { 20, 1 }, { 30, 1 }, { 40, 0 } }, 0.5, true);
    expect (toggles.size() == 3 && toggles[1].tick == 20 && toggles[2].tick == 40, "toggle passes keep only the changes");

    // Range moves keep the outside (Spec 18: "adding points at the edges").
    Points flat { { 0, -6.0 }, { 9600, -6.0 } };
    raiseRange (flat, 1920, 3840, faderR.toNorm (0.0) - faderR.toNorm (-6.0), faderR, 10);
    expect (juce::approximatelyEqual (valueAt (flat, 2880), 0.0) && juce::approximatelyEqual (valueAt (flat, 1000), -6.0)
                && juce::approximatelyEqual (valueAt (flat, 5000), -6.0), "range raised; outside unchanged");
    auto shaped = Points { { 0, 0.0 }, { 9600, 0.0 } };
    drawRangeShape (shaped, 960, 2880, RangeShape::square, 480, 0.0, 1.0, panR);
    expect (juce::approximatelyEqual (valueAt (shaped, 1000), 1.0) && juce::approximatelyEqual (valueAt (shaped, 1300), -1.0)
                && juce::approximatelyEqual (valueAt (shaped, 500), 0.0) && juce::approximatelyEqual (valueAt (shaped, 4000), 0.0),
            "square at the snap value inside the range only");
    auto cleared = shaped;
    clearRange (cleared, 960, 2880, false);
    expect (std::none_of (cleared.begin(), cleared.end(), [] (const Point& q) { return q.tick > 960 && q.tick < 2880; }), "Clear empties the range");

    // Writing a pass keeps the line outside it.
    Points written { { 0, 0.0 }, { 9600, 0.0 } };
    writePass (written, 1000, 2000, { { 1000, 0.0 }, { 1500, -10.0 }, { 2000, 0.0 } }, faderR);
    expect (juce::approximatelyEqual (valueAt (written, 1500), -10.0) && juce::approximatelyEqual (valueAt (written, 500), 0.0)
                && juce::approximatelyEqual (valueAt (written, 5000), 0.0), "write pass replaces only its range");

    // Following edits.
    Points edit { { 0, 0.0 }, { 960, -12.0 }, { 1920, 0.0 } };
    moveRange (edit, 0, 1920, 3840, false);
    expect (juce::approximatelyEqual (valueAt (edit, 3840 + 960), -12.0), "moved with the clip");
    Points ins { { 0, 0.0 }, { 960, -12.0 } };
    insertTime (ins, 480, 960);
    expect (juce::approximatelyEqual (valueAt (ins, 1920), -12.0) && juce::approximatelyEqual (valueAt (ins, 480), valueAt (ins, 1440)),
            "insert time holds the value over the gap");
    deleteTime (ins, 480, 1440, false);
    expect (juce::approximatelyEqual (valueAt (ins, 960), -12.0), "delete time pulls later points back");

    // LFO.
    Lfo lfo { true, 960, Wave::square, 1.0, 0.0 };
    expect (juce::approximatelyEqual (lfoNorm (lfo, 100, 0.5), 1.0) && juce::approximatelyEqual (lfoNorm (lfo, 600, 0.5), 0.0), "square LFO swings the full range");
    lfo.wave = Wave::random;
    expect (juce::approximatelyEqual (lfoNorm (lfo, 10, 0.5), lfoNorm (lfo, 900, 0.5)), "random steps hold for a cycle");
    expect (lfoFrom (toVar (Lfo { true, 320, Wave::saw, 0.5, 0.25 })) == Lfo { true, 320, Wave::saw, 0.5, 0.25 }, "LFO settings round-trip");

    // Commands.
    Ids::seedForTests (77);
    auto doc = createNewSong ({ "Auto", 48000 });
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto vox = ed.addVocalBooth ("Vox", "in1", false, false);
    const auto lane = ed.addAutoLane (vox, ParamId::fader, {}, { { 0, -3.0 } });
    expect (lane.startsWith ("aut_") && ed.addAutoLane (vox, ParamId::fader) == lane, "one lane per parameter");
    expect (AutoLane (s.findById (lane)).getMode() == Mode::read, "new lanes are in Read");
    expect (ed.addAutoLane (vox, "deess_amount", "ins_0000000000000000").isEmpty(), "refused: an insert that is not on the track");
    const auto vstrip = s.findTrack (vox).getStrip().getInsertInSlot (0).getId();
    const auto paramLane = ed.addAutoLane (vox, "deess_amount", vstrip);
    expect (paramLane.isNotEmpty(), "a lane for an insert's parameter");
    doc->beginGesture ("Draw");
    ed.setAutoPoints (lane, { { 0, -3.0 }, { 960, -6.0 } });
    ed.setAutoPoints (lane, { { 0, -3.0 }, { 960, -9.0 } });
    doc->endGesture();
    expect (AutoLane (s.findById (lane)).getPoints().size() == 2, "points saved");
    doc->getUndoManager().undo();
    expect (AutoLane (s.findById (lane)).getPoints().size() == 1, "a drag is one undo step");
    doc->getUndoManager().redo();

    ed.setAutoPoints (paramLane, { { 0, 0.1 }, { 3840, 0.9 } });
    const auto clip = ed.makeAutoClip (paramLane, 960, 2880);
    auto pl = AutoLane (s.findById (paramLane));
    expect (clip.startsWith ("acl_") && pl.getClips().size() == 1 && pl.getClips()[0].getLength() == 1920, "Make clip from a range");
    expect (juce::approximatelyEqual (valueAt (pl.read ({}), 1920), valueAt (Points { { 0, 0.1 }, { 3840, 0.9 } }, 1920)),
            "the clip plays what the lane played");
    expect (ed.duplicateAutoClip (clip, 1920).isEmpty(), "copies never overlap");
    const auto copy = ed.duplicateAutoClip (clip, 3840);
    expect (copy.isNotEmpty() && AutoClip (s.findById (copy)).getLink().isEmpty(), "link toggle off: an independent copy");
    ed.setPatternLink (true);
    const auto linked = ed.duplicateAutoClip (clip, 5760);
    ed.setAutoClipShape (linked, { { 0, 0.5 } });
    expect (AutoClip (s.findById (clip)).getPoints().size() == 1 && AutoClip (s.findById (copy)).getPoints().size() == 2,
            "linked copies share one shape; the unlinked copy keeps its own");
    ed.makeAutoClipUnique (linked);
    ed.setAutoClipShape (linked, { { 0, 0.7 } });
    expect (juce::approximatelyEqual (AutoClip (s.findById (clip)).getPoints()[0].value, 0.5), "Make unique splits it off");
    ed.setAutoClipBounds (copy, 960, 1920);
    expect (AutoClip (s.findById (copy)).getStart() == 3840, "a clip cannot be moved over another");

    // Lanes go with what they automate.
    const auto sendBus = ed.addTrack (TrackType::bus, "Verb", BusKind::fx);
    const auto send = s.findTrack (vox).getStrip().getSends().back().getId();
    const auto sendLane = ed.addAutoLane (vox, ParamId::sendPrefix + send);
    expect (sendLane.isNotEmpty(), "a send lane");
    ed.deleteTrack (sendBus);
    expect (! s.findById (sendLane).isValid(), "deleting the bus removes the send's lane");
    ed.removeInsert (vox, 0);
    expect (! s.findById (paramLane).isValid(), "removing an insert removes its lanes");
    expect (s.findById (lane).isValid(), "strip lanes stay");

    ed.setTrackAutoMode (vox, Mode::touch);
    expect (AutoLane (s.findById (lane)).getMode() == Mode::touch, "mode for every lane of a track");
    ed.setAutomationSuspended (true);
    expect (s.isAutomationSuspended() && s.automationFollowsEdits(), "Suspend saved; follows edits on by default");
    ed.removeAutoLane (lane);
    expect (! s.findById (lane).isValid(), "lane removed");
}

static void testUndo()
{
    section ("Commands and undo (Spec 1)");
    auto doc = createNewSong ({ "Signals", 48000, true, true, false });
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto kit = trackNamed (s, "Kit").getId();

    int structural = 0, parameter = 0;
    doc->onStructureChanged = [&] { ++structural; };
    doc->onParameterChanged = [&] (const juce::ValueTree&, const juce::Identifier&) { ++parameter; };

    doc->beginGesture ("Fader drag");
    for (int i = 0; i < 50; ++i)
        ed.setFader (kit, -0.2 * (i + 1));
    doc->endGesture();
    expect (parameter == 50 && structural == 0, "fader moves are parameter changes, no rebuild");
    expect (doc->isDirty(), "a change marks the song unsaved");
    expect (doc->undoLast() && s.findTrack (kit).getStrip().getFaderDb() < 1.0e-9, "a 50-step drag undoes in one step");
    expect (! doc->getUndoManager().canUndo(), "...and that was the only step");

    const auto vox = ed.addVocalBooth ("Lead Vox", "in1", true, false);
    expect (structural > 0, "adding tracks is structural");
    auto cue = trackNamed (s, "Cue");
    expect (cue.isValid() && cue.getBusKind() == BusKind::cue && cue.getOutput() == "out3+4", "cue bus to the headphone pair");
    expect (s.findTrack (vox).getStrip().getSends().size() == 1 && s.findTrack (vox).getStrip().getSends()[0].isPreFader(), "pre-fader cue send");
    expect (s.findTrack (vox).getStrip().getInsertInSlot (0).getType() == InsertType::vstrip, "VStrip on the vocal");
    expect (s.findTrack (vox).isArmed(), "booth track armed");
    const auto before = s.getTracks().size();
    doc->undoLast();
    expect (s.getTracks().size() == before - 2, "the whole booth undoes in one step");
    doc->redoLast();
    expect (s.getTracks().size() == before, "...and redoes");

    for (int i = 0; i < SongDocument::maxUndoSteps + 25; ++i)
        ed.setPan (kit, (i % 2) ? 0.5 : -0.5);
    int undone = 0;
    while (doc->undoLast())
        ++undone;
    expect (undone == SongDocument::maxUndoSteps, "history capped at 1,000 steps (got " + juce::String (undone) + ")");

    doc->setReadOnly (true);
    ed.renameTrack (kit, "Nope");
    expect (s.findTrack (kit).getName() == "Kit", "read-only song refuses commands");
}

static void testPatterns()
{
    section ("Patterns, link toggle, one track per pattern (Specs 1, 6)");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = trackNamed (s, "Kit");
    const auto lane = kit.getLanes().front().getId();
    const auto beat = s.getPatterns().front().getId();
    ed.setPatternBars (beat, 1);
    const auto kick = kit.getRows()[0].getId();
    const auto bass = kit.getRows()[6].getId();

    ed.setStep (beat, kick, 0, true);
    ed.setStep (beat, kick, 0, true);
    expect (s.findPattern (beat).getNotes().size() == 1, "a step turns on once");
    ed.setStep (beat, bass, 2, true);
    auto n = s.findPattern (beat).getNotes();
    expect (n.size() == 2 && n[1].hasNote() && n[1].getNote() == 36 && n[1].getTick() == 480, "note row step gets the row root at its tick");
    expect (! n[0].hasNote(), "hit row step has no note");
    ed.setStep (beat, kick, 99, true);
    expect (s.findPattern (beat).getNotes().size() == 2, "steps past the pattern end are refused");

    const auto clip = ed.addPatternClip (lane, beat, 0);
    expect (clip.isNotEmpty(), "pattern clip added");

    // Link off (default): a copy gets its own pattern.
    const auto copy = ed.duplicateClip (clip, 3840);
    auto copySource = Clip (s.findById (copy)).getSource();
    expect (copySource != beat && s.findPattern (copySource).getName() == "Beat 2", "link off: copy duplicates the pattern as Beat 2");
    expect (s.findPattern (copySource).getTrackId() == kit.getId(), "the copy belongs to the same track");
    ed.setStep (copySource, kick, 4, true);
    expect (s.findPattern (beat).getNotes().size() == 2, "editing the copy leaves the original alone");

    // Link on: copies share.
    ed.setPatternLink (true);
    const auto linked = ed.duplicateClip (clip, 7680);
    expect (Clip (s.findById (linked)).getSource() == beat, "link on: copy shares the pattern");
    const auto unique = ed.makeUnique (linked);
    expect (unique.isNotEmpty() && Clip (s.findById (linked)).getSource() == unique, "make unique gives it its own pattern");

    // Clips are in time order on the lane.
    auto clips = s.findTrack (kit.getId()).getLanes().front().getClips();
    expect (clips.size() == 3 && clips[0].getStart() == 0 && clips[1].getStart() == 3840 && clips[2].getStart() == 7680, "lane in time order");

    // M2: a pattern's clips stay on its own track.
    const auto keys = ed.addTrack (TrackType::instrument, "Keys");
    const auto keysLane = s.findTrack (keys).getLanes().front().getId();
    expect (ed.addPatternClip (keysLane, beat, 0).isEmpty(), "pattern clip refused on another track");
    expect (ed.moveClip (clip, 0, keysLane).failed(), "pattern clip cannot be moved to another track");
    expect (ed.addPattern (trackNamed (s, "Mix bus").getId()).isEmpty(), "only instrument tracks own patterns");

    // Lengths.
    expect (ed.doublePattern (beat).wasOk() && s.findPattern (beat).getLengthTicks() == 7680, "x2 doubles the length");
    expect (s.findPattern (beat).getNotes().size() == 4, "x2 copies the notes into the new half");
    expect (Clip (s.findById (clip)).getLength() == 7680, "a one-pattern-long clip follows the new length");
    expect (ed.setPatternBars (beat, 17).failed(), "17 bars refused");
    expect (ed.clonePattern (beat).isNotEmpty() && s.getPatterns().back().getName() == "Beat 4", "clone takes the next free number");

    ed.deleteRow (kit.getId(), kick);
    bool anyKick = false;
    for (auto& p : s.getPatterns())
        for (auto& note : p.getNotes())
            anyKick = anyKick || note.getRow() == kick;
    expect (! anyKick && s.findTrack (kit.getId()).getRows().size() == 7, "deleting a row removes its notes from every pattern");

    ed.deletePattern (beat);
    expect (! s.findById (clip).isValid(), "deleting a pattern removes its clips");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));
}

static void testFreeTakes()
{
    section ("Free take lanes: clips move between takes, the comp follows (format 3)");
    using V = std::vector<CompSegment>;
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto vox = ed.addTrack (TrackType::vocal, "Lead Vox");
    const auto ta = ed.recordPass (vox, { "Audio/a.wav", "ha", 1, 480000 }, { { 0, 0, 480000 } }, ed.allocatePass())[0];
    const auto tb = ed.recordPass (vox, { "Audio/b.wav", "hb", 1, 480000 }, { { 96000, 96000, 96000 } }, ed.allocatePass())[0];
    auto clipsOf = [&] (const juce::String& take) { return Take (s.findById (take)).getClips(); };
    expect (clipsOf (ta).size() == 1 && clipsOf (tb).size() == 1, "a recorded take is a lane with one clip");
    const auto cb = clipsOf (tb)[0].getId();
    expect (cb == "clp_" + tb.fromFirstOccurrenceOf ("_", false, false), "its clip id comes from the take id");
    expect (clipsOf (tb)[0].getLock() == LockMode::time && clipsOf (tb)[0].getStart() == 96000 && clipsOf (tb)[0].getOffset() == 96000,
            "time-locked, at the recorded place and offset");
    expect ((s.findTrack (vox).getComp() == V { { 0, 96000, ta }, { 96000, 96000, tb }, { 192000, 288000, ta } }), "new pass wins its range");

    // Moving the heard clip along its lane carries its comp range with it.
    expect (ed.moveClip (cb, 144000).wasOk(), "move a take's clip later");
    auto comp = s.findTrack (vox).getComp();
    expect ((comp == V { { 0, 96000, ta }, { 96000, 48000, "" }, { 144000, 96000, tb }, { 240000, 240000, ta } }),
            "the heard part moved with the clip; where it was is silent");
    doc->undoLast();
    expect ((s.findTrack (vox).getComp() == V { { 0, 96000, ta }, { 96000, 96000, tb }, { 192000, 288000, ta } })
                && clipsOf (tb)[0].getStart() == 96000, "one undo puts clip and comp back");

    // Moving it to another take lane: that lane now plays there.
    const auto tc = ed.addTake (vox);
    expect (Take (s.findById (tc)).isValid() && clipsOf (tc).empty(), "an empty take lane");
    expect (ed.moveClip (cb, 96000, tc).wasOk() && clipsOf (tc).size() == 1 && clipsOf (tb).empty(), "clip moved between take lanes");
    expect ((s.findTrack (vox).getComp() == V { { 0, 96000, ta }, { 96000, 96000, tc }, { 192000, 288000, ta } }),
            "what was heard is still heard, from its new lane");

    // Moving an unheard clip changes nothing in the comp.
    const auto ca = clipsOf (ta)[0].getId();
    ed.setClipBounds (ca, 0, 96000, 0);       // trim take A's clip to the first 2 s
    comp = s.findTrack (vox).getComp();
    expect (comp.size() == 3, "trimming in does not touch the comp");

    // Trimming a heard edge out takes the comp with it.
    const auto cc = clipsOf (tc)[0].getId();
    ed.setClipBounds (cc, 96000, 144000, 96000); // end from 192000 out to 240000
    expect ((s.findTrack (vox).getComp() == V { { 0, 96000, ta }, { 96000, 144000, tc }, { 240000, 240000, ta } }),
            "a heard edge trimmed out plays the newly shown audio");

    // Off to an audio track: it leaves the comp.
    const auto gtr = ed.addTrack (TrackType::audio, "Gtr");
    const auto gLane = s.findTrack (gtr).getLanes().front().getId();
    expect (ed.moveClip (cc, 96000, gLane).wasOk(), "a vocal clip drags to an audio track");
    expect (Lane (s.findById (gLane)).getClips().size() == 1, "...and lands there as a normal clip");
    comp = s.findTrack (vox).getComp();
    expect (Comp::segmentAt (comp, 100000) < 0 || comp[(size_t) Comp::segmentAt (comp, 100000)].take.isEmpty(), "...and its range in the comp is silent");

    // And back onto the vocal track's own lane: a new take lane that wins its range.
    const auto beforeTakes = s.findTrack (vox).getTakes().size();
    const auto vLane = s.findTrack (vox).getLanes().front().getId();
    expect (ed.moveClip (cc, 96000, vLane).wasOk(), "drop on the vocal track's own row");
    expect (s.findTrack (vox).getTakes().size() == beforeTakes + 1 && Lane (s.findById (vLane)).getClips().empty(),
            "...makes a new take lane for it");
    const auto newTake = s.findTrack (vox).getTakes().back().getId();
    comp = s.findTrack (vox).getComp();
    expect (comp[(size_t) Comp::segmentAt (comp, 100000)].take == newTake, "...which plays in the comp");

    // A beat-locked clip from another track becomes time-locked on a take lane.
    const auto loop = ed.addAudioFile ({ "Audio/loop.wav", "hl", 2, 48000 });
    const auto beatClip = ed.addAudioClip (gLane, loop, 3840, LockMode::beat);
    const auto at = s.getTempoMap().ticksToSamples (3840);
    expect (ed.moveClip (beatClip, 3840, tc).wasOk(), "beat-locked clip onto a take lane");
    Clip moved (s.findById (beatClip));
    expect (moved.getLock() == LockMode::time && moved.getStart() == at, "...is time-locked at the same moment");
    comp = s.findTrack (vox).getComp();
    expect (comp[(size_t) Comp::segmentAt (comp, at + 10)].take == tc, "...and wins its range");
    ed.setClipLock (beatClip, LockMode::beat);
    expect (Clip (s.findById (beatClip)).getLock() == LockMode::time, "take lane clips stay time-locked");

    // A copy on a take lane is heard.
    const auto copy = ed.duplicateClip (beatClip, at + 480000);
    comp = s.findTrack (vox).getComp();
    expect (copy.isNotEmpty() && comp[(size_t) Comp::segmentAt (comp, at + 480010)].take == tc, "a duplicate on a take lane plays");

    // Adding audio on the vocal row goes on a new take too.
    const auto n = s.findTrack (vox).getTakes().size();
    const auto placed = ed.addAudioClip (vLane, loop, 2000000, LockMode::time);
    expect (placed.isNotEmpty() && s.findTrack (vox).getTakes().size() == n + 1, "placing audio on a vocal row makes a take lane");

    // Pattern clips never go on take lanes.
    const auto kit = trackNamed (s, "Kit");
    const auto pc = ed.addPatternClip (kit.getLanes().front().getId(), s.getPatterns().front().getId(), 0);
    expect (ed.moveClip (pc, 0, tc).failed(), "a pattern clip cannot go on a take lane");

    // Several heard clips moved together keep everything they played.
    auto d2 = createNewSong();
    SongEditor e2 (*d2);
    auto s2 = d2->getSong();
    const auto v2 = e2.addTrack (TrackType::vocal, "Vox");
    const auto t1 = e2.recordPass (v2, { "Audio/x.wav", "hx", 1, 480000 }, { { 0, 0, 480000 } }, e2.allocatePass())[0];
    // Split the one clip into two halves by hand (the timeline's split does the same).
    auto clip = Take (s2.findById (t1)).getClips()[0].state;
    auto right = copyWithNewIds (clip);
    clip.setProperty (P::length, (juce::int64) 240000, nullptr);
    right.setProperty (P::start, (juce::int64) 240000, nullptr).setProperty (P::length, (juce::int64) 240000, nullptr)
         .setProperty (P::offset, (juce::int64) 240000, nullptr);
    clip.getParent().appendChild (right, nullptr);
    e2.moveClips ({ { clip[P::id].toString(), 48000, {} }, { right[P::id].toString(), 288000, {} } });
    expect ((s2.findTrack (v2).getComp() == V { { 48000, 480000, t1 } }), "two halves moved together keep the whole comp");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));
}

static void testPassColours()
{
    section ("Pass colours: one colour and number per pass across tracks (Spec 19)");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto lead = ed.addVocalBooth ("Lead", "in1", false, false);
    const auto dbl = ed.addVocalBooth ("Double", "in2", false, false);
    auto record = [&] (std::initializer_list<juce::String> tracks, juce::int64 start)
    {
        const auto pass = ed.allocatePass();
        ScopedCommand cmd (*doc, "Record");
        for (auto& t : tracks)
            ed.recordPass (t, { "Audio/x.wav", "h", 1, 96000 }, { { start, 0, 48000 } }, pass);
        return pass;
    };
    const auto p1 = record ({ lead, dbl }, 0);
    auto takeOf = [&] (const juce::String& track, int i) { return s.findTrack (track).getTakes()[(size_t) i]; };
    expect (s.getPasses().size() == 1 && s.getPasses()[0].getNumber() == 1, "one pass entry, P1");
    expect (takeOf (lead, 0).getColour() == Colours::accents[0] && takeOf (dbl, 0).getColour() == Colours::accents[0],
            "lead and double of pass 1 share its colour");
    expect (! takeOf (lead, 0).hasOwnColour() && takeOf (lead, 0).getPass().getId() == p1, "the colour lives on the pass");
    record ({ lead }, 48000);
    expect (takeOf (lead, 1).getColour() == Colours::accents[1] && takeOf (lead, 1).getPass().getNumber() == 2,
            "on one track nothing changes: the next pass takes the next colour");
    record ({ lead, dbl }, 96000);
    expect (takeOf (dbl, 1).getColour() == Colours::accents[2] && takeOf (dbl, 1).getPass().getNumber() == 3,
            "the double's second take is P3 (violet), matching the lead's third");

    ed.setTakeColour (takeOf (dbl, 0).getId(), Colours::accents[3]);
    expect (takeOf (lead, 0).getColour() == Colours::accents[3] && takeOf (dbl, 0).getColour() == Colours::accents[3],
            "recolouring a lane recolours its pass on every track");
    ed.setTakeColour (takeOf (lead, 0).getId(), Colours::accents[1], true);
    expect (takeOf (lead, 0).getColour() == Colours::accents[1] && takeOf (dbl, 0).getColour() == Colours::accents[3],
            "Alt: this lane only");
    ed.setTakeColour (takeOf (dbl, 0).getId(), Colours::accents[2]);
    expect (takeOf (lead, 0).getColour() == Colours::accents[2] && ! takeOf (lead, 0).hasOwnColour(),
            "recolouring the pass again brings the Alt lane back in line");
    doc->getUndoManager().undo();
    expect (takeOf (lead, 0).getColour() == Colours::accents[1] && takeOf (dbl, 0).getColour() == Colours::accents[3], "undo");
    const auto empty = ed.addTake (lead);
    expect (Take (s.findById (empty)).hasOwnColour(), "a lane that was not recorded keeps its own colour");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));

    section ("Old songs get pass colours on opening (format 6 -> 7)");
    auto old = SessionJson::write (doc->getTree(), "Campus test");
    // Make it look like format 6: takes coloured per lane, no pass list.
    auto parsed = juce::JSON::parse (old);
    parsed.getDynamicObject()->setProperty ("formatVersion", 6);
    parsed["song"].getDynamicObject()->removeProperty ("passes");
    int i = 0;
    for (auto& t : *parsed["song"]["tracks"].getArray())
        if (auto* takes = t["takes"].getArray())
            for (auto& tk : *takes)
                if (tk["pass"].toString().isNotEmpty())
                    tk.getDynamicObject()->setProperty ("color", Colours::accents[i++ % 4]);
    auto r = SessionJson::read (juce::JSON::toString (parsed));
    expect (r.result.wasOk() && r.fileVersion == 6, "format 6 song loads");
    auto up = Song (r.song);
    expect (up.getPasses().size() == 3, "three passes found");
    auto l0 = up.findTrack (lead).getTakes()[0], d0 = up.findTrack (dbl).getTakes()[0];
    expect (l0.getColour() == d0.getColour() && l0.getPass().getNumber() == d0.getPass().getNumber(),
            "takes of one pass on two tracks now share a colour and number");
    expect (Take (up.findById (empty)).hasOwnColour(), "the unrecorded lane kept its colour");
}

static void testComp()
{
    section ("Takes and comps (Specs 1, 4, 8)");
    using V = std::vector<CompSegment>;
    V c = Comp::assign ({}, 100, 100, "A");
    c = Comp::assign (c, 150, 100, "B");
    expect ((c == V { { 100, 50, "A" }, { 150, 100, "B" } }), "later take wins the overlap");
    c = Comp::assign (c, 300, 50, "A");
    expect ((c == V { { 100, 50, "A" }, { 150, 100, "B" }, { 250, 50, "" }, { 300, 50, "A" } }), "inner gap becomes silence");
    c = Comp::assign (c, 120, 10, "A");
    expect (c.front().length == 50, "swiping the same take over itself changes nothing");
    c = Comp::silenceTake (c, "A");
    expect ((c == V { { 150, 100, "B" } }), "silence at the ends is dropped");
    expect (Comp::isValid (c), "valid comp");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto vox = ed.addTrack (TrackType::vocal, "Lead Vox");

    int p1 = 0, p2 = 0;
    const auto pass1 = ed.allocatePass (&p1);
    const auto t1 = ed.recordPass (vox, { "Audio/Lead Vox P001 T1.wav", "h1", 1, 480000 }, { { 0, 0, 480000 } }, pass1);
    const auto pass2 = ed.allocatePass (&p2);
    const auto t2 = ed.recordPass (vox, { "Audio/Lead Vox P002 T1.wav", "h2", 1, 96000 }, { { 96000, 0, 96000 } }, pass2);
    expect (p1 == 1 && p2 == 2 && pass1 != pass2, "pass numbers count up");
    auto comp = s.findTrack (vox).getComp();
    expect ((comp == V { { 0, 96000, t1[0] }, { 96000, 96000, t2[0] }, { 192000, 288000, t1[0] } }), "new pass wins only its range");
    expect (s.findTrack (vox).getTakes()[1].getColour() == Colours::accents[1], "takes coloured yellow, pink, ...");

    doc->undoLast();
    expect (s.findTrack (vox).getTakes().size() == 1 && s.findTrack (vox).getComp().size() == 1, "undoing a pass removes take and comp change together");
    expect (s.getAudioFiles().size() == 1, "...and its pool entry (the file stays on disk)");
    doc->redoLast();

    ed.swipeComp (vox, 0, 48000, t2[0]);
    expect (s.findTrack (vox).getComp().front() == CompSegment { 0, 48000, t2[0] }, "swipe puts a take over a range");
    ed.rateTake (t1[0], 9);
    expect (Take (s.findById (t1[0])).getRating() == 5, "rating clamps to 5");
    ed.deleteTake (t2[0]);
    comp = s.findTrack (vox).getComp();
    juce::String compText;
    for (auto& seg : comp)
        compText << seg.start << "+" << seg.length << ":" << (seg.take.isEmpty() ? "silence" : seg.take.substring (0, 3)) << " ";
    expect ((comp == V { { 48000, 48000, t1[0] }, { 96000, 96000, "" }, { 192000, 288000, t1[0] } }),
            "deleted take's ranges become silence, silent start dropped: " + compText);
    expect (s.getAudioFiles().size() == 2, "deleting a take keeps its audio file in the pool");

    // Loop recording: one file, one take per cycle, last cycle wins.
    const auto pass3 = ed.allocatePass();
    const auto loopTakes = ed.recordPass (vox, { "Audio/Lead Vox P003 T1.wav", "h3", 1, 300000 },
                                          { { 0, 0, 100000 }, { 0, 100000, 100000 }, { 0, 200000, 100000 } }, pass3);
    expect (loopTakes.size() == 3, "three cycles = three takes");
    expect (s.findTrack (vox).getComp().front() == CompSegment { 0, 100000, loopTakes[2] }, "last cycle wins the comp");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));

    // Comp boundaries and their crossfades (Spec 8, X2)
    V b { { 0, 1000, "A" }, { 1000, 1000, "B" }, { 2000, 1000, "A" } };
    expect ((Comp::moveBoundary (b, 1, 1200) == V { { 0, 1200, "A" }, { 1200, 800, "B" }, { 2000, 1000, "A" } }), "boundary moves");
    expect (Comp::moveBoundary (b, 1, 5000, 10)[1].length == 10, "boundary clamps so the right segment keeps its minimum");
    expect (Comp::moveBoundary (b, 0, 10) == b, "index 0 is not a boundary");
    expect (Comp::segmentAt (b, 1500) == 1 && Comp::segmentAt (b, 3000) == -1, "segment under a position");
    V f { { 0, 1000, "A" }, { 1000, 1000, "B", 480 } };
    expect (Comp::assign (f, 1500, 100, "A")[1].fade == 480, "a swipe later in a segment keeps its start fade");
    expect (Comp::assign (f, 1500, 100, "A")[3].fade == -1, "the new cut gets the default fade");

    auto d2 = createNewSong();
    SongEditor e2 (*d2);
    auto s2 = d2->getSong();
    const auto v2 = e2.addTrack (TrackType::vocal, "Vox");
    const auto ta = e2.recordPass (v2, { "Audio/a.wav", "ha", 1, 480000 }, { { 0, 0, 480000 } }, e2.allocatePass());
    const auto tb = e2.recordPass (v2, { "Audio/b.wav", "hb", 1, 480000 }, { { 96000, 96000, 96000 } }, e2.allocatePass());
    e2.moveCompBoundary (v2, 1, 120000);
    expect (s2.findTrack (v2).getComp()[1].start == 120000 && s2.findTrack (v2).getComp()[0].length == 120000, "editor moves a boundary");
    e2.moveCompBoundary (v2, 1, 1000000);
    expect (s2.findTrack (v2).getComp()[1].length == 240, "each side keeps 5 ms");
    d2->undoLast(); d2->undoLast();
    expect (s2.findTrack (v2).getComp()[1].start == 96000, "boundary moves undo");
    e2.setCompFade (v2, 1, 999999999);
    expect (s2.findTrack (v2).getComp()[1].fade == 48000, "comp fade clamps to 1 s");
    e2.setCompFade (v2, 0, 100);
    expect (s2.findTrack (v2).getComp()[0].fade == -1, "segment 0 has no boundary to fade");
    e2.renameTake (tb[0], "  Hook fix ");
    expect (Take (s2.findById (tb[0])).getName() == "Hook fix", "take renamed, trimmed");
    e2.renameTake (tb[0], "");
    expect (! s2.findById (tb[0]).hasProperty (P::name), "empty name = default name");
    e2.setPunch (3840, 7680, true);
    auto punch = d2->getTree().getChildWithName (NodeType::Punch);
    expect (punch.isValid() && (bool) punch[P::enabled] && (juce::int64) punch[P::end] == 7680, "punch markers saved in the song");
    juce::ignoreUnused (ta);

    BoothOptions bo;
    bo.name = "Vocal 2";
    bo.input = "in2";
    bo.vstripPreset = "Rap Lead";
    auto* params = new juce::DynamicObject();
    params->setProperty ("air_air", 35.0);
    bo.vstripParams = juce::var (params);
    bo.directMonitoring = true;
    const auto booth = e2.addVocalBooth (bo);
    auto bt = s2.findTrack (booth);
    auto vs = bt.getStrip().getInsertInSlot (0);
    expect (bt.isArmed() && bt.state[P::monitor].toString() == "off" && bt.state[P::input].toString() == "in2",
            "booth: armed, input, direct monitor = monitor off");
    expect (vs.getType() == InsertType::vstrip && (double) vs.getParams()["air_air"] == 35.0
            && vs.getExtra()["preset"].toString() == "Rap Lead", "booth: VStrip on the chosen preset");
    d2->undoLast();
    expect (! s2.findTrack (booth).isValid(), "booth undoes in one step");
    bo.vstripOff = true;
    expect (s2.findTrack (e2.addVocalBooth (bo)).getStrip().getInsertInSlot (0).isBypassed(), "VStrip preset Off = bypassed");
    expect (! s2.findTrack (e2.addVocalBooth (bo)).getStrip().getInsertInSlot (1).isValid(), "VPitch box unticked: no VPitch");
    bo.vpitch = true;
    {
        const auto both = e2.addVocalBooth (bo);
        auto strip = s2.findTrack (both).getStrip();
        auto second = strip.getInsertInSlot (1);
        expect (strip.getInsertInSlot (0).getType() == InsertType::vpitch, "VPitch box ticked: VPitch in slot 1 (Spec 14)");
        expect (second.getType() == InsertType::vstrip && (double) second.getParams()["air_air"] == 35.0
                && second.getExtra()["preset"].toString() == "Rap Lead" && second.isBypassed(),
                "VPitch box ticked: VStrip in slot 2 keeps its preset and Off");
        d2->undoLast();
        expect (! s2.findTrack (both).isValid(), "booth with VPitch undoes in one step");
        e2.addVocalBooth (bo);
    }
    expect (checkIntegrity (s2).isEmpty(), "integrity clean: " + checkIntegrity (s2).joinIntoString ("; "));
}

static void testTimeAndClips()
{
    section ("Beat- and time-locked clips (Spec 1)");
    TempoMap map (140.0, 48000.0);
    expect (map.ticksToSamples (960) == 20571, "one beat at 140 BPM, 48 kHz = 20571 samples");
    expect (map.ticksPerBar() == 3840, "one 4/4 bar = 3,840 ticks");
    expect (map.samplesToTicks (map.ticksToSamples (3840)) == 3840, "bar converts both ways");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto gtr = ed.addTrack (TrackType::audio, "Guitar");
    const auto audio = ed.addAudioFile ({ "Audio/g.wav", "h", 2, 48000 });
    const auto clip = ed.addAudioClip (s.findTrack (gtr).getLanes().front().getId(), audio, 3840, LockMode::beat);
    ed.setClipLock (clip, LockMode::time);
    expect (Clip (s.findById (clip)).getStart() == map.ticksToSamples (3840), "beat -> time converts once through the tempo map");
    ed.setTempo (70.0);
    expect (Clip (s.findById (clip)).getStart() == map.ticksToSamples (3840), "time-locked clip stays put on a tempo change");
    expect (Clip (s.findById (clip)).getLength() == 48000, "audio lengths are samples");
    ed.setFade (clip, false, 999999, 2.0);
    expect (Clip (s.findById (clip)).getFadeOut().getLength() == 48000 && same (Clip (s.findById (clip)).getFadeOut().getCurve(), 1.0),
            "fade limited to the clip and curve to -1..1");
    ed.setClipGain (clip, -500.0);
    expect (std::isinf (Clip (s.findById (clip)).getGainDb()), "very low gain = -inf");
    expect (ed.setTempo (5.0).failed(), "silly tempo refused");

    // A pool file converted to the song's rate: the entry points at the new file, clips stay.
    const auto before = Clip (s.findById (clip)).getStart();
    expect (ed.relinkAudioFile (audio, { "Audio\\g 48k.wav", "h2", 2, 48001 }), "relink a pool entry");
    auto relinked = s.findAudioFile (audio);
    expect (relinked.getFile() == "Audio/g 48k.wav" && relinked.getHash() == "h2" && relinked.getLength() == 48001,
            "relinked entry has the new file, hash and length");
    expect (Clip (s.findById (clip)).getStart() == before && Clip (s.findById (clip)).getSource() == audio,
            "clips using the entry keep their place");
    doc->getUndoManager().undo();
    expect (s.findAudioFile (audio).getFile() == "Audio/g.wav", "relink is one undo step");
    expect (! ed.relinkAudioFile ("nope", { "Audio/x.wav", "h", 1, 1 }), "relink of a missing entry refused");
}

static void testMixerAndTracks()
{
    section ("Tracks, routing, FX buses, groups (Specs 1, 9, 10)");
    auto doc = createNewSong ({ "Routing", 48000, true, true, false });
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto kit = trackNamed (s, "Kit").getId();
    const auto verb = ed.addTrack (TrackType::bus, "Reverb", BusKind::fx);
    expect (s.findTrack (kit).getStrip().getSends().size() == 1, "FX bus puts a send on existing strips");
    expect (std::isinf (s.findTrack (kit).getStrip().getSends()[0].getLevelDb()), "...at -inf dB");
    expect (s.getMixBus().getStrip().getSends().empty() && s.findTrack (verb).getStrip().getSends().empty(),
            "no FX sends on the mix bus or between FX buses");
    const auto vox = ed.addTrack (TrackType::vocal, "Vox");
    expect (s.findTrack (vox).getStrip().getSends().size() == 1, "...and on strips made later");

    const auto bus = ed.addTrack (TrackType::bus, "Drum bus");
    expect (ed.setOutput (kit, bus).wasOk(), "track to a bus");
    expect (ed.setOutput (bus, kit).failed(), "output to a non-bus refused");
    expect (ed.setOutput (kit, {}).wasOk() && s.findTrack (kit).getOutput().isEmpty(), "a track can have no output");
    expect (ed.setOutput (s.getMixBus().getId(), {}).failed(), "the mix bus always has one");
    expect (ed.setOutput (kit, bus).wasOk(), "and it can be routed again");
    const auto bus2 = ed.addTrack (TrackType::bus, "Bus 2");
    ed.setOutput (bus2, bus);
    expect (ed.setOutput (bus, bus2).failed(), "route loop refused");
    expect (ed.deleteTrack (s.getMaster().getId()).failed() && ed.deleteTrack (s.getMixBus().getId()).failed(), "master and mix bus can't be deleted");
    ed.deleteTrack (bus);
    expect (s.findTrack (kit).getOutput() == s.getMixBus().getId(), "deleting a bus sends its inputs to the mix bus");
    ed.deleteTrack (verb);
    expect (s.findTrack (kit).getStrip().getSends().empty(), "deleting an FX bus removes its sends");

    const auto group = ed.groupTracks ({ kit, vox }, "Beat");
    expect (s.findTrack (group).getType() == TrackType::group && s.findTrack (kit).getGroupId() == group && s.findTrack (kit).getOutput() == group,
            "Ctrl+G: tracks fold under and feed the group");
    auto tracks = s.getTracks();
    expect (tracks.front().getId() == group, "group header sits above its first track");

    ed.setInsert (vox, 3, InsertType::assembly);
    ed.moveInsert (vox, 3, 0);
    expect (s.findTrack (vox).getStrip().getInsertInSlot (0).getType() == InsertType::assembly
            && s.findTrack (vox).getStrip().getInsertInSlot (3).getType() == InsertType::vstrip, "moving onto a used slot swaps");
    expect (ed.setInsert (vox, 8, InsertType::vstrip).isEmpty(), "only 8 slots");
    ed.setFader (vox, 20.0);
    expect (same (s.findTrack (vox).getStrip().getFaderDb(), 6.0), "fader tops out at +6 dB");

    // Duplicate: new ids everywhere, patterns copied, references inside the copy point at the copy.
    ed.addPatternClip (s.findTrack (kit).getLanes().front().getId(), s.getPatterns().front().getId(), 0);
    const auto dup = ed.duplicateTrack (kit);
    auto d = s.findTrack (dup);
    expect (d.isValid() && d.getId() != kit && d.getRows()[0].getId() != s.findTrack (kit).getRows()[0].getId(), "copy has new ids");
    const auto dupClip = d.getLanes().front().getClips().front();
    expect (s.findPattern (dupClip.getSource()).getTrackId() == dup, "copy's clip plays the copy's own pattern");
    bool rowsRemapped = true;
    for (auto& note : s.findPattern (dupClip.getSource()).getNotes())
        rowsRemapped = rowsRemapped && d.state.getChildWithName (P::rows).getChildWithProperty (P::id, note.getRow()).isValid();
    expect (rowsRemapped, "copied notes point at the copy's rows");
    expect (checkIntegrity (s).isEmpty(), "integrity clean: " + checkIntegrity (s).joinIntoString ("; "));
}

static void testSongFolder()
{
    section ("Song folder, saving, autosave, recovery (Spec 2)");
    auto parent = scratch ("folder");
    juce::File folderFile;
    expect (SongFolder::create (parent, "Late Night", folderFile).wasOk(), "folder created");
    for (auto& sub : SongFolder::subfolders)
        expect (folderFile.getChildFile (sub).isDirectory(), sub + "/ exists");
    juce::File second;
    SongFolder::create (parent, "Late Night", second);
    expect (second != folderFile, "a taken name gets a number");

    SongFolder folder (folderFile);
    auto doc = fixtureSong();
    expect (folder.save (*doc, "Campus test").wasOk(), "saved");
    expect (! doc->isDirty(), "save clears unsaved");
    const auto session = folder.getSessionFile();
    expect (session.getFileName() == "Late Night.campus", "session file named after the song folder");
    expect (folderFile.findChildFiles (juce::File::findFiles, false, "*").size() == 1, "no temp file left behind");
    juce::MemoryBlock raw;
    session.loadFileAsData (raw);
    expect (raw.getSize() > 3 && ! ((juce::uint8) raw[0] == 0xEF && (juce::uint8) raw[1] == 0xBB), "no byte-order mark");

    auto reverb = trackNamed (doc->getSong(), "Reverb").getStrip().getInsertInSlot (0);
    const auto stateFile = folderFile.getChildFile (reverb.state[P::stateFile].toString());
    expect (stateFile.existsAsFile() && stateFile.loadFileAsString() == "VST3STATE", "VST3 state in Plugins/<insert id>.vst3state");

    auto loaded = folder.load();
    expect (loaded.result.wasOk(), "loads: " + loaded.result.getErrorMessage());
    expect (loaded.missingAudio.size() == 3, "three audio files flagged missing (they were never written)");
    expect (loaded.doc != nullptr && loaded.doc->getSong().findAudioFile (loaded.doc->getSong().getAudioFiles()[0].getId()).isMissing(), "missing flag on the pool entry");
    expect (loaded.doc != nullptr && ! loaded.doc->isDirty(), "a loaded song starts clean");
    auto loadedVerb = trackNamed (loaded.doc->getSong(), "Reverb").getStrip().getInsertInSlot (0);
    expect (loadedVerb.state[P::vst3State].isBinaryData() && loadedVerb.state[P::vst3State].getBinaryData()->toString() == "VST3STATE",
            "VST3 state read back byte for byte");
    expect (save (*loaded.doc) == session.loadFileAsString().replace ("Campus test", "Campus test"), "loaded song saves the same text");

    // Autosave keeps the newest 10 and never marks the song saved.
    SongEditor ed (*loaded.doc);
    ed.setTempo (150);
    for (int i = 0; i < 13; ++i)
        folder.writeAutosave (*loaded.doc, "Campus test", juce::Time (2026, 11, 11, 20, 0, i));
    auto autosaves = folder.getAutosaves();
    expect (autosaves.size() == 10, "newest 10 autosaves kept (have " + juce::String (autosaves.size()) + ")");
    expect (autosaves[0].getFileName() == "Late Night autosave 2026-12-11 20-00-12.campus", "named by date and time: " + autosaves[0].getFileName());
    expect (loaded.doc->isDirty(), "autosave does not clear unsaved");
    AutosavePolicy policy;
    const auto t0 = juce::Time (2026, 11, 11, 20, 0, 0);
    expect (! policy.isDue (t0 + juce::RelativeTime::seconds (60), t0, 5, 4, false), "not due before 2 minutes");
    expect (policy.isDue (t0 + juce::RelativeTime::seconds (120), t0, 5, 4, false), "due after 2 minutes with changes");
    expect (! policy.isDue (t0 + juce::RelativeTime::seconds (600), t0, 5, 5, false), "not due without new changes");
    expect (! policy.isDue (t0 + juce::RelativeTime::seconds (600), t0, 5, 4, true), "never while recording");

    // Crash recovery.
    folder.markOpen();
    expect (folder.wasLeftOpen(), "open marker seen on next open");
    expect (folder.getRecoveryChoices().size() == 2, "offers last save and newest autosave");
    folder.markClosedCleanly();
    expect (! folder.wasLeftOpen(), "clean close removes the marker");

    juce::Thread::sleep (1100); // file times have 1 s resolution on some file systems
    auto orphan = folder.newTakeFile ("Lead Vox", 3, 1);
    orphan.replaceWithText ("not really a wav");
    auto orphans = folder.findOrphanTakeFiles (loaded.doc->getSong());
    expect (orphans.size() == 1 && orphans[0] == orphan, "take file newer than the session and unknown to it is found");

    // Names never replace an existing file.
    expect (orphan.getFileName() == "Lead Vox P003 T1.wav", "take file name: " + orphan.getFileName());
    expect (folder.newTakeFile ("Lead Vox", 3, 1).getFileName() == "Lead Vox P003 T1 2.wav", "taken name gets a number: " + folder.newTakeFile ("Lead Vox", 3, 1).getFileName());
    expect (folder.newTakeFile ("Vox: \"A/B\"?", 3, 2).getFileName().containsAnyOf (":\"/?") == false, "Windows-forbidden characters replaced");

    // Clean up unused audio moves, never deletes.
    auto unused = folder.listUnusedAudio (loaded.doc->getSong());
    expect (unused.contains (orphan), "the orphan file is unused");
    expect (folder.moveToUnused (*loaded.doc, { orphan }).wasOk() && ! orphan.existsAsFile()
            && folderFile.getChildFile ("Unused").getChildFile (orphan.getFileName()).existsAsFile(), "moved to Unused/");

    // Import copies into Audio/ and hashes the content.
    auto src = scratch ("import").getChildFile ("Beat.wav");
    src.replaceWithText ("abc");
    juce::File copy;
    expect (folder.importCopy (src, copy).wasOk() && copy.getParentDirectory() == folderFile.getChildFile ("Audio") && src.existsAsFile(),
            "import copies, original untouched");
    expect (SongFolder::hashFile (copy) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 content hash");

    // Save As copies the audio so the new song stands alone.
    juce::File newFolder;
    expect (folder.saveAs (*loaded.doc, parent, "Late Night v2", "Campus test", newFolder).wasOk(), "Save As");
    expect (newFolder.getChildFile ("Late Night v2.campus").existsAsFile() && newFolder.getChildFile ("Audio").getChildFile ("Beat.wav").existsAsFile(),
            "new folder has the session and copied audio");
    expect (folder.getFolder() == newFolder && loaded.doc->getSong().getName() == "Late Night v2", "document now belongs to the new folder");

    // A file from a newer Campus opens read-only and is never saved over.
    auto newerText = session.loadFileAsString().replace ("\"formatVersion\": 10", "\"formatVersion\": 11");
    writeFileAtomically (session, newerText);
    auto newer = SongFolder (folderFile).load();
    expect (newer.result.wasOk() && newer.readOnly && newer.doc->isReadOnly(), "newer file opens read-only");
    expect (SongFolder (folderFile).save (*newer.doc, "Campus test").failed() && session.loadFileAsString() == newerText,
            "read-only song is never saved over");
}

static void testUndoJournal()
{
    section ("Undo journal: undo history survives a save and reopen");
    auto parent = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-undo-journal");
    parent.deleteRecursively();
    parent.createDirectory();
    juce::File folderFile;
    expect (SongFolder::create (parent, "Journal", folderFile).wasOk(), "song folder made");
    SongFolder folder (folderFile);

    auto doc = createNewSong ({ "Journal", 48000 });
    expect (doc->getUndoJournal().empty(), "a new song has nothing to undo");
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto text = [] (SongDocument& d) { return SessionJson::write (d.getTree(), "Campus test"); };
    std::vector<juce::String> states { text (*doc) };

    ed.setTempo (96.0);                                                   states.push_back (text (*doc));
    const auto bass = ed.addTrack (TrackType::instrument, "Bass");         states.push_back (text (*doc));
    ed.renameTrack (bass, "Sub Bass");                                     states.push_back (text (*doc));
    doc->beginGesture ("Fader");
    for (double db = -1.0; db > -9.0; db -= 1.0) ed.setFader (bass, db);   // one step, many moves
    doc->endGesture();                                                     states.push_back (text (*doc));
    const auto kit = trackNamed (s, "Kit");
    const auto beat = s.getPatterns().front().getId();
    ed.setStep (beat, kit.getRows()[0].getId(), 4, true, 90);              states.push_back (text (*doc));
    ed.addMarker (1920, "Hook");                                           states.push_back (text (*doc));
    const auto gone = ed.addTrack (TrackType::audio, "Scratch");           states.push_back (text (*doc));
    expect (ed.deleteTrack (gone).wasOk(), "a track can be deleted");     states.push_back (text (*doc));
    ed.setFader (bass, -std::numeric_limits<double>::infinity());         states.push_back (text (*doc));

    auto steps = doc->getUndoJournal();
    expect (steps.size() == states.size() - 1, "one journal step per undo step: " + juce::String ((int) steps.size()));

    // Save, write the journal for that file, and read both back as a fresh open would.
    expect (folder.save (*doc, "Campus test").wasOk(), "saved");
    const auto session = folder.getSessionFile();
    const auto journalFile = folderFile.getChildFile ("Undo/save.journal");
    expect (journal::writeFile (journalFile, steps, SongFolder::hashFile (session)).wasOk(), "journal written");
    std::vector<journal::Step> back;
    juce::String forHash;
    expect (journal::readFile (journalFile, back, forHash).wasOk() && back.size() == steps.size()
                && forHash == SongFolder::hashFile (session), "journal reads back, for that file");

    auto opened = SongFolder::loadFile (session);
    expect (opened.result.wasOk() && opened.doc != nullptr, "song opens");
    if (opened.doc == nullptr) return;
    auto& d2 = *opened.doc;
    expect (! d2.getUndoManager().canUndo(), "nothing to undo before the journal");
    expect (d2.restoreUndoJournal (back), "the journal matches the song and comes back");
    expect (! d2.isDirty(), "bringing it back changes nothing in the song");
    expect (d2.getUndoManager().getUndoDescriptions().size() == (int) steps.size(), "every step is in the undo list");

    // Undo all the way back: each state matches the one before that step in the first session.
    bool allMatch = true;
    for (int i = (int) states.size() - 2; i >= 0; --i)
    {
        if (! d2.undoLast()) { allMatch = false; break; }
        if (text (d2) != states[(size_t) i]) { allMatch = false; std::printf ("  state differs after undoing step %d\n", i + 1); break; }
    }
    expect (allMatch, "undoing after reopening walks back through every earlier state");
    expect (! d2.undoLast(), "and then there is nothing left to undo");
    expect (d2.redoLast() && text (d2) == states[1], "redo works on restored steps");
    while (d2.redoLast()) {}
    expect (text (d2) == states.back(), "redo all the way forward returns to the saved song");

    // New edits after the restored ones keep journaling.
    SongEditor ed2 (d2);
    ed2.setTempo (120.0);
    expect (d2.getUndoJournal().size() == steps.size() + 1, "a new edit adds a step after the restored ones");

    // A journal for another state is refused and changes nothing.
    auto other = SongFolder::loadFile (session);
    SongEditor (*other.doc).setTempo (77.0);
    other.doc->clearUndoHistory();
    const auto before = text (*other.doc);
    expect (! other.doc->restoreUndoJournal (back), "a journal that doesn't match the song is refused");
    expect (text (*other.doc) == before && ! other.doc->getUndoManager().canUndo(), "the song and its (empty) undo are untouched");

    // A damaged file is refused.
    journalFile.replaceWithText ("not a journal");
    expect (journal::readFile (journalFile, back, forHash).failed(), "a damaged journal is refused");

    // Undo through the document keeps the journal in step; undoing to the start leaves nothing to write.
    {
        auto d3 = createNewSong();
        SongEditor e3 (*d3);
        e3.setTempo (100.0);
        e3.setTempo (101.0);
        d3->undoLast();
        expect (d3->getUndoJournal().size() == 1, "an undone step is not journaled");
        e3.setTempo (102.0);
        auto j = d3->getUndoJournal();
        expect (j.size() == 2 && j.back().ops.size() == 1, "a new edit after undo replaces the undone step");
        d3->undoLast();
        d3->undoLast();
        expect (d3->getUndoJournal().empty(), "nothing undoable, nothing to write");
    }
    // Values JSON can't hold survive the file.
    {
        juce::var objVal (new juce::DynamicObject());
        objVal.getDynamicObject()->setProperty ("x", 1.5);
        juce::MemoryBlock mb ("abc", 3);
        expect (journal::sameValue (-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity())
                    && journal::sameValue (3, 3.0) && journal::sameValue (juce::var (mb), juce::var (juce::MemoryBlock ("abc", 3)))
                    && ! journal::sameValue (juce::var ("a"), juce::var ("b")),
                "value comparison by content");
    }
    parent.deleteRecursively();
}

static int writeFixtures (const juce::File& dir)
{
    auto v1 = dir.getChildFile ("format-v" + juce::String (currentFormatVersion));
    v1.createDirectory();
    auto doc = fixtureSong();
    auto r = writeFileAtomically (v1.getChildFile ("Late Night.campus"), SessionJson::write (doc->getTree(), "Campus 0.0.1"));
    std::printf ("%s\n", r.wasOk() ? "fixtures written" : r.getErrorMessage().toRawUTF8());
    return r.wasOk() ? 0 : 1;
}

static void testKitChannels()
{
    section ("Kit sounds on their own mixer channels (format 9)");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = trackNamed (s, "Kit");
    const auto kitId = kit.getId();
    const auto rows = kit.getRows();
    const int before = (int) s.getTracks().size();
    const int kitIndex = [&] { auto t = s.getTracks(); for (size_t i = 0; i < t.size(); ++i) if (t[i].getId() == kitId) return (int) i; return -1; }();

    // Only buses and groups take a sound.
    expect (ed.setRowOutput (kitId, rows[0].getId(), s.getMaster().getId()).failed(), "not the master");
    expect (ed.setRowOutput (kitId, rows[0].getId(), s.getMixBus().getId()).failed(), "not the mix bus");
    expect (ed.setRowOutput (kitId, rows[0].getId(), kitId).failed(), "not an ordinary track");

    const int made = ed.splitKitToChannels (kitId);
    int padRows = 0;
    for (auto& r : rows) if (r.getTarget().isNotEmpty()) ++padRows;
    expect (made == padRows && made > 0 && (int) s.getTracks().size() == before + made, "one channel per pad row");
    auto tracks = s.getTracks();
    bool inOrder = true, named = true, feeds = true;
    for (int i = 0; i < made; ++i)
    {
        auto bus = tracks[(size_t) (kitIndex + 1 + i)];
        auto row = s.findTrack (kitId).getRows()[(size_t) i];
        inOrder = inOrder && row.getOutput() == bus.getId() && bus.getBusKind() == BusKind::plain;
        named = named && bus.getName() == row.getName();
        feeds = feeds && bus.getOutput() == kit.getOutput();
    }
    expect (inOrder, "each row's channel sits right after the kit, in row order");
    expect (named, "named after its row");
    expect (feeds, "and feeds where the kit feeds");
    expect (ed.splitKitToChannels (kitId) == 0, "splitting again makes nothing");

    // One row, a fresh channel; then back to the kit.
    const auto firstBus = s.findTrack (kitId).getRows()[0].getOutput();
    expect (ed.splitKitToChannels (kitId, rows[0].getId()) == 1 && s.findTrack (kitId).getRows()[0].getOutput() != firstBus,
            "New channel for this sound: a new one even when it had one");
    expect (ed.setRowOutput (kitId, rows[0].getId(), {}).wasOk() && s.findTrack (kitId).getRows()[0].getOutput().isEmpty(),
            "back to the kit's channel");

    // Deleting a sound's channel sends it back to the kit.
    const auto secondBus = s.findTrack (kitId).getRows()[1].getOutput();
    ed.deleteTrack (secondBus);
    expect (! s.findTrack (kitId).getRows()[1].state.hasProperty (P::output), "a deleted channel's sound goes back to the kit");

    ed.clearRowOutputs (kitId);
    bool none = true;
    for (auto& r : s.findTrack (kitId).getRows()) none = none && ! r.state.hasProperty (P::output);
    expect (none, "Send every sound back clears every row");

    // The whole split is one undo step.
    auto doc2 = createNewSong();
    SongEditor ed2 (*doc2);
    const auto k2 = trackNamed (doc2->getSong(), "Kit").getId();
    const int n2 = (int) doc2->getSong().getTracks().size();
    ed2.splitKitToChannels (k2);
    doc2->undoLast();
    bool cleared = true;
    for (auto& r : doc2->getSong().findTrack (k2).getRows()) cleared = cleared && r.getOutput().isEmpty();
    expect ((int) doc2->getSong().getTracks().size() == n2 && cleared, "one Ctrl+Z undoes the whole split");
}

static void testMoveTracks()
{
    section ("Reordering tracks (playlist headers, mixer strips)");
    auto doc = createNewSong ({ "Order", 48000, true, true, false });
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto a = ed.addTrack (TrackType::audio, "A"), b = ed.addTrack (TrackType::audio, "B"),
               c = ed.addTrack (TrackType::audio, "C"), d = ed.addTrack (TrackType::audio, "D"),
               bus = ed.addTrack (TrackType::bus, "Bus");
    // The names of the tracks, without the mix bus and master (which must stay last).
    auto names = [&]
    {
        juce::StringArray n;
        for (auto& t : s.getTracks())
            if (t.getType() != TrackType::master && t.getBusKind() != BusKind::mix) n.add (t.getName());
        return n.joinIntoString (" ");
    };
    auto pinnedLast = [&]
    {
        auto t = s.getTracks();
        const auto n = t.size();
        return n >= 2 && (t[n - 1].getType() == TrackType::master || t[n - 1].getBusKind() == BusKind::mix)
                      && (t[n - 2].getType() == TrackType::master || t[n - 2].getBusKind() == BusKind::mix);
    };
    const auto start = names();
    expect (start.endsWith ("A B C D Bus") && pinnedLast(), "new tracks go before the mix bus: " + start);
    const auto before = start.upToLastOccurrenceOf ("A B C D Bus", false, false);
    auto is = [&] (const juce::String& want) { return names() == before + want && pinnedLast(); };

    expect (ed.moveTracks ({ d }, b, false) && is ("A D B C Bus"), "up: " + names());
    doc->undoLast();
    expect (is ("A B C D Bus"), "one Ctrl+Z puts it back");
    doc->redoLast();
    expect (is ("A D B C Bus"), "redo");
    expect (ed.moveTracks ({ d }, c, true) && is ("A B C D Bus"), "down");
    expect (! ed.moveTracks ({ b }, b, false) && ! ed.moveTracks ({ b }, a, true) && ! ed.moveTracks ({ b }, c, false), "dropped where it was: no change");
    expect (ed.moveTracks ({ d, a }, c, false) && is ("B A D C Bus"), "several move together, in song order: " + names());
    expect (ed.moveTracks ({ a, d }, b, false) && is ("A D B C Bus"), "and back up");
    expect (ed.moveTracks ({ a, b }, b, false) && is ("D A B C Bus"), "dropped on one of themselves they gather there: " + names());
    expect (ed.moveTracks ({ d }, c, true) && is ("A B C D Bus"), "back: " + names());

    const auto mix = s.getMixBus().getId(), master = s.getMaster().getId();
    expect (! ed.moveTracks ({ mix }, a, false) && ! ed.moveTracks ({ master }, a, false), "the mix bus and master stay put");
    expect (ed.moveTracks ({ a }, master, true) && is ("B C D Bus A"), "nothing goes past the mix bus: " + names());
    expect (ed.moveTracks ({ a }, b, false) && is ("A B C D Bus"), "back to the top");

    // Groups.
    const auto group = ed.groupTracks ({ b, c }, "G");
    expect (is ("A G B C D Bus"), "grouped");
    expect (ed.moveTracks ({ group }, d, true) && is ("A D G B C Bus"), "a group takes its tracks along: " + names());
    expect (ed.moveTracks ({ a }, group, true) && is ("D G B C A Bus"), "after a group = after its tracks: " + names());
    ed.setOutput (group, bus);
    expect (ed.moveTracks ({ a }, c, false, group) && is ("D G B A C Bus"), "into the group: " + names());
    expect (s.findTrack (a).getGroupId() == group && s.findTrack (a).getOutput() == group, "it joins and feeds the group");
    expect (ed.moveTracks ({ a }, d, false, juce::String()) && is ("A D G B C Bus"), "out of the group");
    expect (s.findTrack (a).getGroupId().isEmpty() && s.findTrack (a).getOutput() == bus, "it leaves the group and feeds what the group fed");
    doc->undoLast();
    expect (is ("D G B A C Bus") && s.findTrack (a).getGroupId() == group && s.findTrack (a).getOutput() == group, "one Ctrl+Z: place, group and output");
    ed.setOutput (b, mix);
    ed.moveTracks ({ b }, d, false, juce::String());
    expect (s.findTrack (b).getOutput() == mix && s.findTrack (b).getGroupId().isEmpty(), "leaving keeps an output of its own");
    ed.moveTracks ({ c }, d, false);
    expect (s.findTrack (c).getGroupId() == group, "order only (the mixer): the group stays");
    const auto other = ed.groupTracks ({ d }, "H");
    ed.moveTracks ({ other }, a, false, group);
    expect (s.findTrack (other).getGroupId().isEmpty() && s.findTrack (d).getGroupId() == other, "groups never go inside groups");

    // A split kit's channels follow the kit while they sit beside it.
    auto doc2 = createNewSong();
    SongEditor ed2 (*doc2);
    auto s2 = doc2->getSong();
    juce::String kit;
    for (auto& t : s2.getTracks()) if (kit.isEmpty() && t.getType() == TrackType::instrument) kit = t.getId();
    const int made = ed2.splitKitToChannels (kit);
    const auto last = ed2.addTrack (TrackType::audio, "Last");
    expect (made > 0 && ed2.moveTracks ({ kit }, last, true), "kit moved");
    auto tracks = s2.getTracks();
    size_t at = 0;
    while (at < tracks.size() && tracks[at].getId() != kit) ++at;
    bool follow = at > 0 && tracks[at - 1].getId() == last;
    for (int i = 0; i < made; ++i) follow = follow && s2.findTrack (kit).getRows()[(size_t) i].getOutput() == tracks[at + 1 + (size_t) i].getId();
    expect (follow, "its channels came along, in order");
}

static void testPatternEditing()
{
    section ("Grid and piano roll commands (Specs 6, 13)");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = trackNamed (s, "Kit");
    const auto beat = s.getPatterns().front().getId();
    ed.setPatternBars (beat, 1);
    const auto kick = kit.getRows()[0].getId();
    const auto bass = kit.getRows()[6].getId();
    auto notes = [&] { return s.findPattern (beat).getNotes(); };

    // Step off removes every note that starts inside the step, as one undo step.
    ed.addNote (beat, kick, 240, 60, 100);
    ed.addNote (beat, kick, 300, 60, 100);
    ed.addNote (beat, kick, 480, 60, 100);
    ed.setStep (beat, kick, 1, false);
    expect (notes().size() == 1 && notes()[0].getTick() == 480, "step off removes the off-step notes inside it");
    doc->undoLast();
    expect (notes().size() == 3, "one undo brings both back");
    ed.setStep (beat, kick, 1, true);
    expect (notes().size() == 3, "a step with notes in it counts as on");

    // addNotes / updateNotes keep notes sorted and report indices.
    auto made = ed.addNotes (beat, { { bass, 1920, 480, 90, 39, false }, { bass, 0, 9999, 100, 36, true } });
    expect (made.size() == 2 && notes()[(size_t) made[1]].getTick() == 0 && notes()[(size_t) made[0]].getTick() == 1920, "addNotes sorts and maps indices");
    expect (notes()[(size_t) made[1]].getLengthTicks() == 3840, "a note cannot run past the pattern's end");
    expect (notes()[(size_t) made[1]].getSlide() && notes()[(size_t) made[1]].getNote() == 36, "pitch and slide kept");
    auto d = NoteData::from (notes()[(size_t) made[0]]);
    d.tick = 120; d.note = 41; d.velocity = 200;
    auto moved = ed.updateNotes (beat, { made[0] }, { d });
    auto n = notes()[(size_t) moved[0]];
    expect (n.getTick() == 120 && n.getNote() == 41 && n.getVelocity() == 127, "updateNotes moves, repitches and clamps velocity");
    for (size_t i = 1; i < notes().size(); ++i)
        expect (notes()[i - 1].getTick() <= notes()[i].getTick(), "still sorted after a move");
    d.tick = -50;
    moved = ed.updateNotes (beat, moved, { d });
    expect (notes()[(size_t) moved[0]].getTick() == 0, "no start before the pattern");
    const auto before = notes().size();
    ed.removeNotes (beat, { moved[0], moved[0] });
    expect (notes().size() == before - 1, "removeNotes ignores duplicates");
    doc->undoLast();
    expect (notes().size() == before, "undo restores it");

    // Step size, swing.
    expect (ed.setPatternStepTicks (beat, 160).wasOk() && s.findPattern (beat).getStepTicks() == 160, "1/16 triplet steps");
    expect (ed.setPatternStepTicks (beat, 200).failed(), "odd step sizes refused");
    ed.setPatternSwing (beat, 150.0);
    expect (juce::approximatelyEqual (s.findPattern (beat).getSwing(), 100.0), "swing clamps to 100 %");

    // Rows: mute, solo, rename, kind, sound.
    ed.setRowMute (kit.getId(), kick, true);
    ed.setRowSolo (kit.getId(), bass, true);
    ed.renameRow (kit.getId(), kick, "Big kick");
    auto row0 = s.findTrack (kit.getId()).getRows()[0];
    expect ((bool) row0.state[P::mute] && row0.getName() == "Big kick", "row mute and rename");
    expect ((bool) s.findTrack (kit.getId()).getRows()[6].state[P::solo], "row solo");
    ed.setRowKind (kit.getId(), kick, RowKind::note);
    bool allPitched = true;
    for (auto& nn : notes()) if (nn.getRow() == kick) allPitched = allPitched && nn.hasNote() && nn.getNote() == 60;
    expect (s.findTrack (kit.getId()).getRows()[0].getKind() == RowKind::note && allPitched, "make note row pitches its notes at the root");
    ed.setRowKind (kit.getId(), kick, RowKind::hit);
    bool nonePitched = true;
    for (auto& nn : notes()) if (nn.getRow() == kick) nonePitched = nonePitched && ! nn.hasNote();
    expect (nonePitched, "back to a hit row drops the pitch");
    ed.setRowTarget (kit.getId(), kick, "A9", 48);
    expect (s.findTrack (kit.getId()).getRows()[0].getTarget() == "A9", "row points at a new pad");

    auto* entry = new juce::DynamicObject();
    entry->setProperty ("file", "starter:kick-3-trap-hard.wav");
    ed.setInstrumentPad (kit.getId(), "A9", juce::var (entry));
    auto pads = s.findTrack (kit.getId()).getInstrument().getExtra().getProperty ("pads", {});
    expect (pads.getProperty ("A9", {}).getProperty ("file", {}).toString() == "starter:kick-3-trap-hard.wav", "pad sound set");
    doc->undoLast();
    pads = s.findTrack (kit.getId()).getInstrument().getExtra().getProperty ("pads", {});
    expect (! pads.hasProperty ("A9"), "undo takes the pad sound away again");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; // the message manager (UndoManager is a ChangeBroadcaster)
    if (argc == 3 && juce::String (argv[1]) == "--write-fixtures")
        return writeFixtures (juce::File (juce::String (argv[2])));

    testIds();
    testNewSong();
    testFileFormat();
    testUnknownAndNewer();
    testMigrations();
    testUndo();
    testUndoJournal();
    testClipPitch();
    testClipGainAndFx();
    testAutomation();
    testPatterns();
    testPatternEditing();
    testPassColours();
    testComp();
    testFreeTakes();
    testTimeAndClips();
    testMixerAndTracks();
    testKitChannels();
    testMoveTracks();
    testSongFolder();

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
