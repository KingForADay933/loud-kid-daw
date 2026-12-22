// LKA Campus demo song. AGPLv3.
#include "DemoSong.h"
#include "TimelineEdits.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

namespace campus
{
namespace
{
juce::File writeWav (const juce::File& file, double seconds, int kind)
{
    const double sr = 48000.0;
    const int n = (int) (seconds * sr);
    juce::AudioBuffer<float> buf (1, n);
    juce::Random rng (kind * 77 + 1);
    float lp = 0;
    double phase = 0.0;
    // The voice sings a short tune, a little off (so the Pitch tab, Spec 14, has notes to fix):
    // semitones above A3 per syllable, each sung some cents sharp or flat, with a slow drift.
    static constexpr int tune[] = { 0, 3, 5, 3, 7, 5, 3, 0, 3, 5, 7, 10, 7, 5, 3, 0 };
    static constexpr double off[] = { 18, -22, 9, -35, 26, -12, 30, -8, -27, 14, -19, 33, -6, 21, -30, 11 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        float v = 0;
        if (kind == 0)
        {
            // guitar-ish plucks every eighth note at 140 BPM
            const double eighth = 60.0 / 140.0 / 2.0;
            const double local = std::fmod (t, eighth);
            const int step = (int) (t / eighth);
            const double freq = 196.0 * std::pow (2.0, (double) ((step * 5) % 12) / 12.0);
            v = (float) (std::sin (2 * juce::MathConstants<double>::pi * freq * t) * std::exp (-local * 9.0) * 0.4);
        }
        else
        {
            // a voice-like phrase: noise through a wobbling low-pass, in syllables
            const double syll = 0.5 + 0.5 * std::sin (t * 2 * juce::MathConstants<double>::pi * 3.1);
            const double phrase = std::fmod (t, 4.0) < 3.2 ? 1.0 : 0.05;
            lp += 0.08f * ((rng.nextFloat() * 2 - 1) - lp);
            const int syl = (int) (t * 3.1 + 0.25) + kind * 3;
            const double semis = tune[syl % 16] + (off[(syl + kind) % 16] + 12.0 * std::sin (t * 0.9 + kind)) / 100.0
                               + 0.15 * std::sin (t * 2 * juce::MathConstants<double>::pi * 5.5);   // vibrato
            phase += 2 * juce::MathConstants<double>::pi * 220.0 * std::pow (2.0, semis / 12.0) / sr;
            v = (float) ((lp * 0.6 + std::sin (phase) * 0.5 + std::sin (2 * phase) * 0.15) * syll * phrase * 0.45);
        }
        buf.setSample (0, i, v);
    }
    file.deleteFile();
    file.getParentDirectory().createDirectory();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> out (file.createOutputStream());
    if (out == nullptr) return {};
    auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24));
    if (writer == nullptr) return {};
    writer->writeFromAudioSampleBuffer (buf, 0, n);
    writer.reset();
    return file;
}
} // namespace

juce::File writeDemoSong (const juce::File& parent)
{
    parent.createDirectory();
    SongSession session;
    if (session.saveAs (parent, "Late Bus").failed()) return {};
    auto& doc = session.getDocument();
    SongEditor ed (doc);
    TimelineEditor tl (doc);
    auto song = doc.getSong();
    const auto map = song.getTempoMap();
    const auto bar = map.ticksPerBar();
    const auto step = ticksPerQuarter / 4;

    // Kit: Beat 1 and a busier Beat 2.
    auto kit = song.getTracks().front();
    auto rows = kit.getRows();
    auto beat1 = song.getPatterns().front().getId();
    ed.setPatternBars (beat1, 1);   // the demo beats are one-bar loops
    auto setSteps = [&] (const juce::String& pattern, int row, std::initializer_list<int> steps)
    {
        for (int s : steps) ed.setStep (pattern, rows[(size_t) row].getId(), s, true);
    };
    setSteps (beat1, 0, { 0, 7, 10 });
    setSteps (beat1, 1, { 4, 12 });
    setSteps (beat1, 3, { 0, 2, 4, 6, 8, 10, 12, 14 });
    setSteps (beat1, 6, { 0, 7, 10 });
    auto beat2 = ed.clonePattern (beat1);
    ed.renamePattern (beat2, "Beat 2");
    setSteps (beat2, 2, { 12 });
    setSteps (beat2, 3, { 1, 3, 5, 9, 11, 13, 15 });
    setSteps (beat2, 4, { 6 });
    setSteps (beat2, 5, { 3, 11 });
    ed.addNote (beat2, rows[7].getId(), 0, step * 8, 90, 63);
    const auto kitLane = kit.getLanes().front().getId();
    for (int b = 0; b < 4; ++b) ed.addPatternClip (kitLane, beat1, bar * b);
    for (int b = 4; b < 12; ++b) ed.addPatternClip (kitLane, beat2, bar * b);

    // Guitar loop: two clips that overlap by half a beat, so they crossfade automatically.
    auto guitarTrack = ed.addTrack (TrackType::audio, "Guitar loop");
    ed.setTrackColour (guitarTrack, "#B3ADA3");
    juce::String guitarId, vocalId;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    session.importAudio (writeWav (tmp.getChildFile ("guitar_loop_140.wav"), 60.0 / 140.0 * 4 * 4, 0), guitarId);
    auto guitarLane = doc.getSong().findTrack (guitarTrack).getLanes().front().getId();
    auto g1 = tl.placeClip (guitarLane, guitarId, 0);
    tl.placeClip (guitarLane, guitarId, bar * 4 - ticksPerQuarter / 2);

    // Vocal: a take-like clip with a drawn fade-in.
    auto vocalTrack = ed.addTrack (TrackType::vocal, "Vocal 1");
    session.importAudio (writeWav (tmp.getChildFile ("vocal_hook.wav"), 60.0 / 140.0 * 4 * 6, 1), vocalId);
    auto vocalLane = doc.getSong().findTrack (vocalTrack).getLanes().front().getId();
    auto v1 = tl.placeClip (vocalLane, vocalId, bar * 4);
    tl.setFadeLength (v1, true, ticksPerQuarter * 2);
    tl.setFadeCurve (v1, true, 0.5);
    tl.trimEnd (v1, bar * 9 + ticksPerQuarter * 2);
    auto adlib = ed.addTrack (TrackType::vocal, "Ad-libs");
    auto adlibLane = doc.getSong().findTrack (adlib).getLanes().front().getId();
    auto a1 = tl.placeClip (adlibLane, vocalId, bar * 8);
    tl.trimEnd (a1, bar * 10);
    tl.setFadeLength (a1, false, ticksPerQuarter * 3);

    // Hook Vox: three recorded passes over the hook, rated and swipe-comped (Spec 8), so the take
    // lanes have something to show. The files are written where recordings land (Audio/).
    if (auto* folder = session.getFolder())
    {
        const auto hook = ed.addVocalBooth ("Hook Vox", "in1", false, false);
        ed.setArmed (hook, false);
        const auto from = map.ticksToSamples (bar * 4), to = map.ticksToSamples (bar * 8);
        const auto pre = map.ticksToSamples (bar);
        juce::StringArray takes;
        for (int pass = 1; pass <= 3; ++pass)
        {
            int passNo = 0;
            const auto passId = ed.allocatePass (&passNo);
            auto file = writeWav (folder->newTakeFile ("Hook Vox", passNo, 1), (double) (to - from + pre * 2) / 48000.0, 1 + pass);
            if (file == juce::File()) break;
            RecordedFile rf { folder->relativePathOf (file), SongFolder::hashFile (file), 1, to - from + pre * 2 };
            // Pass 2 was a punch over bars 6-7 only.
            const auto start = pass == 2 ? map.ticksToSamples (bar * 6) : from;
            const auto end = pass == 2 ? map.ticksToSamples (bar * 7) : to;
            takes.add (ed.recordPass (hook, rf, { { start, pre + (start - from), end - start } }, passId)[0]);
        }
        if (takes.size() == 3)
        {
            ed.rateTake (takes[0], 4);
            ed.rateTake (takes[1], 5);
            ed.rateTake (takes[2], 3);
            ed.swipeComp (hook, from, map.ticksToSamples (bar * 5) - from, takes[0]);          // bar 5 from T1
            ed.swipeComp (hook, map.ticksToSamples (bar * 7 + ticksPerQuarter * 2),
                          map.ticksToSamples (bar * 8) - map.ticksToSamples (bar * 7 + ticksPerQuarter * 2), takes[0]);
            ed.renameTake (takes[1], "Punch");
        }
    }

    ed.addMarker (0, "Intro");
    ed.addMarker (bar * 4, "Hook");
    ed.addMarker (bar * 8, "Verse");
    ed.setLoop (bar * 4, bar * 8, true);
    ed.setPlayMode (PlayMode::song);   // the demo is an arrangement: play it, not one pattern
    juce::ignoreUnused (g1);

    if (session.save().failed()) return {};
    auto file = session.getFolder()->getSessionFile();
    session.closeCleanly();
    return file;
}
} // namespace campus
