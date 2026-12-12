// LKA Campus export tests (Spec 12): settings saved with the song, file names, ranges, the
// automatic tail, dither and the loudness range. The render itself is tested in
// CampusPluginTests (it needs the engine and a plug-in). AGPLv3.
#include "ExportLogic.h"
#include <cstdio>

using namespace campus::exporting;

namespace
{
int* checksPtr = nullptr;
int* failuresPtr = nullptr;

void expect (bool ok, const juce::String& what)
{
    ++*checksPtr;
    if (! ok)
    {
        ++*failuresPtr;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

void testSettings()
{
    std::printf ("Export: settings and defaults (Spec 12 table)\n");
    ExportSettings d;
    expect (d.range == ExportSettings::Range::song && ! d.mixOnly && d.bits == 24 && d.dither
            && d.tail == ExportSettings::Tail::automatic && ! d.realTime && d.showInFolder,
            "defaults: whole song, master, 24-bit, dither on, tail auto, faster than real time, show in folder");
    auto fromNothing = ExportSettings::fromVar ({});
    expect (fromNothing.bits == 24 && fromNothing.dither, "a song with no saved settings gets the defaults");

    ExportSettings s;
    s.range = ExportSettings::Range::loop; s.mixOnly = true; s.bits = 16; s.dither = false;
    s.tail = ExportSettings::Tail::fixed; s.tailSeconds = 4.5; s.realTime = true; s.folder = "D:/Mixes"; s.showInFolder = false;
    const auto json = juce::JSON::toString (s.toVar());
    auto back = ExportSettings::fromVar (juce::JSON::parse (json));
    expect (back.range == s.range && back.mixOnly && back.bits == 16 && ! back.dither && back.tail == s.tail
            && std::abs (back.tailSeconds - 4.5) < 1e-9 && back.realTime && back.folder == "D:/Mixes" && ! back.showInFolder,
            "every setting survives the song file");
    expect (json.contains ("\"what\": \"mix\"") || json.contains ("\"what\":\"mix\""), "readable keys in the song file");
    auto odd = juce::JSON::parse ("{\"bits\": 12}");
    expect (ExportSettings::fromVar (odd).bits == 24, "an unknown bit depth falls back to 24");
}

void testNames()
{
    std::printf ("Export: file names\n");
    expect (defaultFileName ("Late Night", false) == "Late Night (Master).wav", "Master name");
    expect (defaultFileName ("Late Night", true) == "Late Night (Mix).wav", "Mix only name");
    expect (safeFileName ("A/B:C*D?\"E<F>|G\\") == "A-B-C-D--E-F--G-", "Windows-forbidden characters replaced");
    expect (safeFileName ("Song. ") == "Song", "no trailing dot or space");
    expect (safeFileName ("CON") == "_CON", "reserved device names avoided");
    expect (defaultFileName ({}, false) == "Untitled (Master).wav", "an unnamed song");

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-export-names");
    dir.deleteRecursively();
    dir.createDirectory();
    auto f = dir.getChildFile ("X (Master).wav");
    expect (freeFile (f) == f, "a free name is used as it is");
    f.create();
    expect (freeFile (f).getFileName() == "X (Master) 2.wav", "never overwrites: the next free name");
    dir.deleteRecursively();
}

void testRange()
{
    std::printf ("Export: ranges\n");
    auto r = rangeFor (ExportSettings::Range::song, 480000, { 10, 20 }, { 30, 40 });
    expect (r.start == 0 && r.end == 480000, "whole song: bar 1 to the end of the last clip");
    expect (rangeFor (ExportSettings::Range::loop, 1, { 10, 20 }, {}).start == 10, "loop range");
    expect (rangeFor (ExportSettings::Range::selection, 1, {}, { 30, 40 }).end == 40, "selection");
    expect (rangeFor (ExportSettings::Range::song, 0, {}, {}).isEmpty(), "an empty song has nothing to export");
}

void testTail()
{
    std::printf ("Export: tail (Spec 12: Auto until -90 dBFS for 1 s, at most 10 s)\n");
    const double rate = 1000.0;   // small numbers: 1 s = 1000 frames
    std::vector<float> l (100), r (100);
    float* ch[2] { l.data(), r.data() };

    TailDetector off (rate, ExportSettings::Tail::off, 0);
    expect (off.finished() && off.feed (ch, 2, 100) == 0, "Off: no tail at all");

    TailDetector fixed (rate, ExportSettings::Tail::fixed, 0.25);
    int kept = 0;
    for (int b = 0; b < 5; ++b) kept += fixed.feed (ch, 2, 100);
    expect (kept == 250 && fixed.finished(), "fixed: exactly the seconds asked for");

    TailDetector autoTail (rate, ExportSettings::Tail::automatic, 0);
    kept = 0;
    // 0.35 s of a decaying tail above -90 dBFS, then silence.
    for (int b = 0; b < 30 && ! autoTail.finished(); ++b)
    {
        for (int i = 0; i < 100; ++i)
        {
            const int t = b * 100 + i;
            l[(size_t) i] = r[(size_t) i] = t < 350 ? 0.01f : 0.0f;
        }
        kept += autoTail.feed (ch, 2, 100);
    }
    expect (autoTail.finished(), "Auto stops once it has been quiet for a second");
    expect (kept == 1350, "and keeps the tail plus that quiet second (kept " + juce::String (kept) + ")");

    TailDetector endless (rate, ExportSettings::Tail::automatic, 0);
    std::fill (l.begin(), l.end(), 0.5f); std::fill (r.begin(), r.end(), 0.5f);
    kept = 0;
    for (int b = 0; b < 200 && ! endless.finished(); ++b) kept += endless.feed (ch, 2, 100);
    expect (kept == 10000, "a tail that never fades is cut at 10 seconds");
}

void testDither()
{
    std::printf ("Export: TPDF dither\n");
    std::vector<float> a (48000, 0.0f), b (48000, 0.0f);
    float* ch[2] { a.data(), b.data() };
    Ditherer d16 (16);
    d16.apply (ch, 2, 48000);
    const float lsb = 1.0f / 32768.0f;
    float peak = 0.0f; double mean = 0.0, power = 0.0;
    for (auto x : a) { peak = std::max (peak, std::abs (x)); mean += x; power += (double) x * x; }
    mean /= 48000.0; power /= 48000.0;
    expect (peak <= lsb && peak > 0.5f * lsb, "16-bit: triangular noise of at most one LSB");
    expect (std::abs (mean) < 0.05 * lsb, "zero mean");
    expect (std::abs (std::sqrt (power) - lsb / std::sqrt (6.0)) < 0.05 * lsb, "TPDF power (LSB / sqrt 6)");
    std::vector<float> c (16, 0.25f);
    float* one[1] { c.data() };
    Ditherer d32 (32);
    d32.apply (one, 1, 16);
    expect (c[0] == 0.25f && c[15] == 0.25f, "32-bit float is never dithered");
}

void testLoudnessRange()
{
    std::printf ("Export: loudness range (EBU Tech 3342)\n");
    std::vector<float> flat (100, -14.0f);
    expect (std::abs (loudnessRange (flat)) < 1e-6, "steady loudness: 0 LU");
    std::vector<float> two;
    for (int i = 0; i < 50; ++i) two.push_back (-20.0f);
    for (int i = 0; i < 50; ++i) two.push_back (-10.0f);
    expect (std::abs (loudnessRange (two) - 10.0) < 1e-6, "quiet verse, loud chorus: 10 LU");
    two.push_back (-80.0f); two.push_back (-45.0f);
    expect (std::abs (loudnessRange (two) - 10.0) < 1e-6, "silence and anything 20 LU under the mean are gated out");
}

void testReport()
{
    std::printf ("Export: the report\n");
    Report r;
    r.fileName = "Exports/Late Night (Master).wav"; r.bits = 24; r.sampleRate = 48000; r.seconds = 192.2;
    r.integratedLufs = -9.14; r.truePeakDb = -1.04; r.rangeLu = 5.23;
    const auto t = r.toText();
    expect (t.contains ("Exports/Late Night (Master).wav, 24-bit, 48 kHz, 3:12"), "file line as in Spec 12");
    expect (t.contains ("-9.1 LUFS") && t.contains ("-1.0 dBTP") && t.contains ("5.2 LU"), "numbers to one decimal");
    expect (r.note().isEmpty(), "no note at -1.0 dBTP");
    r.truePeakDb = -0.3;
    expect (r.toText().contains ("streaming services"), "a note when the true peak is above -1 dBTP");
    r.sampleRate = 44100; r.bits = 32;
    expect (r.toText().contains ("32-bit float, 44.1 kHz"), "44.1 kHz and float");
    expect (formatDuration (59.6) == "1:00" && formatDuration (5) == "0:05", "durations");
}
} // namespace

void runExportTests (int& checks, int& failures)
{
    checksPtr = &checks;
    failuresPtr = &failures;
    testSettings();
    testNames();
    testRange();
    testTail();
    testDither();
    testLoudnessRange();
    testReport();
}
