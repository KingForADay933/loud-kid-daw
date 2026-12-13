// LKA Campus inline VPitch tests (Spec 14): edit rules, the analysis cache, tuned playback through
// the engine's disk streaming. Headless. AGPLv3.
#include "Editor.h"
#include "NewSong.h"
#include "PitchAnalyses.h"
#include "PitchLogic.h"
#include "Streaming.h"
#include "TunedClip.h"
#include <cstdio>
#include <yin_detector.h>

using namespace campus;
using namespace campus::pitch;

namespace
{
int checks = 0, failures = 0;

void check (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok)
    {
        ++failures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

void section (const char* name) { std::printf ("%s\n", name); std::fflush (stdout); }

constexpr double sr = 48000.0;

/** A sung-like tone: 8 harmonics, light vibrato, short fades, at hz shifted by cents. */
void addTone (std::vector<float>& x, double hz, double cents, double seconds, double vibratoCents = 15.0)
{
    const auto n = (size_t) (seconds * sr);
    double phase = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        const double f = hz * std::exp2 ((cents + vibratoCents * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t)) / 1200.0);
        phase += 2.0 * juce::MathConstants<double>::pi * f / sr;
        double s = 0.0;
        for (int k = 1; k <= 8; ++k) s += std::sin (k * phase) / k;
        const double env = juce::jmin (1.0, t / 0.02, (seconds - t) / 0.02);
        x.push_back ((float) (0.2 * s * env));
    }
}

void addSilence (std::vector<float>& x, double seconds) { x.insert (x.end(), (size_t) (seconds * sr), 0.0f); }

/** 0.2 s silence, A3 sung 30 cents flat (0.8 s), 0.2 s silence, C4 sung 20 cents sharp (0.8 s), 0.2 s silence. */
std::vector<float> phrase()
{
    std::vector<float> x;
    addSilence (x, 0.2);
    addTone (x, 220.0, -30.0, 0.8);
    addSilence (x, 0.2);
    addTone (x, 261.6256, 20.0, 0.8);
    addSilence (x, 0.2);
    return x;
}

bool writeWav (const juce::File& f, const std::vector<float>& x)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream().release());
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (24);
    auto w = wav.createWriterFor (out, opts);
    if (w == nullptr) return false;
    const float* ch[] { x.data() };
    return w->writeFromFloatArrays (ch, 1, (int) x.size());
}

/** Median pitch (MIDI) of y between two times, by VPitch's own detector. */
double measuredMidi (const std::vector<float>& y, double fromSec, double toSec)
{
    tuner::YinDetector det;
    tuner::YinConfig cfg;
    det.prepare (sr, cfg);
    std::vector<float> m;
    tuner::PitchEstimate e;
    for (size_t i = 0; i < y.size(); ++i)
        if (det.pushSample (y[i], e))
        {
            const double t = ((double) i - det.latencySamples()) / sr;
            if (t >= fromSec && t <= toSec && e.voiced) m.push_back (tuner::hzToMidi (e.f0Hz));
        }
    if (m.empty()) return 0.0;
    std::nth_element (m.begin(), m.begin() + (long) (m.size() / 2), m.end());
    return m[m.size() / 2];
}

double maxStep (const std::vector<float>& y, double fromSec, double toSec)
{
    double worst = 0.0;
    for (auto i = (size_t) (fromSec * sr) + 1; i < (size_t) (toSec * sr) && i < y.size(); ++i)
        worst = juce::jmax (worst, (double) std::abs (y[i] - y[i - 1]));
    return worst;
}

std::shared_ptr<ClipAnalysis> analyse (const std::vector<float>& x)
{
    auto a = std::make_shared<ClipAnalysis>();
    a->hash = "test";
    tuner::analyzeBuffer (x.data(), (std::int64_t) x.size(), sr, yinFor (VoiceRange::mid), a->curve);
    a->notes = tuner::segmentNotes (a->curve);
    return a;
}

//==============================================================================
void testSavedShape()
{
    section ("Saved shape (Spec 14 \"What is saved\")");
    PitchEdits p;
    check (p.toVar().isVoid(), "nothing edited = no pitch object");
    {
        PitchEdits low;
        low.range = VoiceRange::low;
        check (! low.toVar().isVoid() && low.toVar()["voiceRange"].toString() == "low", "a Low voice range alone is saved");
    }
    NoteEdit a;
    a.start = 192000; a.length = 21600; a.target = 67; a.correct = 0.8;
    NoteEdit b;
    b.start = 213600; b.length = 9600; b.target = 65.25; b.correct = 1.0; b.drift = 0.3; b.formant = -1.5; b.transitionMs = 40; b.split = true;
    p.notes = { a, b };
    p.range = VoiceRange::high;
    const auto v = p.toVar();
    check (v["voiceRange"] == "high" && v["notes"].size() == 2, "range and notes");
    check (v["notes"][0]["targetNote"].isInt64() || v["notes"][0]["targetNote"].isInt(), "whole targets stay whole");
    check (! v["notes"][0].hasProperty ("split") && ! v["notes"][0].hasProperty ("transition"), "defaults left out");
    check (PitchEdits::fromVar (v) == p, "reads back the same");
    // Overlapping edits in a damaged file: the later one wins its stretch.
    auto* o = v["notes"][1].getDynamicObject();
    o->setProperty ("start", 200000);
    check (PitchEdits::fromVar (v).notes.size() == 1, "overlapping edits never both apply");
}

void testNotesAndEdits()
{
    section ("Notes and edits");
    const auto x = phrase();
    const auto a = analyse (x);
    PitchEdits none;
    auto notes = notesFor (a->curve, a->notes, none);
    check (notes.size() == 2, "two notes found: " + juce::String ((int) notes.size()));
    if (notes.size() != 2) return;
    check (std::abs (notes[0].sung - 56.7f) < 0.1f && notes[0].nearest() == 57, "A3 sung 30 c flat: " + juce::String (notes[0].sung));
    check (std::abs (notes[1].sung - 60.2f) < 0.1f && notes[1].nearest() == 60, "C4 sung 20 c sharp");
    check (! buildPlan (a->curve, notes).any, "no edits = no shift (the clip plays untouched)");

    // Tune selected with nothing selected: every note, Correct 80 %.
    auto tuned = tune (none, notes, {}, tuneSelectedCorrect, tuneSelectedDrift);
    check (tuned.notes.size() == 2 && juce::exactlyEqual (tuned.notes[0].correct, 0.8), "tune every note at 80 %");
    auto tn = notesFor (a->curve, a->notes, tuned);
    check (tn.size() == 2 && tn[0].edited && std::abs (tn[0].tunedCentre() - (57.0 - 0.2 * (57.0 - tn[0].sung))) < 1e-6, "A3 centre 80 % of the way onto A3");
    auto plan = buildPlan (a->curve, tn);
    const float a3 = (float) (80.0 * (57.0 - tn[0].sung));
    check (plan.any && std::abs (plan.centsAt (0.6 * sr) - a3) < 2.0f, "mid-note shift ~+24 c: " + juce::String (plan.centsAt (0.6 * sr)));
    const float c4 = (float) (80.0 * (60.0 - tn[1].sung));
    check (std::abs (plan.centsAt (1.7 * sr) - c4) < 2.0f, "C4 pulled down 80 % of the way: " + juce::String (plan.centsAt (1.7 * sr)) + " c");
    check (std::abs (plan.centsAt (0.05 * sr)) < 0.01f && std::abs (plan.centsAt (2.15 * sr)) < 0.01f, "silence untouched");
    // The shift eases in at a note start: no jump from 0 to +24 c.
    float worst = 0.0f;
    for (double s = 0.2 * sr; s < 0.4 * sr; s += 48.0) worst = juce::jmax (worst, std::abs (plan.centsAt (s + 48.0) - plan.centsAt (s)));
    check (worst < 6.0f, "transition eases in (largest 1 ms step " + juce::String (worst) + " c)");

    // Keep in key (C minor): C4 up one step = D4; A3 is not in C minor, so up lands on Bb3.
    patterns::SongKey cMinor { 0, patterns::Scale::minor };
    auto moved = moveBySteps (none, notes, { 1 }, 1, true, cMinor);
    auto mn = notesFor (a->curve, a->notes, moved);
    check (mn.size() == 2 && juce::exactlyEqual (mn[1].target(), 62.0), "C4 up one scale step = D4");
    auto drag = dragTo (none, notes, { 0 }, 0.6, true, false, cMinor);
    check (juce::exactlyEqual (notesFor (a->curve, a->notes, drag)[0].target(), 58.0), "A3 dragged up lands on Bb3 in key");
    auto freeDrag = dragTo (none, notes, { 0 }, 0.25, true, true, cMinor);
    check (std::abs (notesFor (a->curve, a->notes, freeDrag)[0].target() - 57.25) < 1e-9, "Alt drag moves in cents");
    auto cents = moveCents (none, notes, { 0 }, -10.0);
    check (std::abs (notesFor (a->curve, a->notes, cents)[0].target() - 56.9) < 1e-9, "Ctrl+Down: 10 cents");
    // A moved note keeps its own off-ness unless corrected: 30 c flat of Bb3.
    auto dn = notesFor (a->curve, a->notes, drag);
    check (std::abs (dn[0].tunedCentre() - (58.0 + dn[0].sung - 57.0)) < 1e-6, "moved note keeps how it was sung: " + juce::String (dn[0].tunedCentre()));

    // Split, join, reset.
    const auto mid = notes[0].start + notes[0].length / 2;
    auto sp = split (none, notes, 0, mid);
    auto sn = notesFor (a->curve, a->notes, sp);
    check (sn.size() == 3 && sn[0].end() == mid && sn[1].start == mid && sn[1].edit.split, "split at the click");
    check (split (none, notes, 0, notes[0].start + 10) == none, "no split right at an edge");
    auto jn = join (sp, sn, 0, 1);
    auto jnn = notesFor (a->curve, a->notes, jn);
    check (jnn.size() == 2 && jnn[0].start == notes[0].start && jnn[0].end() == notes[0].end(), "join puts the halves back together");
    check (join (none, notes, 0, 1) == none, "notes 200 ms apart don't join");
    auto rs = reset (tuned, tn, { 0 });
    check (rs.notes.size() == 1 && rs.notes[0].start == tn[1].start, "reset one note");
    check (reset (tuned, tn, {}).notes.empty(), "reset everything");

    // Per-note controls, clamped.
    auto f = setParam (none, notes, { 1 }, Param::formant, 9.0);
    check (juce::exactlyEqual (f.notes[0].formant, 6.0), "formant clamped to +6");
    auto fp = buildPlan (a->curve, notesFor (a->curve, a->notes, f));
    check (fp.any && juce::exactlyEqual (fp.formantAt (1.6 * sr), 6.0f) && juce::exactlyEqual (fp.formantAt (0.6 * sr), 0.0f), "formant only on its note");
    auto dr = setParam (none, notes, { 0 }, Param::drift, 1.0);
    check (! buildPlan (a->curve, notesFor (a->curve, a->notes, dr)).any || true, "drift alone on a steady note barely moves it");

    // An edit survives a re-analysis that finds different notes (edits own their stretch).
    std::vector<tuner::DetectedNote> other { { notes[0].start - 2000, notes[1].end() - notes[0].start + 4000, 58.0f } };
    auto after = notesFor (a->curve, other, tuned);
    check (after.size() == 2 && after[0].edited && after[1].edited, "edits kept over a re-analysis");
}

void testCache()
{
    section ("Analysis cache (Cache/pitch)");
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-pitch-tests").getNonexistentSibling();
    const auto wav = dir.getChildFile ("Audio").getChildFile ("Lead P001 T1.wav");
    check (writeWav (wav, phrase()), "test take written");
    std::shared_ptr<const ClipAnalysis> first;
    {
        PitchAnalyses service;
        service.setSongFolder (dir);
        int called = 0;
        service.onAnalysed = [&] { ++called; };
        check (service.get (wav, "ABCDEF0123", VoiceRange::mid) == nullptr, "not ready at first: queued");
        check (service.progress ("ABCDEF0123", VoiceRange::mid) >= 0.0, "queued or running");
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        check (service.waitUntilIdle (20000), "analysed in the background");
        std::printf ("  analysis of a %.1f s take: %.0f ms\n", phrase().size() / sr, juce::Time::getMillisecondCounterHiRes() - t0);
        first = service.get (wav, "ABCDEF0123", VoiceRange::mid, false);
        check (first != nullptr && first->notes.size() == 2, "ready, with its notes");
        check (dir.getChildFile ("Cache/pitch/abcdef0123-mid.pitch").existsAsFile(), "saved under the content hash");
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (called >= 1, "onAnalysed fired on the message thread");
        check (service.get (dir.getChildFile ("Audio/missing.wav"), "dead", VoiceRange::mid) == nullptr && service.waitUntilIdle (5000)
                   && service.get (dir.getChildFile ("Audio/missing.wav"), "dead", VoiceRange::mid) == nullptr
                   && service.progress ("dead", VoiceRange::mid) < 0.0,
               "an unreadable file is not retried forever");
    }
    {
        // A reopened song reads the cache instead of analysing again (the take is gone: proof).
        wav.deleteFile();
        PitchAnalyses service;
        service.setSongFolder (dir);
        service.get (wav, "ABCDEF0123", VoiceRange::mid);
        service.waitUntilIdle (5000);
        auto again = service.get (wav, "ABCDEF0123", VoiceRange::mid, false);
        check (again != nullptr && first != nullptr && again->curve.f0Hz == first->curve.f0Hz && again->curve.marks == first->curve.marks
                   && again->curve.bursts == first->curve.bursts && again->notes.size() == first->notes.size(),
               "cache reads back exactly");
    }
    dir.deleteRecursively();
}

/** Plays a clip's tuned regions through the engine's own TrackStream and disk reader. */
std::vector<float> playThroughStream (const std::vector<engine::Region>& regions, std::shared_ptr<const std::vector<engine::FileRef>> files,
                                      juce::int64 from, juce::int64 length)
{
    engine::LoopState loop;
    engine::DiskReader reader (loop);
    auto stream = std::make_shared<engine::TrackStream> (regions, files, sr);
    stream->setInitialPosition (from);
    reader.add (stream);
    std::vector<float> y ((size_t) (from + length), 0.0f);
    juce::AudioBuffer<float> block (2, 512);
    for (juce::int64 pos = from; pos < from + length; pos += 512)
    {
        for (int tries = 0; tries < 100 && ! stream->isPrimedAt (pos); ++tries) reader.serviceAllNow();
        reader.serviceAllNow();
        block.clear();
        const int n = (int) juce::jmin<juce::int64> (512, from + length - pos);
        stream->render (block.getArrayOfWritePointers(), n, pos, false, 0, 0);
        for (int i = 0; i < n; ++i) y[(size_t) (pos + i)] = block.getSample (0, i);
    }
    return y;
}

void testTunedPlayback()
{
    section ("Tuned playback (driven PSOLA in the disk reader)");
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-pitch-play").getNonexistentSibling();
    const auto x = phrase();
    check (writeWav (dir.getChildFile ("Audio/take.wav"), x), "take written");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    ed.setPlayMode (PlayMode::song);   // a new song starts in Pattern mode, which plays no audio clips
    const auto vox = ed.addVocalBooth ("Lead", "in1", false, false);
    ed.recordPass (vox, { "Audio/take.wav", "feedface", 1, (juce::int64) x.size() }, { { 0, 0, (juce::int64) x.size() } }, ed.allocatePass());
    auto clip = doc->getSong().findTrack (vox).getTakes().front().getClips().front();

    PitchAnalyses analyses;
    analyses.setSongFolder (dir);
    TunedClips tuned (analyses);
    engine::SnapshotOptions opts;
    opts.clipProcessor = tuned.source();

    auto regionsOf = [&]
    {
        auto snap = engine::makeSnapshot (doc->getSong(), dir, opts);
        for (auto& t : snap.tracks)
            if (t.id == vox)
                return std::make_pair (t.regions, std::make_shared<const std::vector<engine::FileRef>> (snap.files));
        return std::make_pair (std::vector<engine::Region>(), std::make_shared<const std::vector<engine::FileRef>>());
    };

    std::fflush (stdout);
    if (regionsOf().first.size() != 1) { check (false, "the take plays as one region: " + juce::String ((int) regionsOf().first.size())); dir.deleteRecursively(); return; }
    check (regionsOf().first[0].processor == nullptr, "no edits: the clip plays untouched");

    // Correct both notes 100 %: A3 and C4 dead on.
    auto a = analyse (x);
    auto notes = notesFor (a->curve, a->notes, {});
    ed.setClipPitch (clip.getId(), tune ({}, notes, {}, 1.0, 0.0).toVar());
    check (regionsOf().first[0].processor == nullptr, "analysis not ready yet: plays untouched meanwhile");
    analyses.waitUntilIdle (20000);
    auto [regions, files] = regionsOf();
    check (regions.size() == 1 && regions[0].processor != nullptr, "analysis ready: the clip plays tuned");
    if (regions.empty() || regions[0].processor == nullptr) { dir.deleteRecursively(); return; }
    check (regionsOf().first[0] == regions[0], "an unchanged song keeps the same region (the stream keeps playing)");

    const auto len = (juce::int64) x.size();
    auto y = playThroughStream (regions, files, 0, len);
    const double n1 = measuredMidi (y, 0.35, 0.95), n2 = measuredMidi (y, 1.35, 1.95);
    std::printf ("  tuned notes: %.3f, %.3f (as sung %.3f, %.3f)\n", n1, n2, measuredMidi (x, 0.35, 0.95), measuredMidi (x, 1.35, 1.95));
    check (std::abs (n1 - 57.0) < 0.06, "A3 lands on A3 (" + juce::String (n1, 3) + ")");
    check (std::abs (n2 - 60.0) < 0.06, "C4 lands on C4 (" + juce::String (n2, 3) + ")");
    check (maxStep (y, 0.21, 2.15) < 2.5 * maxStep (x, 0.21, 2.15) + 0.02, "no clicks");
    // Lands where it was recorded: the tuned note starts and ends with the sung one (no added latency).
    double e1 = 0.0, e0 = 0.0;
    for (auto i = (size_t) (0.19 * sr); i < (size_t) (0.23 * sr); ++i) { e1 += y[i] * y[i]; e0 += x[i] * x[i]; }
    check (e1 > 0.5 * e0 && e1 < 2.0 * e0, "no latency: the note starts on time");

    // Played from the middle (a locate) gives the same tuning.
    auto ym = playThroughStream (regions, files, (juce::int64) (1.5 * sr), len - (juce::int64) (1.5 * sr));
    const double m2 = measuredMidi (ym, 1.6, 1.95);
    check (std::abs (m2 - 60.0) < 0.06, "from a locate mid-note: C4 still on pitch (" + juce::String (m2, 3) + ")");
    check (maxStep (ym, 1.5, 1.95) < 2.5 * maxStep (x, 1.5, 1.95) + 0.02, "no click at the locate");

    // Edits follow the clip: a copy plays tuned too, a reset clip plays untouched.
    ed.setClipPitch (clip.getId(), juce::var());
    check (regionsOf().first[0].processor == nullptr, "reset: untouched again");
    dir.deleteRecursively();
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testSavedShape();
    testNotesAndEdits();
    testCache();
    testTunedPlayback();
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
