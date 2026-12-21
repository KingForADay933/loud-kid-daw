// LKA Campus import tests (Spec 2 import rule): MP3 and other formats become WAVs at the song's
// rate in Audio/, WAVs already at the song's rate are copied byte for byte, the resampler keeps
// pitch and length and doesn't alias, and a bad file leaves nothing behind. AGPLv3.
#include "AudioImport.h"
#include "NewSong.h"
#include <cmath>
#include <cstdio>

using namespace campus;
using namespace campus::audioimport;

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

juce::File fixture (const char* name) { return juce::File (CAMPUS_APP_TEST_FIXTURES).getChildFile (name); }

juce::File tempDir (const char* name)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

juce::File writeSine (const juce::File& f, double rate, double hz, double seconds, int channels, int bits = 24, float gain = 0.5f)
{
    const int n = (int) std::llround (rate * seconds);
    juce::AudioBuffer<float> b (channels, n);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            b.setSample (c, i, gain * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate));
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> s = std::make_unique<juce::FileOutputStream> (f);
    auto w = wav.createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits));
    w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}

struct Loaded
{
    juce::AudioBuffer<float> audio;
    double rate = 0;
    int bits = 0;
    bool isFloat = false;
};

Loaded load (const juce::File& f)
{
    Loaded l;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    if (r == nullptr) return l;
    l.rate = r->sampleRate;
    l.bits = (int) r->bitsPerSample;
    l.isFloat = r->usesFloatingPointData;
    l.audio.setSize ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&l.audio, 0, (int) r->lengthInSamples, 0, true, true);
    return l;
}

/** Frequency from upward zero crossings over [from, to), skipping the edges. */
double frequencyOf (const juce::AudioBuffer<float>& b, double rate, int from, int to)
{
    auto* x = b.getReadPointer (0);
    int first = -1, last = -1, count = 0;
    for (int i = juce::jmax (1, from); i < juce::jmin (to, b.getNumSamples()); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            if (first < 0) first = i; else ++count;
            last = i;
        }
    return count > 0 ? rate * count / (double) (last - first) : 0.0;
}

double rmsOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0;
    auto* x = b.getReadPointer (0);
    for (int i = from; i < to; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / juce::jmax (1, to - from));
}

void testNames()
{
    std::printf ("Import: which files\n");
    expect (canImport ("C:/Beats/Late Bus.mp3") && canImport ("x.MP3") && canImport ("x.wav") && canImport ("x.flac")
            && canImport ("x.aiff") && canImport ("x.ogg"), "MP3 (any case), WAV, FLAC, AIFF and OGG are importable");
    expect (! canImport ("x.m4a") && ! canImport ("x.campus") && ! canImport ("mp3"), "other files are not");
    expect (chooserPattern().contains ("*.mp3") && chooserPattern().startsWith ("*.wav;*.mp3"), "the Import window lists MP3: " + chooserPattern());
}

void testWavSameRateIsCopied()
{
    std::printf ("Import: a WAV at the song's rate is copied as it is\n");
    auto dir = tempDir ("campus-import-copy");
    auto src = writeSine (dir.getChildFile ("Vox.wav"), 48000, 440, 0.5, 1);
    Imported im;
    auto r = importInto (src, dir.getChildFile ("Audio"), 48000, im);
    expect (r.wasOk(), "imports: " + r.getErrorMessage());
    expect (! im.converted && im.file.getFileName() == "Vox.wav" && im.file.getParentDirectory().getFileName() == "Audio", "copied to Audio/Vox.wav");
    expect (im.file.hasIdenticalContentTo (src), "byte for byte");
    expect (im.channels == 1 && im.length == 24000, "mono, 24000 samples");

    Imported again;
    importInto (src, dir.getChildFile ("Audio"), 48000, again);
    expect (again.file.getFileName() == "Vox 2.wav", "a second import gets a free name: " + again.file.getFileName());
}

void testWavOtherRateIsConverted()
{
    std::printf ("Import: a 44.1 kHz WAV in a 48 kHz song keeps its pitch and length\n");
    auto dir = tempDir ("campus-import-rate");
    auto src = writeSine (dir.getChildFile ("Loop.wav"), 44100, 1000, 2.0, 2, 16);
    const auto before = src.getLastModificationTime();
    Imported im;
    auto r = importInto (src, dir.getChildFile ("Audio"), 48000, im);
    expect (r.wasOk(), "imports: " + r.getErrorMessage());
    expect (im.converted && im.file.getFileName() == "Loop.wav", "converted to Audio/Loop.wav");
    expect (im.length == 96000 && im.channels == 2, "2 s at 48 kHz = 96000 samples, stereo: " + juce::String (im.length));
    auto l = load (im.file);
    expect (juce::exactlyEqual (l.rate, 48000.0) && l.isFloat && l.bits == 32, "written as 48 kHz 32-bit float");
    const auto f = frequencyOf (l.audio, 48000, 4800, 91200);
    expect (std::abs (f - 1000.0) < 0.5, "still 1 kHz: " + juce::String (f, 3));
    const auto rms = rmsOf (l.audio, 4800, 91200);
    expect (std::abs (rms - 0.5 / std::sqrt (2.0)) < 0.005, "same level: rms " + juce::String (rms, 4));
    expect (src.existsAsFile() && src.getLastModificationTime() == before, "the original is left alone");
}

void testDownsampleNoAliasing()
{
    std::printf ("Import: 96 kHz to 48 kHz removes what 48 kHz can't hold (no aliasing)\n");
    auto dir = tempDir ("campus-import-alias");
    auto high = writeSine (dir.getChildFile ("Air.wav"), 96000, 30000, 1.0, 1);
    auto ok = writeSine (dir.getChildFile ("Tone.wav"), 96000, 5000, 1.0, 1);
    Imported a, b;
    importInto (high, dir.getChildFile ("Audio"), 48000, a);
    importInto (ok, dir.getChildFile ("Audio"), 48000, b);
    auto la = load (a.file), lb = load (b.file);
    expect (a.length == 48000 && b.length == 48000, "1 s = 48000 samples");
    const auto alias = juce::Decibels::gainToDecibels ((float) rmsOf (la.audio, 2400, 45600) / 0.3536f);
    expect (alias < -60.0f, "a 30 kHz tone comes out below -60 dB, not as a 18 kHz whistle: " + juce::String (alias, 1) + " dB");
    expect (std::abs (frequencyOf (lb.audio, 48000, 2400, 45600) - 5000.0) < 0.5, "a 5 kHz tone stays 5 kHz");
    expect (std::abs (rmsOf (lb.audio, 2400, 45600) - 0.3536) < 0.005, "and keeps its level");
}

void testMp3()
{
    std::printf ("Import: MP3 beats\n");
    auto dir = tempDir ("campus-import-mp3");
    const auto src = fixture ("beat-1k-44100.mp3");
    expect (src.existsAsFile(), "fixture is there: " + src.getFullPathName());
    juce::MemoryBlock original;
    src.loadFileAsData (original);
    Imported im;
    auto r = importInto (src, dir.getChildFile ("Audio"), 48000, im);
    expect (r.wasOk(), "a 44.1 kHz MP3 imports into a 48 kHz song: " + r.getErrorMessage());
    expect (im.converted && im.file.getFileName() == "beat-1k-44100.wav", "it becomes a WAV in Audio/: " + im.file.getFileName());
    // 2 s of audio, plus the encoder's delay and padding (under 0.1 s).
    expect (im.length >= 96000 && im.length < 96000 + 4800 && im.channels == 2, "about 2 s at 48 kHz, stereo: " + juce::String (im.length));
    auto l = load (im.file);
    expect (juce::exactlyEqual (l.rate, 48000.0) && l.isFloat, "48 kHz float WAV");
    const auto f = frequencyOf (l.audio, 48000, 9600, 86400);
    expect (std::abs (f - 1000.0) < 1.0, "plays at the right speed (1 kHz stays 1 kHz): " + juce::String (f, 2));
    expect (rmsOf (l.audio, 9600, 86400) > 0.05, "not silent (the fixture is a -18 dB tone)");
    juce::MemoryBlock after;
    src.loadFileAsData (after);
    expect (after == original, "the MP3 is left alone");

    Imported same;
    r = importInto (src, dir.getChildFile ("Audio"), 44100, same);
    expect (r.wasOk() && same.converted && juce::exactlyEqual (load (same.file).rate, 44100.0), "in a 44.1 kHz song it is decoded without resampling");
    expect (same.file.getFileName() == "beat-1k-44100 2.wav", "under a free name");

    Imported tagged;
    r = importInto (fixture ("tagged-500hz-48000-mono.mp3"), dir.getChildFile ("Audio"), 48000, tagged);
    expect (r.wasOk(), "an MP3 with ID3 tags and cover art imports: " + r.getErrorMessage());
    auto lt = load (tagged.file);
    expect (tagged.channels == 1 && std::abs (frequencyOf (lt.audio, 48000, 4800, 43200) - 500.0) < 1.0, "mono, 500 Hz");
}

void testBadFiles()
{
    std::printf ("Import: files that aren't audio\n");
    auto dir = tempDir ("campus-import-bad");
    auto fake = dir.getChildFile ("Not a beat.mp3");
    fake.replaceWithText ("this is not an mp3");
    Imported im;
    auto r = importInto (fake, dir.getChildFile ("Audio"), 48000, im);
    expect (r.failed() && r.getErrorMessage().contains ("Not a beat.mp3"), "a fake MP3 fails with its name: " + r.getErrorMessage());
    expect (dir.getChildFile ("Audio").findChildFiles (juce::File::findFiles, false).isEmpty(), "and leaves nothing in Audio/");
    r = importInto (dir.getChildFile ("gone.mp3"), dir.getChildFile ("Audio"), 48000, im);
    expect (r.failed(), "a missing file fails");
    auto m4a = dir.getChildFile ("song.m4a");
    m4a.replaceWithText ("x");
    r = importInto (m4a, dir.getChildFile ("Audio"), 48000, im);
    expect (r.failed() && r.getErrorMessage().contains ("MP3"), "an M4A says which kinds work: " + r.getErrorMessage());
}

void testSpeed()
{
    std::printf ("Import: a 3-minute beat converts quickly\n");
    auto dir = tempDir ("campus-import-speed");
    auto src = writeSine (dir.getChildFile ("Long.wav"), 44100, 220, 180.0, 2, 16);
    Imported im;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    double lastProgress = 0;
    auto r = importInto (src, dir.getChildFile ("Audio"), 48000, im, [&] (double p) { lastProgress = p; });
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::printf ("  3 min stereo 44.1 -> 48 kHz: %.0f ms\n", ms);
    expect (r.wasOk() && im.length == 180 * 48000, "converted: " + juce::String (im.length));
    expect (juce::exactlyEqual (lastProgress, 1.0), "progress reaches 1");
    expect (ms < 15000, "in under 15 s");
    dir.deleteRecursively();
}

void testBackgroundImport()
{
    std::printf ("Import: files convert on a worker thread, and stopping cleans up\n");
    auto dir = tempDir ("campus-import-background");
    auto a = writeSine (dir.getChildFile ("Beat.wav"), 44100, 220, 20.0, 2, 16);
    auto b = writeSine (dir.getChildFile ("Vox.wav"), 48000, 440, 0.5, 1);
    {
        BackgroundImport job ({ a.getFullPathName(), b.getFullPathName(), dir.getChildFile ("gone.mp3").getFullPathName() },
                              dir.getChildFile ("Audio"), 48000);
        expect (! job.isDone() && job.takeResults().empty(), "nothing before it starts");
        job.start();
        double seen = 0;
        bool grew = true;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (! job.isDone() && juce::Time::getMillisecondCounterHiRes() - t0 < 30000)
        {
            const auto p = job.getProgress();
            grew = grew && p >= seen;
            seen = p;
            juce::Thread::sleep (2);
        }
        expect (job.isDone(), "finishes");
        expect (grew && juce::exactlyEqual (job.getProgress(), 1.0), "progress only goes up, to 1");
        auto res = job.takeResults();
        expect (res.size() == 3, "one result per file");
        if (res.size() == 3)
        {
            expect (res[0].result.wasOk() && res[0].imported.converted && res[0].imported.length == 20 * 48000,
                    "the 44.1 kHz beat is converted: " + res[0].result.getErrorMessage());
            expect (res[1].result.wasOk() && ! res[1].imported.converted, "the 48 kHz vocal is copied");
            expect (res[2].result.failed(), "a missing file fails on its own");
        }
    }
    {
        auto audio = dir.getChildFile ("Stopped");
        auto big = writeSine (dir.getChildFile ("Long.wav"), 44100, 220, 180.0, 2, 16);
        {
            BackgroundImport job ({ big.getFullPathName() }, audio, 48000);
            job.start();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (job.getProgress() <= 0.0 && juce::Time::getMillisecondCounterHiRes() - t0 < 10000) juce::Thread::sleep (1);
            // Deleting the job mid-way stops it.
        }
        expect (audio.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty(), "a stopped import leaves no half-written WAV");
    }
    dir.deleteRecursively();
}

void testCollectPadSounds()
{
    std::printf ("Save: library sounds on pads are copied into the song\n");
    auto parent = tempDir ("campus-collect-pads");
    auto library = parent.getChildFile ("Library");
    library.createDirectory();
    auto kick = writeSine (library.getChildFile ("Kick.wav"), 44100, 60, 0.3, 1);
    juce::File folderFile;
    expect (SongFolder::create (parent, "Fresh", folderFile).wasOk(), "song folder made");
    SongFolder folder (folderFile);

    auto doc = createNewSong();
    SongEditor ed (*doc);
    const auto drums = ed.addTrack (TrackType::instrument, "Drums");
    auto pad = [] (const juce::String& file)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("file", file);
        o->setProperty ("gainDb", -6.0);
        return juce::var (o);
    };
    ed.setInstrumentPad (drums, "1", pad (kick.getFullPathName()));
    ed.setInstrumentPad (drums, "2", pad (kick.getFullPathName()));
    ed.setInstrumentPad (drums, "3", pad ("starter:kick-1-trap-punch.wav"));
    ed.setInstrumentPad (drums, "4", pad (library.getChildFile ("Gone.wav").getFullPathName()));

    juce::StringArray failed;
    const int n = collectPadSounds (*doc, folder, failed);
    expect (n == 2 && failed.isEmpty(), "the two library pads change: " + juce::String (n));
    auto pads = doc->getSong().findTrack (drums).getInstrument().getExtra().getProperty ("pads", {});
    const auto f1 = pads.getProperty ("1", {}).getProperty ("file", {}).toString();
    const auto f2 = pads.getProperty ("2", {}).getProperty ("file", {}).toString();
    expect (f1 == "song:Audio/Kick.wav" && f2 == f1, "both play one copy in Audio/: " + f1 + ", " + f2);
    expect (pads.getProperty ("1", {}).getProperty ("source", {}).toString() == kick.getFullPathName(), "the library path is kept as its source");
    expect (juce::exactlyEqual ((double) pads.getProperty ("1", {}).getProperty ("gainDb", 0.0), -6.0), "the pad's other settings stay");
    expect (pads.getProperty ("3", {}).getProperty ("file", {}).toString() == "starter:kick-1-trap-punch.wav", "starter kit pads stay as they are");
    expect (pads.getProperty ("4", {}).getProperty ("file", {}).toString().endsWith ("Gone.wav"), "a missing file is left named");
    auto copy = folderFile.getChildFile ("Audio/Kick.wav");
    expect (copy.existsAsFile() && juce::exactlyEqual (fileSampleRate (copy), 48000.0), "the copy is a WAV at the song's rate");
    expect (folderFile.getChildFile ("Audio").findChildFiles (juce::File::findFiles, false, "*.wav").size() == 1, "copied once");
    expect (collectPadSounds (*doc, folder, failed) == 0, "the next save changes nothing");
    parent.deleteRecursively();
}

/** A song saved before imports were converted: a 44.1 kHz WAV in a 48 kHz song's pool, its pool
    length scaled to 48 kHz. The engine played it sample for sample, so a click 1 s into the file
    sounded at 0.919 s on the timeline while the waveform drew it at 1 s. */
void testOldSongPoolIsRepaired()
{
    std::printf ("Open: pool files at another rate are converted, so sound and waveform line up\n");
    auto parent = tempDir ("campus-pool-rate");
    juce::File folderFile;
    auto r = SongFolder::create (parent, "Old Song", folderFile);
    expect (r.wasOk(), "song folder made: " + r.getErrorMessage());
    SongFolder folder (folderFile);
    auto audioDir = folderFile.getChildFile ("Audio");
    audioDir.createDirectory();

    // 3 s at 44.1 kHz with a click at exactly 1.000 s (file time).
    const int n = 3 * 44100;
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    for (int c = 0; c < 2; ++c) b.setSample (c, 44100, 0.9f);
    auto src = audioDir.getChildFile ("Beat.wav");
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> st = std::make_unique<juce::FileOutputStream> (src);
        auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (b, 0, n);
    }

    auto doc = createNewSong();
    expect (doc->getSong().getSampleRate() == 48000, "new songs are 48 kHz");
    SongEditor ed (*doc);
    const auto oldLength = (juce::int64) std::llround (n * 48000.0 / 44100.0); // what the old import stored
    const auto id = ed.addAudioFile ({ "Audio/Beat.wav", SongFolder::hashFile (src), 2, oldLength });
    const auto track = ed.addTrack (TrackType::audio, "Beat");
    const auto clip = ed.addAudioClip (doc->getSong().findTrack (track).getLanes().front().getId(), id, 0, LockMode::time);
    expect (juce::exactlyEqual (fileSampleRate (src), 44100.0), "the old pool file is 44.1 kHz");

    auto report = convertPoolToSongRate (*doc, folder);
    expect (report.fixed.size() == 1 && report.failed.isEmpty(), "one file converted");
    auto entry = doc->getSong().findAudioFile (id);
    expect (entry.getFile() == "Audio/Beat 48k.wav", "pool entry now points at Audio/Beat 48k.wav: " + entry.getFile());
    auto converted = folderFile.getChildFile (entry.getFile());
    auto l = load (converted);
    expect (juce::exactlyEqual (l.rate, 48000.0), "converted file is 48 kHz");
    expect (std::abs (entry.getLength() - oldLength) <= 1 && entry.getLength() == l.audio.getNumSamples(),
            "pool length is the file's real length and matches what the clip expects");
    expect (entry.getHash() == SongFolder::hashFile (converted), "hash is the new file's");
    expect (Clip (doc->getSong().findById (clip)).getSource() == id, "the clip still plays the entry");

    // Where the engine now plays the click (sample for sample) is where the waveform draws it:
    // song sample 48000, i.e. 1.000 s.
    int peakAt = 0;
    float peak = 0;
    for (int i = 0; i < l.audio.getNumSamples(); ++i)
        if (std::abs (l.audio.getSample (0, i)) > peak) { peak = std::abs (l.audio.getSample (0, i)); peakAt = i; }
    expect (std::abs (peakAt - 48000) <= 1, "click lands at 1.000 s on the timeline: sample " + juce::String (peakAt));
    expect (src.existsAsFile(), "the original 44.1 kHz file is kept");

    auto again = convertPoolToSongRate (*doc, folder);
    expect (! again.anyFixed() && again.failed.isEmpty(), "a second open changes nothing");
    parent.deleteRecursively();
}
} // namespace

void runImportTests (int& checks, int& failures)
{
    checksPtr = &checks;
    failuresPtr = &failures;
    testNames();
    testWavSameRateIsCopied();
    testWavOtherRateIsConverted();
    testDownsampleNoAliasing();
    testMp3();
    testBackgroundImport();
    testCollectPadSounds();
    testBadFiles();
    testSpeed();
    testOldSongPoolIsRepaired();
}
