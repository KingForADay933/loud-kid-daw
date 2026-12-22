// LKA Campus engine library tests. AGPLv3.
// Headless: they drive EngineCore::process() directly with made-up input, so they run in CI and
// on any PC. The hardware gate (ASIO on the owner's PC) was the spike's job; see spike-results/.
#include "Engine.h"
#include "RtCheck.h"
#include <NewSong.h>
#include <cstdio>
#include <cmath>
#include <set>

// The tests compare samples bit for bit on purpose.
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

using namespace campus;
using namespace campus::engine;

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

void section (const char* name) { std::printf ("%s\n", name); }

constexpr double sr = 48000.0;
constexpr int block = 128;

/** Deterministic noise, the same for a given index and channel. */
float noise (juce::int64 index, int channel)
{
    auto x = (unsigned long long) index * 0x9E3779B97F4A7C15ull + (unsigned long long) (channel + 1) * 0xBF58476D1CE4E5B9ull;
    x ^= x >> 31; x *= 0x94D049BB133111EBull; x ^= x >> 29;
    return (float) ((double) (x >> 11) / 9007199254740992.0 * 2.0 - 1.0) * 0.5f;
}

// ---- Test processors ---------------------------------------------------------------------------
struct DelayProc : Processor
{
    explicit DelayProc (int n) : amount (n) {}
    void prepare (double, int) override { line.allocate (2, amount); }
    void process (float* const* ch, int numCh, int n, const ProcessContext&) noexcept override { line.process (ch, numCh, n, amount); }
    int latencySamples() const noexcept override { return reported.load(); }
    int amount;
    std::atomic<int> reported { 0 };
    DelayLine line;
};

struct GainProc : Processor
{
    explicit GainProc (float g) : gain (g) {}
    void prepare (double, int) override {}
    void process (float* const* ch, int numCh, int n, const ProcessContext&) noexcept override
    {
        for (int c = 0; c < numCh; ++c) juce::FloatVectorOperations::multiply (ch[c], gain, n);
    }
    float gain;
};

/** An instrument that records the notes it receives, at absolute timeline positions. */
struct MidiLog : Processor
{
    struct Event { juce::int64 time; bool on; int channel, note, velocity; };
    void prepare (double, int) override { events.reserve (4096); }
    void process (float* const* ch, int numCh, int n, const ProcessContext& ctx) noexcept override
    {
        for (int c = 0; c < numCh; ++c) juce::FloatVectorOperations::clear (ch[c], n);
        if (ctx.midi == nullptr) return;
        for (const auto meta : *ctx.midi)
        {
            const auto m = meta.getMessage();
            if ((m.isNoteOn() || m.isNoteOff()) && events.size() < events.capacity())
                events.push_back ({ ctx.position + meta.samplePosition, m.isNoteOn(), m.getChannel(), m.getNoteNumber(), m.getVelocity() });
        }
    }
    std::vector<Event> events;
};

/** VStrip's live switch, as Campus calls it (Spec 10): 72 samples normally, 0 while live. */
struct LiveProc : Processor
{
    void prepare (double, int) override {}
    void process (float* const*, int, int, const ProcessContext&) noexcept override {}
    int latencySamples() const noexcept override { return live.load() ? 0 : 72; }
    void setLiveMonitoring (bool on) override { live.store (on); }
    std::atomic<bool> live { false };
};

/** Reads the sidechain: remembers the loudest sample it got there. */
struct SideProc : Processor
{
    void prepare (double, int) override {}
    void process (float* const*, int, int n, const ProcessContext& ctx) noexcept override
    {
        if (ctx.sidechain == nullptr) return;
        for (int i = 0; i < n; ++i) heard = juce::jmax (heard, std::abs (ctx.sidechain[0][i]));
    }
    bool hasSidechainInput() const noexcept override { return true; }
    float heard = 0.0f;
};

/** Spec 18: a processor with one automatable parameter, "amount" (0 to 10), that logs every
    value the engine sets and multiplies its audio by amount / 10. */
struct AutoProc : Processor
{
    void prepare (double, int) override {}
    void process (float* const* ch, int numCh, int n, const ProcessContext&) noexcept override
    {
        ++calls;
        for (int c = 0; c < numCh; ++c) juce::FloatVectorOperations::multiply (ch[c], (float) (amount / 10.0), n);
    }
    std::vector<AutoParam> automatableParameters() const override { return { { "amount", "Amount", automationRange (0) } }; }
    int automationIndex (const juce::String& id) const override { return id == "amount" ? 0 : -1; }
    autom::Range automationRange (int) const override { autom::Range r; r.min = 0; r.max = 10; r.def = 10; return r; }
    void setAutomatedValue (int index, double v) noexcept override { if (index == 0) { amount = v; ++sets; } }
    void setParameter (const juce::String& id, double v) override { if (id == "amount") amount = v; }
    bool automatesInSubBlocks() const noexcept override { return true; }
    double amount = 10.0;
    int sets = 0, calls = 0;
};

std::map<juce::String, Processor*> made; // insert id -> processor, for the tests to poke

std::shared_ptr<Processor> testFactory (const InsertInfo& info)
{
    std::shared_ptr<Processor> p;
    if (info.type.startsWith ("test.echo:"))
    {
        // Delays its input but reports no latency: a tail, like a reverb or delay throw.
        p = std::make_shared<DelayProc> (info.type.fromFirstOccurrenceOf (":", false, false).getIntValue());
    }
    else if (info.type.startsWith ("test.delay:"))
    {
        auto d = std::make_shared<DelayProc> (info.type.fromFirstOccurrenceOf (":", false, false).getIntValue());
        d->reported.store (d->amount);
        p = d;
    }
    else if (info.type.startsWith ("test.gain:"))
        p = std::make_shared<GainProc> (info.type.fromFirstOccurrenceOf (":", false, false).getFloatValue());
    else if (info.type == InsertType::talentShow || info.type == InsertType::vst3)   // vst3: a stand-in synth
        p = std::make_shared<MidiLog>();
    else if (info.type == "test.live")
        p = std::make_shared<LiveProc>();
    else if (info.type == "test.auto")
        p = std::make_shared<AutoProc>();
    else if (info.type == "test.side")
        p = std::make_shared<SideProc>();
    if (p != nullptr) made[info.id] = p.get();
    return p;
}

juce::File scratch (const juce::String& name)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-engine-lib-tests").getChildFile (name);
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

/** One song, one engine, and a fake device: process() with input and output buffers. */
struct Rig
{
    explicit Rig (const juce::String& name, bool patternMode = false)
    {
        auto parent = scratch (name);
        SongFolder::create (parent, name, songDir);
        folder = std::make_unique<SongFolder> (songDir);
        doc = createNewSong ({ name, 48000, false, false });
        ed = std::make_unique<SongEditor> (*doc);
        if (! patternMode) ed->setPlayMode (PlayMode::song);
        engine.prepare (sr, block, 2, 2);
        engine.attach (*doc, songDir);
        in.setSize (2, block);
        out.setSize (2, block);
    }

    ~Rig() { engine.detach(); }

    /** A stereo (or mono) noise file in Audio/, added to the pool. */
    juce::String addNoiseFile (const juce::String& fileName, int channels, int frames, juce::int64 seed)
    {
        auto f = folder->getSubfolder ("Audio").getChildFile (fileName);
        WavFileWriter w;
        w.open (f, sr, channels, WavFileWriter::Format::float32);
        std::vector<float> l ((size_t) frames), r ((size_t) frames);
        for (int i = 0; i < frames; ++i) { l[(size_t) i] = noise (seed + i, 0); r[(size_t) i] = noise (seed + i, 1); }
        const float* ch[2] { l.data(), r.data() };
        w.write (ch, frames);
        w.close();
        RecordedFile rf { folder->relativePathOf (f), SongFolder::hashFile (f), channels, frames };
        return ed->addAudioFile (rf);
    }

    juce::String laneOf (const juce::String& trackId) { return doc->getSong().findTrack (trackId).getLanes().front().getId(); }

    /** Runs blocks; the disk and the message thread are serviced between them, as their threads would. */
    void run (int blocks, bool keepOutput = true)
    {
        for (int b = 0; b < blocks; ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i)
                    in.setSample (c, i, liveInput ? noise (inputFrame + i, c + 7) : 0.0f);
            inputFrame += block;
            if (! threaded)
                engine.diskReader().serviceAllNow();
            else
                juce::Thread::sleep (2); // about a block's time at 48 kHz, so the threads keep up as on a device
            engine.core().process (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, block);
            if (keepOutput)
                for (int i = 0; i < block; ++i) { left.push_back (out.getSample (0, i)); right.push_back (out.getSample (1, i)); }
            engine.service();
        }
    }

    /** Rebuilds, then lets new tracks finish their 5 ms appear fade before the test plays. */
    void rebuild()
    {
        engine.rebuildNow();
        run (4, false);
    }

    void runUntilStopped (int maxBlocks)
    {
        for (int b = 0; b < maxBlocks && engine.isPlaying(); ++b)
            run (1);
    }

    juce::File songDir;
    std::unique_ptr<SongFolder> folder;
    std::unique_ptr<SongDocument> doc;
    std::unique_ptr<SongEditor> ed;
    Engine engine { testFactory };
    juce::AudioBuffer<float> in, out;
    std::vector<float> left, right;
    juce::int64 inputFrame = 0;
    bool liveInput = false;
    bool threaded = false;
};

float maxAbs (const std::vector<float>& v, size_t from = 0, size_t to = SIZE_MAX)
{
    float m = 0.0f;
    for (size_t i = from; i < juce::jmin (to, v.size()); ++i) m = juce::jmax (m, std::abs (v[i]));
    return m;
}

// ================================================================================================
void testHelpers()
{
    section ("Helpers: inputs, outputs, pads, fades");
    expect (parseInput ("in1") == std::make_pair (0, 1), "in1 is input 0, mono");
    expect (parseInput ("in1+2") == std::make_pair (0, 2), "in1+2 is a stereo pair");
    expect (parseInput ("") == std::make_pair (-1, 0), "no input");
    expect (parseOutput ("out1+2") == std::make_pair (0, 2), "out1+2");
    expect (parseOutput ("out3+4") == std::make_pair (2, 2), "out3+4 (cue)");
    expect (padNote ("A1") == 36 && padNote ("A8") == 43 && padNote ("B1") == 52 && padNote ("D16") == 99, "pad notes 36 to 99 (Spec 7)");
    expect (padNote ("E1") == -1, "not a pad");
    expect (fadeGain (0.0f, 0.0f) == 0.0f && fadeGain (1.0f, 0.0f) == 1.0f && std::abs (fadeGain (0.5f, 0.0f) - 0.5f) < 1e-6f, "linear fade");
    expect (std::abs (fadeGain (0.5f, 1.0f) - 0.70710677f) < 1e-5f, "equal-power fade is -3 dB in the middle");
}

void testTimeAndBeatLockedClips()
{
    section ("Playback: time-locked and beat-locked clips land on the exact sample");
    Rig rig ("clips");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 20000, 1000);
    const auto trk = rig.ed->addTrack (TrackType::audio, "Gtr");
    rig.ed->addAudioClip (rig.laneOf (trk), audio, 1000, LockMode::time);
    const auto tick = (juce::int64) 3840;
    rig.ed->addAudioClip (rig.laneOf (trk), audio, tick, LockMode::beat);
    rig.rebuild();
    const auto beatStart = rig.doc->getSong().getTempoMap().ticksToSamples (tick);

    rt::resetCounters();
    rig.engine.play();
    rig.run ((int) ((beatStart + 21000) / block) + 1);
    expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread");

    bool exact = true;
    for (juce::int64 t = 0; t < 1000; ++t) exact = exact && rig.left[(size_t) t] == 0.0f;
    for (juce::int64 t = 1000; t < 21000; ++t)
        exact = exact && rig.left[(size_t) t] == noise (1000 + t - 1000, 0) && rig.right[(size_t) t] == noise (1000 + t - 1000, 1);
    expect (exact, "time-locked clip at sample 1000 plays the file sample for sample");
    bool beat = true;
    for (juce::int64 t = beatStart; t < beatStart + 20000; ++t)
        beat = beat && rig.left[(size_t) t] == noise (1000 + t - beatStart, 0);
    expect (beat && rig.left[(size_t) beatStart - 1] == 0.0f, "beat-locked clip at bar 2 starts at ticksToSamples(3840) = " + juce::String (beatStart));
    expect (rig.engine.core().stats.underrunEvents.load() == 0, "no disk under-runs");

    // Clip gain, offset, mono pan law
    section ("Playback: clip gain, trim offset, mono pan law");
    Rig r2 ("gain");
    const auto mono = r2.addNoiseFile ("m.wav", 1, 10000, 5);
    const auto t2 = r2.ed->addTrack (TrackType::audio, "Mono");
    const auto clip = r2.ed->addAudioClip (r2.laneOf (t2), mono, 0, LockMode::time);
    r2.ed->setClipBounds (clip, 0, 5000, 100);
    r2.ed->setClipGain (clip, -6.0);
    r2.rebuild();
    r2.engine.play();
    r2.run (60);
    const float g = juce::Decibels::decibelsToGain (-6.0f) * std::cos (juce::MathConstants<float>::pi * 0.25f);
    bool ok = true;
    for (int t = 0; t < 5000; ++t)
        ok = ok && std::abs (r2.left[(size_t) t] - noise (5 + 100 + t, 0) * g) < 1e-6f && std::abs (r2.right[(size_t) t] - noise (5 + 100 + t, 0) * g) < 1e-6f;
    expect (ok, "offset 100, -6 dB, mono track at -3 dB each side (constant power, Spec 10)");
    expect (maxAbs (r2.left, 5000) == 0.0f, "silent after the clip ends (no automatic edge fade)");
}

void testOverlapCrossfade()
{
    section ("Playback: overlapping clips crossfade equal power (Spec 9, X2)");
    Rig rig ("overlap");
    const auto a = rig.addNoiseFile ("a.wav", 2, 10000, 0);
    const auto b = rig.addNoiseFile ("b.wav", 2, 10000, 50000);
    const auto trk = rig.ed->addTrack (TrackType::audio, "T");
    rig.ed->addAudioClip (rig.laneOf (trk), a, 0, LockMode::time);
    rig.ed->addAudioClip (rig.laneOf (trk), b, 8000, LockMode::time); // overlap 8000..10000
    rig.rebuild();
    rig.engine.play();
    rig.run (150);
    const auto snap = rig.engine.currentSnapshot();
    const auto& regs = snap->tracks[(size_t) snap->indexOf (trk)].regions;
    expect (regs.size() == 2 && regs[0].fadeOut.length == 2000 && regs[1].fadeIn.length == 2000, "both sides fade over the 2000-sample overlap");
    const int mid = 9000;
    const float w = std::sin (0.5f * juce::MathConstants<float>::halfPi);
    const float want = noise (mid, 0) * fadeGain ((float) (10000 - mid - 1) / 2000.0f, 1.0f) + noise (50000 + mid - 8000, 0) * fadeGain ((mid - 8000) / 2000.0f, 1.0f);
    expect (std::abs (rig.left[mid] - want) < 1e-5f, "mid-overlap sample is the equal-power mix");
    juce::ignoreUnused (w);
    expect (rig.left[7999] == noise (7999, 0) && rig.left[10000] == noise (50000 + 2000, 0), "outside the overlap each clip plays untouched");
}

void testCompPlayback()
{
    section ("Playback: a vocal comp plays its takes, crossfaded 10 ms at each boundary (Spec 8)");
    Rig rig ("comp");
    const auto vox = rig.ed->addVocalBooth ("Vox", "in1", false, false);
    rig.ed->setArmed (vox, false);
    const auto f1 = rig.addNoiseFile ("t1.wav", 1, 60000, 0);
    const auto f2 = rig.addNoiseFile ("t2.wav", 1, 60000, 100000);
    const auto pass1 = rig.ed->allocatePass();
    auto af1 = rig.doc->getSong().findAudioFile (f1);
    auto af2 = rig.doc->getSong().findAudioFile (f2);
    RecordedFile r1 { af1.getFile(), af1.getHash(), 1, 60000 }, r2 { af2.getFile(), af2.getHash(), 1, 60000 };
    const auto takes1 = rig.ed->recordPass (vox, r1, { { 10000, 5000, 40000 } }, pass1);
    const auto takes2 = rig.ed->recordPass (vox, r2, { { 20000, 15000, 10000 } }, rig.ed->allocatePass());
    // Comp now: [10000,20000) take1, [20000,30000) take2, [30000,50000) take1
    rig.rebuild();
    rig.engine.play();
    rig.run (450);
    const float g = std::cos (juce::MathConstants<float>::pi * 0.25f); // mono vocal, centre
    auto take1At = [&] (int t) { return noise (5000 + (t - 10000), 0) * g; };
    auto take2At = [&] (int t) { return noise (100000 + 15000 + (t - 20000), 0) * g; };
    expect (std::abs (rig.left[15000] - take1At (15000)) < 1e-6f, "inside segment 1: take 1");
    expect (std::abs (rig.left[25000] - take2At (25000)) < 1e-6f, "inside segment 2: take 2");
    expect (std::abs (rig.left[40000] - take1At (40000)) < 1e-6f, "inside segment 3: take 1 again");
    expect (rig.left[9999] == 0.0f && rig.left[50000] == 0.0f, "silence outside the comp");
    // At the boundary both takes are heard, each at -3 dB (equal power).
    const float both = take1At (20000) * fadeGain ((float) (240 - 1 - 0) / 480.0f, 1.0f) + take2At (20000) * fadeGain (240.0f / 480.0f, 1.0f);
    expect (std::abs (rig.left[20000] - both) < 1e-3f, "boundary sample is a crossfade of both takes");

    auto replay = [&]
    {
        rig.engine.stop();
        rig.run (1);
        rig.engine.locate (0);
        rig.rebuild();
        rig.run (1);
        rig.left.clear();
        rig.engine.play();
        rig.run (450);
    };

    section ("Playback: a comp boundary's own crossfade length (format 2, X2 handles)");
    rig.ed->setCompFade (vox, 1, 0);
    replay();
    expect (std::abs (rig.left[19999] - take1At (19999)) < 1e-6f && std::abs (rig.left[20000] - take2At (20000)) < 1e-6f,
            "fade 0 at the first boundary: a hard cut");
    expect (std::abs (rig.left[30000] - take1At (30000)) > 1e-6f || std::abs (rig.left[30000] - take2At (30000)) > 1e-6f,
            "the other boundary keeps the 10 ms default");

    section ("Playback: Listen plays one whole take instead of the comp (Spec 8)");
    rig.engine.setListenTake (vox, takes2[0]);
    replay();
    expect (rig.left[15000] == 0.0f && rig.left[40000] == 0.0f, "outside the take: silence, the comp is not heard");
    expect (std::abs (rig.left[25000] - take2At (25000)) < 1e-6f, "inside the take: the take");
    rig.engine.setListenTake (vox, {});
    replay();
    expect (std::abs (rig.left[40000] - take1At (40000)) < 1e-6f, "Listen off: the comp again");

    section ("Playback: take lanes hold clips; moved, gained and split clips play through the comp (format 3)");
    rig.ed->setCompFade (vox, 1, -1);
    auto song = rig.doc->getSong();
    const auto c2 = Take (song.findById (takes2[0])).getClips()[0].getId();
    // Move take 2's clip 2000 samples later on its own lane: its comp range goes with it.
    rig.ed->moveClip (c2, 22000);
    rig.ed->setCompFade (vox, 1, 0);
    rig.ed->setCompFade (vox, 2, 0);
    rig.ed->setCompFade (vox, 3, 0);
    replay();
    auto take2MovedAt = [&] (int t) { return noise (100000 + 15000 + (t - 22000), 0) * g; };
    expect (std::abs (rig.left[26000] - take2MovedAt (26000)) < 1e-6f, "the moved clip plays at its new place");
    expect (std::abs (rig.left[21000]) < 1e-9f, "where it was is now silent (its comp range moved with it)");
    // Clip gain on a take lane's clip is heard.
    rig.ed->setClipGain (c2, -6.0);
    replay();
    const float g6 = juce::Decibels::decibelsToGain (-6.0f);
    expect (std::abs (rig.left[26000] - take2MovedAt (26000) * g6) < 1e-6f, "clip gain on a take clip");
    // Moving take 1's clip onto another lane: the parts heard from take 1 now come from that lane.
    const auto c1 = Take (song.findById (takes1[0])).getClips()[0].getId();
    const auto t3 = rig.ed->addTake (vox);
    rig.ed->moveClip (c1, 10000, t3);
    for (int i = 1; i < (int) song.findTrack (vox).getComp().size(); ++i) rig.ed->setCompFade (vox, i, 0);
    replay();
    expect (std::abs (rig.left[15000] - take1At (15000)) < 1e-6f && std::abs (rig.left[40000] - take1At (40000)) < 1e-6f,
            "take 1's audio still plays after moving lanes");
    expect (Take (song.findById (takes1[0])).getClips().empty() && Take (song.findById (t3)).getClips().size() == 1,
            "the clip sits on the new lane");
    juce::ignoreUnused (takes1);
}

void testLoop()
{
    section ("Transport: loop wraps sample-exact inside a block");
    Rig rig ("loop");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 200000, 0);
    const auto trk = rig.ed->addTrack (TrackType::audio, "T");
    rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
    rig.ed->setLoop (960, 960 * 3, true); // beat 2 to beat 4
    rig.rebuild();
    const auto map = rig.doc->getSong().getTempoMap();
    const auto ls = map.ticksToSamples (960), le = map.ticksToSamples (2880);
    rig.engine.play();
    rig.run ((int) ((le + (le - ls) * 2) / block) + 2);
    bool ok = true;
    for (juce::int64 t = 0; t < le; ++t) ok = ok && rig.left[(size_t) t] == noise (t, 0);
    const auto len = le - ls;
    for (juce::int64 t = le; t < le + 2 * len; ++t) ok = ok && rig.left[(size_t) t] == noise (ls + (t - le) % len, 0);
    expect (ok, "plays to the loop end, then the loop range again, sample for sample (loop " + juce::String (ls) + "-" + juce::String (le) + ")");
    expect (rig.engine.core().stats.underrunEvents.load() == 0, "the disk reader followed the loop (no under-runs)");

    section ("Transport: locate and stop");
    rig.engine.stop();
    rig.run (1);
    expect (! rig.engine.isPlaying(), "stopped");
    rig.engine.locate (123456);
    rig.run (1);
    expect (rig.engine.getPosition() == 123456, "locate while stopped moves the position");
    rig.ed->setLoop (0, 3840, false);
    rig.rebuild();
    rig.left.clear();
    rig.engine.play();
    rig.run (10);
    expect (rig.left[0] == noise (123456, 0), "play after a locate starts at the new spot with audio ready");
}

void testDelayCompensation()
{
    section ("Delay compensation: 857-sample insert vs an inverted dry copy cancels (Spec 3 null test)");
    Rig rig ("pdc");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 48000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "Delayed");
    const auto b = rig.ed->addTrack (TrackType::audio, "Inverted");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.ed->addAudioClip (rig.laneOf (b), audio, 0, LockMode::time);
    rig.ed->setInsert (a, 0, "test.delay:857");
    rig.ed->setInsert (b, 0, "test.gain:-1");
    rig.rebuild();
    rig.engine.play();
    rig.run (300);
    expect (rig.engine.getMixLatency() == 857, "L_mix = 857");
    expect (maxAbs (rig.left) == 0.0f && maxAbs (rig.right) == 0.0f, "the sum is digital silence");

    section ("Delay compensation through a bus");
    Rig r2 ("pdcbus");
    const auto audio2 = r2.addNoiseFile ("a.wav", 2, 48000, 0);
    const auto bus = r2.ed->addTrack (TrackType::bus, "Drums bus");
    const auto x = r2.ed->addTrack (TrackType::audio, "Via bus");
    const auto y = r2.ed->addTrack (TrackType::audio, "Direct");
    r2.ed->addAudioClip (r2.laneOf (x), audio2, 0, LockMode::time);
    r2.ed->addAudioClip (r2.laneOf (y), audio2, 0, LockMode::time);
    r2.ed->setOutput (x, bus);
    r2.ed->setInsert (bus, 0, "test.delay:300");
    r2.ed->setInsert (y, 0, "test.gain:-1");
    r2.rebuild();
    r2.engine.play();
    r2.run (300);
    expect (r2.engine.getMixLatency() == 300, "L_mix = 300 via the bus");
    expect (maxAbs (r2.left) == 0.0f, "bus path and direct path line up");

    section ("Bypass keeps latency (Spec 10)");
    r2.ed->setInsertBypass (bus, 0, true);
    r2.left.clear();
    r2.run (100);
    expect (maxAbs (r2.left) == 0.0f, "a bypassed delay insert still delays, so the null holds");
}

void testParametersWithoutRebuild()
{
    section ("Fader, pan, mute and solo move without a rebuild (Spec 3)");
    Rig rig ("params");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 96000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    const auto b = rig.ed->addTrack (TrackType::audio, "B");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.rebuild();
    rig.engine.play();
    rig.run (20);
    const auto built = rig.engine.graphBuilder().graphsBuilt();
    rig.ed->setFader (a, -6.0);
    rig.run (3);
    const float g = juce::Decibels::decibelsToGain (-6.0f);
    const size_t t = rig.left.size() - 10;
    expect (std::abs (rig.left[t] - noise ((juce::int64) t, 0) * g) < 1e-6f, "fader -6 dB applied within a block");
    rig.ed->setMute (a, true);
    rig.run (3);
    expect (rig.left.back() == 0.0f, "mute");
    rig.ed->setMute (a, false);
    rig.ed->setSolo (b, true);
    rig.run (3);
    expect (rig.left.back() == 0.0f, "soloing another track silences this one");
    rig.ed->setSolo (b, false);
    rig.ed->setSolo (a, true);
    rig.run (3);
    expect (rig.left.back() != 0.0f, "soloed track plays through the mix bus and master (solo-safe)");
    rig.engine.service();
    expect (rig.engine.graphBuilder().graphsBuilt() == built, "no graph was rebuilt for any of these");
    const auto m = rig.engine.readMeter (a);
    expect (m.left > 0.0f && rig.engine.readMeter (a).left == 0.0f, "meters read and reset");
}

void testGraphSwap()
{
    section ("Graph swap during playback: unrelated edits are seamless, clip edits crossfade (Spec 3)");
    Rig rig ("swap");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 96000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    const auto clip = rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.rebuild();
    rig.engine.play();
    rt::resetCounters();
    for (int k = 0; k < 20; ++k)
    {
        rig.run (5);
        const auto extra = rig.ed->addTrack (TrackType::audio, "Extra " + juce::String (k));
        rig.engine.rebuildNow();
        rig.run (5);
        rig.ed->deleteTrack (extra);
        rig.engine.rebuildNow();
    }
    bool same = true;
    for (size_t t = 0; t < rig.left.size(); ++t) same = same && rig.left[t] == noise ((juce::int64) t, 0);
    expect (same, "40 swaps while playing: output identical to the file, sample for sample");
    expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread across swaps");

    const size_t before = rig.left.size();
    rig.ed->setClipGain (clip, -6.0);
    rig.engine.rebuildNow();
    rig.run (10);
    const float g = juce::Decibels::decibelsToGain (-6.0f);
    bool between = true;
    for (size_t t = before; t < before + 240; ++t)
    {
        const float x = noise ((juce::int64) t, 0);
        between = between && std::abs (rig.left[t]) <= std::abs (x) + 1e-6f && std::abs (rig.left[t]) >= std::abs (x * g) - 1e-6f;
    }
    expect (between, "a clip-gain change crossfades from the old audio to the new over 5 ms");
    expect (std::abs (rig.left[before + 300] - noise ((juce::int64) before + 300, 0) * g) < 1e-6f, "then plays the new gain");

    section ("Deleting a track while playing fades it out, then it leaves the graph");
    const size_t at = rig.left.size();
    rig.ed->deleteTrack (a);
    rig.engine.rebuildNow();
    rig.run (4);
    expect (std::abs (rig.left[at]) > 0.0f && rig.left[at + 400] == 0.0f, "faded out within 5 ms instead of cutting");
    const int liveBefore = TrackState::live.load();
    rig.engine.rebuildNow(); // what service() does once the fade is done
    rig.run (2);
    rig.engine.core().collectGarbage();
    rig.engine.rebuildNow();
    rig.engine.core().collectGarbage();
    expect (TrackState::live.load() < liveBefore, "its state is freed once it has faded out");
}

void testUnderrun()
{
    section ("Disk under-run: silence and a counter, never a wait (Spec 3)");
    Rig rig ("underrun");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 480000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.rebuild();
    rig.engine.play();
    // Run 3 s without servicing the disk (the ring holds 2 s).
    for (int b = 0; b < 1200; ++b)
        rig.engine.core().process (rig.in.getArrayOfReadPointers(), 2, rig.out.getArrayOfWritePointers(), 2, block);
    expect (rig.engine.core().stats.underrunEvents.load() > 0, "under-runs counted");
    rig.run (40);
    const auto pos = rig.engine.getPosition();
    expect (rig.out.getSample (0, block - 1) == noise (pos - 1, 0), "recovers at the current position once the disk catches up");
}

void testPatterns()
{
    section ("Pattern clips: notes reach the instrument on the exact sample (Spec 6)");
    Rig rig ("patterns");
    const auto kit = rig.ed->addTrack (TrackType::instrument, "Kit");
    const auto kick = rig.ed->addRow (kit, "Kick", RowKind::hit, "A1", 60);
    const auto bass = rig.ed->addRow (kit, "808", RowKind::note, "A7", 36);
    const auto pat = rig.ed->addPattern (kit, "Beat");
    rig.ed->setPatternBars (pat, 1);
    rig.ed->setStep (pat, kick, 0, true);
    rig.ed->setStep (pat, kick, 4, true, 90);
    rig.ed->addNote (pat, bass, 480, 240, 100, 41);
    rig.ed->addPatternClip (rig.laneOf (kit), pat, 3840);           // bar 2
    rig.ed->addPatternClip (rig.laneOf (kit), pat, 3840 * 3);       // bar 4
    rig.rebuild();
    auto* log = dynamic_cast<MidiLog*> (made[rig.doc->getSong().findTrack (kit).getInstrument().getId()]);
    expect (log != nullptr, "the instrument came from the factory");
    if (log == nullptr) return;
    const auto map = rig.doc->getSong().getTempoMap();
    rig.engine.play();
    rig.run ((int) (map.ticksToSamples (3840 * 5) / block) + 1);
    std::vector<MidiLog::Event> ons;
    for (auto& e : log->events) if (e.on) ons.push_back (e);
    expect (ons.size() == 6, "3 notes x 2 clips = 6 note-ons (got " + juce::String ((int) ons.size()) + ")");
    if (ons.size() == 6)
    {
        expect (ons[0].time == map.ticksToSamples (3840) && ons[0].note == 36 && ons[0].channel == 1, "kick on pad A1 = note 36, channel 1, at bar 2");
        expect (ons[1].time == map.ticksToSamples (3840 + 480) && ons[1].note == 41 && ons[1].channel == 2, "808 note row: note 41 on the chromatic channel 2");
        expect (ons[2].time == map.ticksToSamples (3840 + 960) && ons[2].velocity == 90, "step 5 at tick 960 with its velocity");
        expect (ons[3].time == map.ticksToSamples (3840 * 3), "second clip at bar 4");
    }
    int offs = 0;
    for (auto& e : log->events) if (! e.on) ++offs;
    expect (offs == 6, "every note is released");

    section ("A VST3 instrument gets note rows on channel 1 (most synths listen only there)");
    {
        Rig vr ("vst3channel");
        const auto synth = vr.ed->addTrack (TrackType::instrument, "Synth");
        vr.ed->setInstrument (synth, { "0C0FFEE0", "Test Synth", "Example Audio", "1.0" });
        const auto keys = vr.ed->addRow (synth, "Keys", RowKind::note, "A7", 60);
        const auto vp = vr.ed->addPattern (synth, "Chords");
        vr.ed->addNote (vp, keys, 0, 240, 100, 64);
        vr.ed->addPatternClip (vr.laneOf (synth), vp, 0);
        vr.rebuild();
        auto* vlog = dynamic_cast<MidiLog*> (made[vr.doc->getSong().findTrack (synth).getInstrument().getId()]);
        expect (vlog != nullptr, "the VST3 instrument came from the factory");
        if (vlog != nullptr)
        {
            vr.engine.play();
            vr.run ((int) (vr.doc->getSong().getTempoMap().ticksToSamples (960) / block) + 1);
            bool got = false;
            for (auto& e : vlog->events) if (e.on) got = got || (e.note == 64 && e.channel == 1);
            expect (got, "note 64 reaches the VST3 instrument on channel 1");
        }
    }

    section ("Pattern mode loops the current patterns (Spec 6)");
    Rig pm ("patternmode", true);
    const auto k2 = pm.ed->addTrack (TrackType::instrument, "Kit");
    const auto row = pm.ed->addRow (k2, "Kick", RowKind::hit, "A1", 60);
    const auto p2 = pm.ed->addPattern (k2, "Beat");
    pm.ed->setPatternBars (p2, 1);
    pm.ed->setStep (p2, row, 0, true);
    pm.ed->setStep (p2, row, 8, true);
    pm.rebuild();
    auto* log2 = dynamic_cast<MidiLog*> (made[pm.doc->getSong().findTrack (k2).getInstrument().getId()]);
    const auto bar = pm.doc->getSong().getTempoMap().ticksToSamples (3840);
    pm.engine.play();
    pm.run ((int) (bar * 3 / block));
    int count = 0;
    bool aligned = true;
    for (auto& e : log2->events)
        if (e.on) { ++count; aligned = aligned && (e.time == 0 || e.time == pm.doc->getSong().getTempoMap().ticksToSamples (1920)); }
    expect (count == 6 && aligned, "a one-bar pattern plays 3 times in 3 bars, at the same positions each time");
    expect (pm.engine.getPosition() < bar, "the transport loops the pattern");

    section ("Live MIDI reaches the instrument (Spec 6: a keyboard plays the armed instrument)");
    log2->events.clear();
    pm.engine.sendLiveMidi (k2, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100));
    pm.run (1);
    expect (! log2->events.empty() && log2->events.front().note == 60, "note 60 arrived");

    section ("Auditions play while stopped; muted and soloed grid rows (Spec 6, Spec 13)");
    pm.engine.stop();
    pm.run (2);
    log2->events.clear();
    pm.engine.sendLiveMidi (k2, juce::MidiMessage::noteOn (2, 48, (juce::uint8) 90));
    pm.run (1);
    expect (! log2->events.empty() && log2->events.front().note == 48 && log2->events.front().channel == 2, "a preview note reaches a stopped instrument");

    const auto snare = pm.ed->addRow (k2, "Snare", RowKind::hit, "A2", 60);
    pm.ed->setStep (p2, snare, 4, true);
    auto countOns = [&] (int bars)
    {
        pm.rebuild();
        auto* l = dynamic_cast<MidiLog*> (made[pm.doc->getSong().findTrack (k2).getInstrument().getId()]);
        l->events.clear();
        pm.engine.locate (0);
        pm.engine.play();
        pm.run ((int) (bar * bars / block));
        pm.engine.stop();
        pm.run (2);
        std::map<int, int> perNote;
        for (auto& e : l->events) if (e.on) ++perNote[e.note];
        return perNote;
    };
    auto ons2 = countOns (1);
    expect (ons2[36] == 2 && ons2[37] == 1, "kick twice, snare once in one bar");
    pm.ed->setRowMute (k2, row, true);
    ons2 = countOns (1);
    expect (ons2[36] == 0 && ons2[37] == 1, "a muted row is silent");
    pm.ed->setRowMute (k2, row, false);
    pm.ed->setRowSolo (k2, snare, true);
    ons2 = countOns (1);
    expect (ons2[36] == 0 && ons2[37] == 1, "a soloed row silences the others");

    section ("Rolls: a rolled step plays its repeats, ramps and swing as a block (step-grid rolls)");
    {
        auto doc = createNewSong ({ "Rolls", 48000, false, false });
        SongEditor ed (*doc);
        const auto t = ed.addTrack (TrackType::instrument, "Hats");
        const auto hat = ed.addRow (t, "Hat", RowKind::hit, "A3", 60);
        const auto keys = ed.addRow (t, "808", RowKind::note, "A7", 36);
        const auto p = ed.addPattern (t, "Roll");
        auto song = doc->getSong();
        auto noteAt = [&] (int i) { return NoteData::from (song.findPattern (p).getNotes()[(size_t) i]); };
        ed.setStep (p, hat, 2, true, 100);                            // tick 480, one 1/16 step
        auto d = noteAt (0);
        d.rollTicks = 60; d.rollVelocity = -50;                        // 1/64, fade out to 50 %
        ed.updateNotes (p, { 0 }, { d });
        ed.addNote (p, keys, 960, 480, 120, 36, true);                // 1/8 note, slides
        auto k = noteAt (1);
        k.rollTicks = 160; k.rollPitch = 12;                           // 1/16 T over 480: 3 hits
        ed.updateNotes (p, { 1 }, { k });
        ed.addNote (p, keys, 1920, 240, 100, 41);
        ed.addPatternClip (song.findTrack (t).getLanes().front().getId(), p, 0);
        const auto map = song.getTempoMap();
        auto notesOf = [&]
        {
            auto snap = makeSnapshot (doc->getSong(), juce::File());
            for (auto& ti : snap.tracks) if (ti.id == t) return ti.notes;
            return std::vector<NoteEvent> {};
        };
        auto n = notesOf();
        std::vector<NoteEvent> hats, bass;
        for (auto& e : n) (e.channel == 1 ? hats : bass).push_back (e);
        expect (hats.size() == 4, "a 1/64 roll on a 1/16 step plays 4 hits (got " + juce::String ((int) hats.size()) + ")");
        if (hats.size() == 4)
        {
            expect (hats[0].time == map.ticksToSamples (480) && hats[3].time == map.ticksToSamples (480 + 180), "hits every 60 ticks");
            expect (hats[0].velocity == 100 && hats[3].velocity == 50 && hats[1].velocity < hats[0].velocity, "velocity fades out to 50 %");
            expect (hats[0].length == map.ticksToSamples (540) - map.ticksToSamples (480), "each hit lasts one roll step");
        }
        expect (bass.size() == 4, "3 rolled 808 hits + the next note");
        if (bass.size() == 4)
        {
            expect (bass[0].note == 36 && bass[1].note == 42 && bass[2].note == 48, "pitch ramps to +12 over the roll");
            expect (bass[0].time + bass[0].length <= bass[1].time && bass[1].time + bass[1].length <= bass[2].time, "inner hits do not slide");
            expect (bass[2].time + bass[2].length > bass[3].time, "only the last hit slides into the next note");
        }
        ed.setPatternSwing (p, 100.0);
        auto sw = notesOf();
        juce::int64 first = -1, last = -1;
        for (auto& e : sw) if (e.channel == 1) { if (first < 0) first = e.time; last = e.time; }
        // Step 2 is even: no swing. Move the roll to step 3 (odd) and it moves as a block.
        auto h = noteAt (0);
        h.tick = 720;
        ed.updateNotes (p, { 0 }, { h });
        sw = notesOf();
        std::vector<juce::int64> times;
        for (auto& e : sw) if (e.channel == 1) times.push_back (e.time);
        expect (first == map.ticksToSamples (480) && times.size() == 4 && times[0] == map.ticksToSamples (720 + 80)
                    && times[3] == map.ticksToSamples (720 + 80 + 180), "swing moves every hit of a roll together");

        section ("Muted notes (format 10): kept in the pattern, never played");
        const auto before = notesOf().size();
        auto m = noteAt (2);
        m.muted = true;
        ed.updateNotes (p, { 2 }, { m });
        auto mutedOut = notesOf();
        bool has41 = false;
        for (auto& e : mutedOut) has41 = has41 || e.note == 41;
        expect (mutedOut.size() == before - 1 && ! has41, "the muted note is left out of playback");
        auto rolled = noteAt (0);
        rolled.muted = true;
        ed.updateNotes (p, { 0 }, { rolled });
        int hatHits = 0;
        for (auto& e : notesOf()) if (e.channel == 1) ++hatHits;
        expect (hatHits == 0 && song.findPattern (p).getNotes().size() == 3, "a muted roll plays none of its hits; the notes stay");
    }
}

// ---- Recording ---------------------------------------------------------------------------------
struct RecordRig : Rig
{
    explicit RecordRig (const juce::String& name) : Rig (name)
    {
        vox = ed->addVocalBooth ("Vox", "in1", false, false);
        engine.rebuildNow();
        engine.setDeviceLatencies (100, 50);
        engine.setLoopbackCorrection (-3);
        engine.setPrerollBars (0.0);                 // tests that are about the roll set their own
        engine.onPassFinished = [this] (const PassResult& p, const CommitResult& c) { lastPass = p; lastCommit = c; ++passes; };
        liveInput = true;
    }

    std::vector<Take> takes() { return doc->getSong().findTrack (vox).getTakes(); }

    /** Input sample (channel 0) that was fed at absolute input frame f. */
    static float inputAt (juce::int64 f) { return noise (f, 7); }

    float fileSample (const Take& t, juce::int64 offsetInTake)
    {
        auto af = doc->getSong().findAudioFile (t.getAudioId());
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (folder->resolve (af.getFile())));
        if (r == nullptr) return -99.0f;
        juce::AudioBuffer<float> b (1, 1);
        r->read (&b, 0, 1, t.getOffset() + offsetInTake, true, false);
        return b.getSample (0, 0);
    }

    juce::String vox;
    std::optional<PassResult> lastPass;
    CommitResult lastCommit;
    int passes = 0;
};

void testRecordFromHere()
{
    section ("Recording from a stop: one take, placed by the shift (Spec 4)");
    RecordRig rig ("rec");
    rig.run (200);                                   // capture history fills while stopped
    expect (rig.engine.placementShift() == 147, "shift = L_mix 0 + out 50 + in 100 + L_cal -3 = 147");
    const auto startFrame = rig.inputFrame;          // the first block after record() is this input frame
    rt::resetCounters();
    expect (rig.engine.record().wasOk(), "record() starts");
    rig.run (400);
    expect (rig.engine.isRecording() && rig.engine.isPunchedIn(), "recording and punched in");
    rig.engine.stop();
    rig.run (5);
    expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread while recording");
    expect (rig.passes == 1, "the pass finished and was committed");
    auto takes = rig.takes();
    expect (takes.size() == 1, "one take");
    if (takes.size() != 1) return;
    const auto& t = takes.front();
    const int pre = 2 * 48000 > 200 * block ? 200 * block : 2 * 48000;
    expect (t.getStart() == 0, "take starts at the record position");
    expect (t.getOffset() == pre + 147, "file offset = 2 s handle (or what history had) + shift (" + juce::String (t.getOffset()) + ")");
    expect (t.getLength() == 400 * block - 147, "length = recorded frames minus the shift");
    expect (rig.fileSample (t, 0) == RecordRig::inputAt (startFrame + 147), "the take's first sample is the input from 147 frames after the transport started");
    expect (rig.fileSample (t, -pre - 147 + 10) == RecordRig::inputAt (startFrame - pre + 10), "the handle before the press holds the earlier input");
    const auto comp = rig.doc->getSong().findTrack (rig.vox).getComp();
    expect (comp.size() == 1 && comp[0].take == t.getId() && comp[0].start == 0, "the new take wins its range in the comp");
    expect (rig.doc->getUndoManager().getUndoDescription() == "Record", "one undo step named Record");

    section ("The recorded take plays back");
    rig.ed->setArmed (rig.vox, false);
    rig.rebuild();
    rig.engine.locate (0);
    rig.liveInput = false;
    rig.run (2, false); // stopped: the streams cue to the new position
    rig.left.clear();
    rig.engine.play();
    rig.run (100);
    const float g = std::cos (juce::MathConstants<float>::pi * 0.25f);
    expect (std::abs (rig.left[1000] - RecordRig::inputAt (startFrame + 147 + 1000) * g) < 1e-6f, "timeline 1000 plays what was sung at 1000");
}

void testQuickPunch()
{
    section ("QuickPunch: play with a track armed, punch in and out twice (Spec 4, R2)");
    RecordRig rig ("punch");
    rig.engine.play();
    rig.run (100);
    expect (rig.engine.isRecording() && ! rig.engine.isPunchedIn(), "the pass file runs from playback start, not punched in");
    rig.engine.record();      rig.run (100);   // in at 100 blocks
    rig.engine.record();      rig.run (50);    // out at 200
    rig.engine.record();      rig.run (80);    // in at 250
    rig.engine.record();      rig.run (20);    // out at 330
    rig.engine.stop();
    rig.run (3);
    auto takes = rig.takes();
    expect (takes.size() == 2, "two punches = two takes");
    if (takes.size() == 2)
    {
        expect (takes[0].getStart() == 100 * block && takes[0].getLength() == 100 * block, "first punch range");
        expect (takes[1].getStart() == 250 * block && takes[1].getLength() == 80 * block, "second punch range");
        expect (takes[0].getAudioId() == takes[1].getAudioId() && takes[0].getPassId() == takes[1].getPassId(), "one file, one pass");
        expect (takes[1].getOffset() == 250 * block + 147, "offset into the pass file + shift");
    }

    section ("Playing with a track armed but never punching keeps nothing (Spec 4)");
    const auto poolBefore = rig.doc->getSong().getAudioFiles().size();
    const auto filesBefore = rig.folder->getSubfolder ("Audio").getNumberOfChildFiles (juce::File::findFiles);
    rig.engine.locate (0);
    rig.engine.play();
    rig.run (50);
    rig.engine.stop();
    rig.run (3);
    expect (rig.lastPass.has_value() && rig.lastPass->deleted, "the pass reports its files deleted");
    expect (rig.doc->getSong().getAudioFiles().size() == poolBefore, "nothing added to the pool");
    expect (rig.folder->getSubfolder ("Audio").getNumberOfChildFiles (juce::File::findFiles) == filesBefore, "no file left behind");
}

void testSelectionRecord()
{
    section ("Selection record: pre-roll, the range, post-roll, stop (Spec 4)");
    RecordRig rig ("selection");
    rig.engine.setPrerollBars (1.0);
    const auto bar = rig.doc->getSong().getTempoMap().ticksToSamples (3840);
    const juce::int64 s = bar + 1000, e = s + 48000;
    expect (rig.engine.record (Engine::RecordRange { s, e }).wasOk(), "record with a selection");
    rig.run (1);
    rig.runUntilStopped (5000);
    rig.run (3);
    expect (! rig.engine.isPlaying(), "stopped by itself after the post-roll");
    expect (rig.engine.getPosition() == e + bar, "stopped exactly one bar after the range");
    auto takes = rig.takes();
    expect (takes.size() == 1, "one take");
    if (takes.size() == 1)
    {
        expect (takes[0].getStart() == s && takes[0].getLength() == e - s, "take covers exactly the selection");
        expect (takes[0].getOffset() == (s - 1000) + 147, "offset = frames since the pre-roll started + shift");
    }
}

void testRollFromPlayhead()
{
    section ("Pre-roll from the playhead: the song starts early, the take starts at the playhead");
    RecordRig rig ("roll-playhead");
    const auto bar = rig.doc->getSong().getTempoMap().ticksToSamples (3840);
    const auto at = 3 * bar;
    rig.engine.setPrerollBars (2.0);
    rig.engine.setPostrollBars (1.0);
    rig.engine.locate (at);
    rig.run (2);
    expect (rig.engine.record().wasOk(), "record with nothing selected");
    rig.run (1);
    expect (rig.engine.getPosition() == at - 2 * bar + block, "playback starts 2 bars before the playhead");
    expect (rig.engine.isRecording() && ! rig.engine.isPunchedIn(), "the file is written, the take has not started");
    rig.run ((int) (2 * bar / block) + 2);
    expect (rig.engine.isPunchedIn(), "punched in once the playhead's place is reached");
    rig.run (200);
    expect (rig.engine.isPlaying(), "no end was given, so it records until stop");
    rig.engine.stop();
    rig.run (3);
    auto takes = rig.takes();
    expect (takes.size() == 1 && takes[0].getStart() == at, "one take, from exactly the playhead's place");
    if (takes.size() == 1) expect (takes[0].getOffset() == 2 * bar + 147, "the pre-roll is kept as a handle");

    section ("Pre-roll with no room before bar 1: the missing bars are counted in");
    RecordRig r2 ("roll-bar1");
    r2.engine.setPrerollBars (2.0);
    r2.left.clear();
    expect (r2.engine.record().wasOk(), "record at the very start");
    r2.run ((int) (bar / block));
    expect (r2.engine.getPosition() == 0 && r2.engine.isPlaying() && ! r2.engine.isPunchedIn(), "the position holds at bar 1 while the clicks play");
    float loudest = 0.0f;
    for (auto v : r2.left) loudest = juce::jmax (loudest, std::abs (v));
    expect (loudest > 0.05f, "the clicks are heard with the metronome off");
    r2.run ((int) (bar / block) + 100);
    expect (r2.engine.isPunchedIn() && r2.engine.getPosition() > 0, "then it records from bar 1");
    r2.engine.stop();
    r2.run (3);
    takes = r2.takes();
    expect (takes.size() == 1 && takes[0].getStart() == 0 && takes[0].getOffset() == 147, "the take starts at bar 1, in time");

    section ("Selection over the loop range: the loop does not swallow the punch-out or the post-roll");
    RecordRig r3 ("roll-loop");
    r3.ed->setLoop (3840, 2 * 3840, true);
    r3.rebuild();
    r3.engine.setPrerollBars (1.0);
    r3.engine.setPostrollBars (1.0);
    expect (r3.engine.record (Engine::RecordRange { bar, 2 * bar }).wasOk(), "record the looped bar");
    r3.run (1);
    r3.runUntilStopped ((int) (4 * bar / block));
    r3.run (3);
    expect (! r3.engine.isPlaying() && r3.engine.getPosition() == 3 * bar, "stops one bar after the selection");
    takes = r3.takes();
    expect (takes.size() == 1 && takes[0].getStart() == bar && takes[0].getLength() == bar, "one take over the selection");
    juce::Thread::sleep (30);
    r3.run (3);
    expect (r3.engine.currentSnapshot()->loopEnabled, "the loop is back after the pass");
}

void testLoopRecord()
{
    section ("Loop record: one file, one take per cycle, the last full cycle wins (Spec 4)");
    RecordRig rig ("looprec");
    rig.ed->setLoop (0, 3840, true);
    rig.rebuild();
    rig.engine.setPrerollBars (0.0);
    rig.engine.setLoopRecord (true);
    const auto bar = rig.doc->getSong().getTempoMap().ticksToSamples (3840);
    rig.engine.record();
    rig.run ((int) (bar * 3 / block) + (int) (bar / 2 / block));
    rig.engine.stop();
    rig.run (3);
    auto takes = rig.takes();
    expect (takes.size() == 4, "3 full cycles + 1 partial = 4 takes (got " + juce::String ((int) takes.size()) + ")");
    if (takes.size() != 4) return;
    std::set<juce::String> files;
    for (auto& t : takes) files.insert (t.getAudioId());
    expect (files.size() == 1, "all from one continuous file");
    juce::String lastFull;
    juce::int64 maxOffset = -1;
    for (auto& t : takes)
        if (t.getLength() == bar - 0 && t.getOffset() > maxOffset) { maxOffset = t.getOffset(); lastFull = t.getId(); }
    const auto comp = rig.doc->getSong().findTrack (rig.vox).getComp();
    expect (! comp.empty() && comp[0].take == lastFull, "the comp plays the last full cycle, not the partial one");
    expect (maxOffset == 2 * bar + 147, "third cycle starts two bars into the file (+ shift)");
}

void testDiscard()
{
    section ("Ctrl+Period discards the pass: kept as unused audio, undoable (Spec 8)");
    RecordRig rig ("discard");
    rig.engine.record();
    rig.run (100);
    rig.engine.discardPass();
    rig.run (3);
    expect (rig.takes().empty(), "no takes");
    expect (rig.lastPass.has_value() && rig.lastPass->discarded && ! rig.lastPass->deleted, "pass discarded, file kept");
    expect (rig.doc->getSong().getAudioFiles().size() == 1, "the file is in the pool (unused audio)");
    rig.doc->undoLast();
    expect (rig.doc->getSong().getAudioFiles().empty(), "undo removes it from the pool");
}

void testMonitoring()
{
    section ("Monitoring an armed track (Spec 4 table, monitor Auto)");
    RecordRig rig ("monitor");
    rig.run (10);
    const float g = std::cos (juce::MathConstants<float>::pi * 0.25f);
    const auto f = rig.inputFrame - block;
    expect (std::abs (rig.left.back() - RecordRig::inputAt (f + block - 1) * g) < 1e-6f, "stopped: hears the live input, no delay");
    rig.engine.play();
    rig.run (10);
    expect (rig.left.back() == 0.0f, "playing, not punched in: hears the track's clips (none here), not the input");
    rig.engine.record();
    rig.run (3);
    expect (rig.left.back() != 0.0f, "punched in: hears the input again");
    rig.engine.stop();
    rig.run (2);

    section ("Monitor path skips inserts above 64 samples (Spec 3)");
    RecordRig r2 ("monitor2");
    r2.ed->setInsert (r2.vox, 1, "test.delay:857");
    r2.rebuild();
    r2.run (10);
    const auto f2 = r2.inputFrame - 1;
    expect (std::abs (r2.left.back() - RecordRig::inputAt (f2) * g) < 1e-6f, "the live input skips the 857-sample insert");
    expect (std::abs (r2.engine.liveLatencyMs() - 150.0 / 48.0) < 1e-9, "live latency readout = driver in + out");
}

void testNoOutput()
{
    section ("Mixer: a track with no output is heard only through its sends");
    Rig rig ("no-output");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 96000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    const auto bus = rig.ed->addTrack (TrackType::bus, "Vox bus");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    expect (rig.ed->setOutput (a, {}).wasOk(), "output taken off");
    auto loudest = [&]
    {
        rig.rebuild();
        rig.engine.play();
        const auto from = rig.left.size();
        rig.run (20);
        float peak = 0.0f;
        for (size_t i = from; i < rig.left.size(); ++i) peak = juce::jmax (peak, std::abs (rig.left[i]), std::abs (rig.right[i]));
        rig.engine.stop();
        rig.run (4);
        return peak;
    };
    expect (juce::exactlyEqual (loudest(), 0.0f), "no output, no sends: silent (it must not fall through to Out 1-2)");
    const auto send = rig.ed->addSend (a, bus, false);
    rig.ed->setSendLevel (a, send, 0.0);
    expect (loudest() > 0.05f, "a send still carries it");
}

void testMixerTaps()
{
    section ("Mixer: RMS meters, the master tap, sidechain into a track (Spec 10)");
    Rig rig ("mixer");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 96000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    const auto b = rig.ed->addTrack (TrackType::audio, "B");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.ed->setInsert (b, 0, "test.side");
    expect (rig.ed->addSend (a, b, true).isNotEmpty(), "a sidechain-only send to a track (not a bus)");
    rig.rebuild();
    std::vector<float> l (100000), r (100000);
    rig.engine.readMasterTap (l.data(), r.data(), (int) l.size());   // drop what the rebuild left
    rig.engine.play();
    rig.run (20);
    const auto m = rig.engine.readMeter (a);
    expect (m.rmsLeft > 0.05f && m.rmsLeft < m.left, "RMS is read and sits under the peak");
    const int got = rig.engine.readMasterTap (l.data(), r.data(), (int) l.size());
    expect (got == 20 * block, "the master tap has every frame played (" + juce::String (got) + ")");
    const size_t last = rig.left.size() - 1;
    expect (got > 0 && l[(size_t) got - 1] == rig.left[last] && r[(size_t) got - 1] == rig.right[last], "the tap is what left the master");
    expect (rig.engine.readMasterTap (l.data(), r.data(), 10) == 0, "and is empty once read");
    auto* side = dynamic_cast<SideProc*> (made[rig.doc->getSong().findTrack (b).getStrip().getInsertInSlot (0).getId()]);
    expect (side != nullptr && side->heard > 0.1f, "the plug-in on B hears A in its sidechain");
    expect (rig.engine.readMeter (b).left == 0.0f, "but B itself stays silent (sidechain is not heard)");
    expect (rig.engine.findProcessor (rig.doc->getSong().findTrack (b).getStrip().getInsertInSlot (0).getId()).get() == side,
            "findProcessor gives the mixer the insert's processor");
    rig.engine.stop();
    rig.run (2);

    section ("Mixer: the live switch on armed tracks (Spec 10, VStrip while monitoring)");
    RecordRig rr ("live");
    rr.ed->setInsert (rr.vox, 0, "test.live");   // replaces the booth's VStrip
    rr.rebuild();
    auto* live = dynamic_cast<LiveProc*> (made[rr.doc->getSong().findTrack (rr.vox).getStrip().getInsertInSlot (0).getId()]);
    expect (live != nullptr && live->live.load(), "an armed track's insert is told it is live");
    expect (live != nullptr && live->latencySamples() == 0, "so it reports 0 samples and the monitor path keeps it");
    rr.ed->setArmed (rr.vox, false);
    rr.rebuild();
    expect (live != nullptr && ! live->live.load() && live->latencySamples() == 72, "disarmed: back to normal");
}

void testMetronome()
{
    section ("Metronome: clicks on the beats as heard (Spec 8)");
    Rig rig ("click");
    rig.engine.setMetronome (true);
    rig.engine.play();
    rig.run (200);
    const double spb = 60.0 * sr / 140.0;
    const auto beat1 = (size_t) std::llround (spb);
    expect (rig.left[1] != 0.0f && rig.left[beat1 + 1] != 0.0f, "clicks at beat 1 and beat 2");
    expect (rig.left[beat1 - 10] == 0.0f, "silence between clicks");
    expect (std::abs (rig.left[1]) > std::abs (rig.left[beat1 + 1]) * 0.5f, "an accent exists on the bar");
}

void testClipGainAndFx()
{
    section ("Clip gain line (Spec 17): by file sample, on top of the clip gain");
    {
        Rig rig ("gainline");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 20000, 0);
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        const auto clip = rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
        rig.ed->setClipBounds (clip, 1000, 15000, 2000); // the line is in file samples: 2000 plays at 1000
        rig.ed->setClipGainLine (clip, juce::JSON::parse ("[[2000, 0], [12000, -12]]"));
        rig.ed->setClipGain (clip, -6.0);
        rig.rebuild();
        rt::resetCounters();
        rig.engine.play();
        rig.run (150);
        expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread");
        auto want = [] (int fileFrame, double lineDb) { return noise (fileFrame, 0) * (float) juce::Decibels::decibelsToGain (-6.0 + lineDb); };
        expect (std::abs (rig.left[1000] - want (2000, 0.0)) < 1e-6f, "line start: clip gain only");
        expect (std::abs (rig.left[6000] - want (7000, -6.0)) < 1e-6f, "half way along the line: -6 dB more");
        expect (std::abs (rig.left[14000] - want (15000, -12.0)) < 1e-6f, "after the last point: its level");
    }

    section ("Clip FX on an audio clip: read ahead by the chain's latency, no delay compensation");
    {
        Rig rig ("clipfx");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 24000, 0);
        const auto a = rig.ed->addTrack (TrackType::audio, "With clip FX");
        const auto b = rig.ed->addTrack (TrackType::audio, "Inverted");
        const auto clipA = rig.ed->addAudioClip (rig.laneOf (a), audio, 4000, LockMode::time);
        rig.ed->addAudioClip (rig.laneOf (b), audio, 4000, LockMode::time);
        rig.ed->setInsert (clipA, 0, "test.delay:700");
        rig.ed->setInsert (clipA, 1, "test.gain:0.5");
        rig.ed->setInsert (b, 0, "test.gain:-0.5");
        rig.rebuild();
        const auto snap = rig.engine.currentSnapshot();
        const auto& ta = snap->tracks[(size_t) snap->indexOf (a)];
        expect (ta.regions.empty() && ta.clipFx.size() == 1 && ta.clipFx[0].inserts.size() == 2, "the clip plays through its own chain");
        rt::resetCounters();
        rig.engine.play();
        rig.run (250);
        expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread");
        expect (rig.engine.getMixLatency() == 0, "clip FX add nothing to the mix latency");
        expect (maxAbs (rig.left) < 1e-6f && maxAbs (rig.right) < 1e-6f, "the clip is not shifted: it nulls against a plain copy");
        expect (rig.engine.core().stats.underrunEvents.load() == 0, "no disk under-runs");
    }

    section ("Clip FX tails ring past the clip end; Cut tail stops them there");
    {
        Rig rig ("clipfxtail");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 10000, 0);
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        const auto clip = rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
        rig.ed->setInsert (clip, 0, "test.echo:2000");
        rig.rebuild();
        rig.engine.play();
        rig.run (120);
        expect (std::abs (rig.left[11000] - noise (9000, 0)) < 1e-6f, "the echo keeps sounding after the clip ends");
        expect (maxAbs (rig.left, 12100) == 0.0f, "then the chain goes quiet");
        rig.ed->setCutTail (clip, true);
        rig.engine.stop();
        rig.run (1, false);
        rig.engine.locate (0);
        rig.rebuild();
        rig.left.clear();
        rig.engine.play();
        rig.run (120);
        expect (maxAbs (rig.left, 10000) == 0.0f && std::abs (rig.left[9999] - noise (7999, 0)) < 1e-6f,
                "Cut tail at clip end: silence from the clip's last sample on");
    }

    section ("Comp FX range (Spec 17): the comp's audio inside the range goes through the range's chain");
    {
        Rig rig ("compfx");
        const auto vox = rig.ed->addVocalBooth ("Vox", "in1", false, false);
        rig.ed->setArmed (vox, false);
        const auto f1 = rig.addNoiseFile ("t1.wav", 1, 60000, 0);
        auto af1 = rig.doc->getSong().findAudioFile (f1);
        rig.ed->recordPass (vox, { af1.getFile(), af1.getHash(), 1, 60000 }, { { 10000, 5000, 40000 } }, rig.ed->allocatePass());
        const auto range = rig.ed->addFxRange (vox, 20000, 10000);
        rig.ed->setInsert (range, 0, "test.gain:0");
        rig.ed->setCutTail (range, true);
        rig.rebuild();
        rig.engine.play();
        rig.run (450);
        const float g = std::cos (juce::MathConstants<float>::pi * 0.25f);
        auto takeAt = [&] (int t) { return noise (5000 + (t - 10000), 0) * g; };
        expect (rig.left[19999] == takeAt (19999) && rig.left[30000] == takeAt (30000), "outside the range: untouched, sample for sample");
        expect (maxAbs (rig.left, 20000, 30000) == 0.0f, "inside the range: through its chain (here a mute)");
        // A different take swiped in keeps the FX: they belong to the timeline.
        expect (rig.engine.currentSnapshot()->tracks[(size_t) rig.engine.currentSnapshot()->indexOf (vox)].clipFx.size() == 1,
                "one chain for the range");
    }
}

void testAutomation()
{
    using namespace autom;
    const double tps = 140.0 * 960.0 / 60.0 / sr;   // ticks per sample at the rig's tempo
    auto tickAt = [&] (double sample) { return std::round (sample * tps); };

    section ("Automation (Spec 18): a fader lane plays, ramped every 32 samples");
    {
        Rig rig ("autofader");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 60000, 0);
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
        rig.ed->setFader (trk, -12.0); // the lane wins over the fader
        const auto lane = rig.ed->addAutoLane (trk, ParamId::fader, {},
                                               { { 0, 0.0 }, { tickAt (24000), 0.0 }, { tickAt (24000) + 1, silenceDb } });
        rig.rebuild();
        expect (rig.engine.currentSnapshot()->tracks[(size_t) rig.engine.currentSnapshot()->indexOf (trk)].automation.size() == 1,
                "the lane is in the snapshot");
        rt::resetCounters();
        rig.engine.play();
        rig.run (400);
        expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread");
        expect (rig.left[10000] == noise (10000, 0) && rig.right[20000] == noise (20000, 1), "0 dB on the lane: the clip sample for sample");
        expect (maxAbs (rig.left, 24200, 59000) == 0.0f, "-inf after the drop");
        expect (std::abs (rig.left[24010]) < std::abs (noise (24010, 0)) + 1.0e-6f, "the drop is ramped, not stepped");

        // A held control plays instead of the lane, then glides back.
        rig.engine.stop();
        rig.run (1, false);
        rig.engine.locate (0);
        rig.left.clear(); rig.right.clear();
        rig.engine.setAutomationOverride (lane, true, -6.0f);
        rig.engine.play();
        rig.run (100);
        const float half = juce::Decibels::decibelsToGain (-6.0f);
        // Level against the source over a stretch (the noise is steady, so positions need not line up).
        auto level = [&] (int from, int to)
        {
            double a = 0, b = 0;
            for (int i = from; i < to; ++i) { a += (double) rig.left[(size_t) i] * rig.left[(size_t) i]; b += (double) noise (i, 0) * noise (i, 0); }
            return std::sqrt (a / b);
        };
        expect (std::abs (level (2000, 12000) - half) < 0.02, "a held fader plays its own value (" + juce::String (level (2000, 12000)) + ")");
        rig.engine.setAutomationOverride (lane, false, -6.0f, 4800);
        rig.run (100);
        const int releaseAt = 100 * block;
        const double mid = level (releaseAt + 2000, releaseAt + 2800);
        expect (mid > half + 0.1 && mid < 0.95, "half way through the glide back: between the two (" + juce::String (mid) + ")");
        expect (std::abs (level (releaseAt + 5500, releaseAt + 10000) - 1.0) < 0.02, "after the glide: the lane again");

        rig.ed->setAutomationSuspended (true);
        rig.engine.stop();
        rig.run (1, false);
        rig.engine.locate (0);
        rig.rebuild();
        rig.left.clear();
        rig.engine.play();
        rig.run (450);
        expect (std::abs (rig.left[30000] - noise (30000, 0) * juce::Decibels::decibelsToGain (-12.0f)) < 1.0e-6f,
                "Suspend: the fader's own -12 dB plays everywhere");
    }

    section ("Automation: mute steps, a send rides, an insert parameter every 32 samples");
    {
        Rig rig ("autoparams");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 60000, 0);
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
        rig.ed->addAutoLane (trk, ParamId::mute, {}, { { 0, 0.0, 0.0, Shape::hold }, { tickAt (20000), 1.0, 0.0, Shape::hold } });
        rig.rebuild();
        rig.engine.play();
        rig.run (300);
        expect (rig.left[19000] == noise (19000, 0) && maxAbs (rig.left, 20100, 30000) == 0.0f, "mute lane: on, then muted (stepped)");
    }
    {
        Rig rig ("autoinsert");
        const auto audio = rig.addNoiseFile ("a.wav", 2, 60000, 0);
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        rig.ed->addAudioClip (rig.laneOf (trk), audio, 0, LockMode::time);
        const auto ins = rig.ed->setInsert (trk, 0, "test.auto");
        rig.ed->addAutoLane (trk, "amount", ins, { { 0, 10.0 }, { tickAt (48000), 0.0 } });
        rig.rebuild();
        auto* p = dynamic_cast<AutoProc*> (made[ins]);
        expect (p != nullptr, "the test processor is in place");
        if (p == nullptr) return;
        p->sets = p->calls = 0;
        rig.engine.play();
        rig.run (400);
        expect (p->calls == 400 * (block / 32) && p->sets == p->calls, "built-ins get their values every 32 samples, processed piece by piece");
        expect (std::abs (p->amount - 0.0) < 0.05, "the value follows the ramp to its end (" + juce::String (p->amount) + ")");
        expect (std::abs (rig.left[24000] - noise (24000, 0) * 0.5f) < 0.01f, "half way down the ramp: half the level");
    }
    {
        // The song saves only changed parameters, so undoing the first change takes it out of the map.
        Rig rig ("undoparam");
        const auto trk = rig.ed->addTrack (TrackType::audio, "T");
        const auto ins = rig.ed->setInsert (trk, 0, "test.auto");
        rig.rebuild();
        auto* p = dynamic_cast<AutoProc*> (made[ins]);
        if (p == nullptr) { expect (false, "the test processor is in place"); return; }
        // (setInsertParam only takes Campus's own effects, so the test writes the map itself.)
        auto* map = new juce::DynamicObject();
        map->setProperty ("amount", 4.0);
        rig.doc->getUndoManager().beginNewTransaction();
        rig.doc->getSong().findById (ins).setProperty (P::params, juce::var (map), &rig.doc->getUndoManager());
        rig.rebuild();
        expect (p->amount == 4.0, "a parameter change reaches the processor");
        rig.doc->getUndoManager().undo();
        rig.rebuild();
        expect (p->amount == 10.0, "undoing it puts the default back");
        rig.doc->getUndoManager().redo();
        rig.rebuild();
        expect (p->amount == 4.0, "redo sets it again");
    }
}

void testCountIn()
{
    section ("Count-in: one bar of click, the position holding still (Spec 16)");
    Rig rig ("countin");
    rig.engine.setMetronome (false);
    const double spb = 60.0 * sr / 140.0;
    const auto bar = (juce::int64) std::llround (spb * 4.0);
    rig.engine.playWithCountIn (bar);
    rig.run (20);
    expect (rig.engine.getPosition() == 0 && rig.engine.core().getCountInLeft() > 0, "the position holds during the count-in");
    expect (rig.left[1] != 0.0f, "the count-in clicks even with the metronome off");
    rig.run ((int) (bar / block) + 40);
    expect (rig.engine.core().getCountInLeft() == 0 && rig.engine.getPosition() > 0, "then the transport moves");
    rig.engine.stop();
    rig.run (4);
    rig.engine.playWithCountIn (bar);
    rig.run (4);
    rig.engine.stop();
    rig.run (4);
    expect (rig.engine.core().getCountInLeft() == 0, "stop ends a count-in");
}

void testThreaded()
{
    section ("With real threads: disk reader, batched rebuilds on the builder thread, take writer");
    RecordRig rig ("threads");
    const auto audio = rig.addNoiseFile ("a.wav", 2, 480000, 0);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    rig.ed->addAudioClip (rig.laneOf (a), audio, 0, LockMode::time);
    rig.ed->setArmed (rig.vox, false);
    rig.rebuild();
    rig.engine.startThreads();
    rig.threaded = true;
    rig.liveInput = false;
    rig.engine.play();
    rig.run (100);
    // An edit while playing: batched (20 ms), built on the builder thread, swapped in by the audio thread.
    const auto swapsBefore = rig.engine.core().stats.graphSwaps.load();
    rig.ed->addTrack (TrackType::audio, "Extra");
    rig.run (100);
    expect (rig.engine.core().stats.graphSwaps.load() > swapsBefore, "the edit was rebuilt and swapped in");
    bool same = true;
    for (size_t t = 0; t < rig.left.size(); ++t) same = same && rig.left[t] == noise ((juce::int64) t, 0);
    expect (same, "output is the file, sample for sample, across the swap");

    rig.engine.stop();
    rig.run (2);
    rig.ed->setArmed (rig.vox, true);
    rig.run (20); // the arm change rebuilds through the builder thread
    rig.liveInput = true;
    rig.engine.record();
    rig.run (150);
    rig.engine.stop();
    for (int i = 0; i < 100 && rig.passes == 0; ++i)
        rig.run (1);
    expect (rig.passes == 1 && rig.takes().size() == 1, "the take writer thread finished the pass and it became a take");
    rig.engine.stopThreads();
}

void testClosing()
{
    section ("Closing the engine while its threads run: the take writer stops before the capture buffer goes");
    {
        Engine e { testFactory };
        e.prepare (sr, block, 2, 2);
        e.startThreads();
        expect (e.core().recorder().writerRunning(), "startThreads starts the take writer");
        e.stopThreads();
        expect (! e.core().recorder().writerRunning(), "stopThreads stops the take writer too");
    }
    // The writer wakes every 20 ms and services the capture buffer, so closing at many different
    // moments is what catches a writer that outlives it (this crashed on Windows now and then).
    for (int i = 0; i < 200; ++i)
    {
        Engine e { testFactory };
        e.prepare (sr, block, 2, 2);
        e.startThreads();
        const auto until = juce::Time::getMillisecondCounterHiRes() + 1.0 + (i % 40) * 0.5;
        while (juce::Time::getMillisecondCounterHiRes() < until)
            juce::Thread::yield();
    }
    expect (true, "200 engines closed at different moments");
}

void testSnapshotRouting()
{
    section ("Snapshot: routing, sends and solo-safe buses (Spec 10)");
    Rig rig ("snap");
    const auto fx = rig.ed->addTrack (TrackType::bus, "Reverb", BusKind::fx);
    const auto a = rig.ed->addTrack (TrackType::audio, "A");
    rig.rebuild();
    const auto snap = rig.engine.currentSnapshot();
    const auto& ta = snap->tracks[(size_t) snap->indexOf (a)];
    expect (ta.output.track == snap->indexOf (rig.doc->getSong().getMixBus().getId()), "a new track feeds the mix bus");
    expect (! ta.sends.empty() && ta.sends[0].target == snap->indexOf (fx) && ta.sends[0].level == 0.0f, "and has a send to each FX bus (at -inf)");
    const auto& master = snap->tracks[(size_t) snap->indexOf (rig.doc->getSong().getMaster().getId())];
    expect (master.output.firstChannel == 0 && master.output.numChannels == 2 && master.soloSafe, "master to Out 1+2, solo-safe");
}

void testKitChannels()
{
    section ("Kit sounds on their own mixer channels (format 9): voices, notes, live keys");
    Rig rig ("kitchannels", true);
    auto& ed = *rig.ed;
    const auto kit = ed.addTrack (TrackType::instrument, "Drums");
    const auto kick = ed.addRow (kit, "Kick", RowKind::hit, "A1", 60);
    const auto snare = ed.addRow (kit, "Snare", RowKind::hit, "A2", 60);
    const auto keys = ed.addRow (kit, "Keys", RowKind::note, "A5", 60);
    auto pad = [] (const char* file) { auto* o = new juce::DynamicObject(); o->setProperty ("file", file); return juce::var (o); };
    ed.setInstrumentPad (kit, "A1", pad ("starter:kick.wav"));
    ed.setInstrumentPad (kit, "A2", pad ("starter:snare.wav"));
    const auto p = ed.addPattern (kit, "Beat");
    ed.setStep (p, kick, 0, true);
    ed.setStep (p, kick, 8, true);
    ed.setStep (p, snare, 4, true);
    ed.setStep (p, keys, 2, true);
    const int split = ed.splitKitToChannels (kit);
    // Keys has its own channel too; leave Snare on the kit to check both paths.
    ed.setRowOutput (kit, snare, {});
    expect (split == 3, "three rows, three channels");
    rig.rebuild();

    const auto snap = rig.engine.currentSnapshot();
    const auto song = rig.doc->getSong();
    const auto kickBus = song.findTrack (kit).getRows()[0].getOutput();
    const int ki = snap->indexOf (kit), vi = snap->indexOf (kit + "/" + kick), keysVi = snap->indexOf (kit + "/" + keys);
    expect (ki >= 0 && vi > ki && keysVi > ki && snap->indexOf (kit + "/" + snare) < 0, "a voice per routed row, after the song's tracks");
    if (ki < 0 || vi < 0 || keysVi < 0) return;
    const auto& kt = snap->tracks[(size_t) ki];
    const auto& v = snap->tracks[(size_t) vi];
    expect (v.isVoice() && v.voiceOf == ki && v.output.track == snap->indexOf (kickBus), "the kick's voice feeds the kick's bus");
    expect (std::all_of (kt.notes.begin(), kt.notes.end(), [] (auto& n) { return n.channel == 1 && n.note == 37; }) && ! kt.notes.empty(),
            "the kit keeps only the snare's notes");
    expect (v.notes.size() == 2 && std::all_of (v.notes.begin(), v.notes.end(), [] (auto& n) { return n.note == 36; }), "the voice plays the kick's two hits");
    const auto& kv = snap->tracks[(size_t) keysVi];
    expect (kv.notes.size() == 1 && kv.notes[0].channel >= 2, "the chromatic row's voice takes its channel");
    const auto pads = v.instrument->extra.getProperty ("pads", {});
    expect (pads.hasProperty ("A1") && ! pads.hasProperty ("A2") && v.instrument->id == kt.instrument->id + "/" + kick,
            "the voice's own Talent Show has only the kick's pad");

    auto* kitLog = dynamic_cast<MidiLog*> (made[kt.instrument->id]);
    auto* kickLog = dynamic_cast<MidiLog*> (made[v.instrument->id]);
    expect (kitLog != nullptr && kickLog != nullptr, "each has its own processor");
    if (kitLog == nullptr || kickLog == nullptr) return;
    const auto bar = song.getTempoMap().ticksToSamples (3840);
    kitLog->events.clear(); kickLog->events.clear();
    rig.engine.play();
    rig.run ((int) (bar / block) - 1);
    rig.engine.stop();
    rig.run (2);
    auto ons = [] (MidiLog* l, int note) { int c = 0; for (auto& e : l->events) if (e.on && e.note == note) ++c; return c; };
    expect (ons (kickLog, 36) == 2 && ons (kitLog, 36) == 0 && ons (kitLog, 37) == 1, "kick plays on its channel, snare on the kit");

    kitLog->events.clear(); kickLog->events.clear();
    rig.engine.sendLiveMidi (kit, juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100));
    rig.engine.sendLiveMidi (kit, juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100));
    rig.run (1);
    expect (ons (kickLog, 36) == 1 && ons (kitLog, 36) == 0 && ons (kitLog, 37) == 1, "a live kick key plays on the kick's channel");

    ed.clearRowOutputs (kit);
    rig.rebuild();
    expect (rig.engine.currentSnapshot()->indexOf (kit + "/" + kick) < 0, "sent back: no voices");
}
} // namespace

// ---- Capture buffer (Spec 19) ------------------------------------------------------------------
float readWavSample (const juce::File& f, juce::int64 at, int channel = 0)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return -99.0f;
    juce::AudioBuffer<float> b ((int) r->numChannels, 1);
    r->read (&b, 0, 1, at, true, true);
    return b.getSample (juce::jmin (channel, b.getNumChannels() - 1), 0);
}

void testCaptureBuffer()
{
    section ("Capture buffer: rolling files on disk (Spec 19)");
    auto dir = scratch ("capture-buffer");
    {
        CaptureBuffer cb;
        cb.prepare (1000.0, 2);
        cb.setStorage (dir, 0.01);                       // 600 frames
        cb.setChannels (1);                              // In 1 only
        expect (cb.capacityFrames() == 600 && cb.isOn(), "0.01 min at 1 kHz keeps 600 frames");
        std::vector<float> a (50), b (50);
        bool noAlloc = true;
        for (int f = 0; f < 1000; f += 50)
        {
            for (int i = 0; i < 50; ++i) { a[(size_t) i] = (float) (f + i) / 2000.0f; b[(size_t) i] = 0.25f; }
            const float* ch[2] { a.data(), b.data() };
            const bool playing = f >= 200;
            rt::resetCounters();
            {
                rt::AudioThreadScope scope;
                cb.push (ch, 2, 50, playing ? 5000 + (f - 200) : 0, playing);
            }
            noAlloc = noAlloc && rt::allocationsOnAudioThread() == 0;
            if (f % 200 == 0) cb.service();
        }
        cb.flush();
        expect (noAlloc, "push never allocates (audio thread)");
        expect (cb.end() == 1000, "1000 frames written");
        expect (cb.firstKept (1) == 400, "the oldest 400 have been written over (" + juce::String (cb.firstKept (1)) + ")");
        expect (cb.firstKept (2) == cb.end(), "In 2 is not armed, so nothing of it is kept");
        expect (dir.getChildFile ("In 1.f32").existsAsFile() && ! dir.getChildFile ("In 2.f32").exists(), "one rolling file, for the armed input only");
        auto wav = dir.getChildFile ("x.wav");
        expect (cb.extract (0, 1, 400, 1000, wav).wasOk(), "extract the whole buffer");
        bool same = true;
        for (int i : { 0, 1, 199, 200, 201, 599 })
            same = same && readWavSample (wav, i) == (float) (400 + i) / 2000.0f;
        expect (same, "the extract reads round the wrap, sample for sample");
        expect (cb.extract (0, 1, 300, 1000, dir.getChildFile ("y.wav")).failed(), "asking for frames written over fails");
        expect (cb.extract (1, 1, 500, 600, dir.getChildFile ("z.wav")).failed(), "asking for an unarmed input fails");
        const auto segs = cb.segments();
        expect (segs.size() == 1 && segs[0].playing && segs[0].frame == 200 && segs[0].timeline == 5000,
                "the stopped stretch fell out of the buffer; play started at frame 200 = timeline 5000");

        cb.setChannels (0);
        cb.service();
        expect (! dir.getChildFile ("In 1.f32").exists(), "disarming deletes the input's rolling file");
    }

    section ("Capture buffer: the last phrase (silence over the gap ends it)");
    {
        CaptureBuffer cb;
        cb.prepare (1000.0, 1);
        cb.setStorage (dir, 0.1);                        // 6000 frames
        cb.setChannels (1);
        auto feed = [&] (int frames, float v)
        {
            std::vector<float> x ((size_t) frames, v);
            const float* ch[1] { x.data() };
            cb.push (ch, 1, frames, 0, false);
            cb.service();
        };
        feed (500, 0.0f); feed (300, 0.5f); feed (2500, 0.0f); feed (400, -0.5f); feed (300, 0.0f);
        juce::int64 from = 0, to = 0;
        expect (cb.lastPhrase (1, 0.01f, 2000, 100, from, to) && from == 3280 && to == 3800,
                "2.5 s of silence before it: the phrase is frames 3300-3699, plus edges (" + juce::String (from) + "-" + juce::String (to) + ")");
        expect (cb.lastPhrase (1, 0.01f, 3000, 100, from, to) && from == 480,
                "with a 3 s gap the earlier sound joins the phrase");
        CaptureBuffer quiet;
        quiet.prepare (1000.0, 1);
        quiet.setStorage (dir.getChildFile ("quiet"), 0.1);
        quiet.setChannels (1);
        std::vector<float> z (500, 0.0f);
        const float* ch[1] { z.data() };
        quiet.push (ch, 1, 500, 0, false);
        expect (! quiet.lastPhrase (1, 0.01f, 2000, 100, from, to), "silence only: nothing to capture");
    }
}

void testCapture()
{
    section ("Capture while playing: everything since play started becomes a take (Spec 19)");
    RecordRig rig ("capture");
    rig.run (300);                                   // stopped, armed: the buffer fills
    expect (rig.engine.isCaptureOn(), "the Capture on light is lit while a track is armed");
    const auto playFrame = rig.inputFrame;
    rig.engine.locate (48000);
    rig.engine.play();
    rig.run (500);
    Engine::CaptureResult cr;
    auto r = rig.engine.capture (rig.songDir.getChildFile ("Captures"), cr);
    expect (r.wasOk() && cr.toTimeline, "Capture works while playing: " + r.getErrorMessage());
    auto takes = rig.takes();
    expect (takes.size() == 1, "one take on the armed track");
    if (takes.size() == 1)
    {
        const auto& t = takes.front();
        const auto handle = t.getOffset() - 147;   // up to 2 s; here only what the buffer had before play
        expect (t.getStart() == 48000, "placed where play started (" + juce::String (t.getStart()) + ")");
        expect (handle >= 298 * block && handle <= 300 * block, "offset = handle (what was kept before play, at most 2 s) + the shift (" + juce::String (t.getOffset()) + ")");
        expect (t.getLength() == 500 * block - 147, "length = played frames minus the shift");
        expect (rig.fileSample (t, 0) == RecordRig::inputAt (playFrame + 147), "the first sample is what was sung 147 frames after play started");
        expect (rig.fileSample (t, -handle - 147 + 5) == RecordRig::inputAt (playFrame - handle + 5), "the handle holds the input from before play");
        auto af = rig.doc->getSong().findAudioFile (t.getAudioId());
        expect (af.getFile().endsWith ("Vox C1.wav"), "the file is Audio/Vox C1.wav (" + af.getFile() + ")");
        expect (t.getPassId().isNotEmpty(), "a captured take is a pass of its own");
        const auto comp = rig.doc->getSong().findTrack (rig.vox).getComp();
        expect (comp.size() == 1 && comp[0].take == t.getId(), "it wins its range in the comp");
        expect (rig.doc->getUndoManager().getUndoDescription() == "Capture", "one undo step named Capture");
    }
    expect (rig.engine.isPlaying(), "the transport keeps playing");

    section ("Capture while recording does nothing");
    rig.engine.record();
    rig.run (10);
    Engine::CaptureResult cr2;
    expect (rig.engine.capture ({}, cr2).failed() && rig.takes().size() == 1, "punched in: refused");
    rig.engine.stop();
    rig.run (5);

    section ("Capture while stopped: the last phrase goes to the Captures folder");
    RecordRig quiet ("capture-stopped");
    quiet.liveInput = false;
    quiet.run (1200);                                // 3.2 s of silence
    const auto soundFrom = quiet.inputFrame;
    quiet.liveInput = true;
    quiet.run (400);                                 // sound
    quiet.liveInput = false;
    quiet.run (200);                                 // then a little silence
    Engine::CaptureResult cr3;
    auto dir = quiet.songDir.getParentDirectory().getChildFile ("Captures");
    auto r3 = quiet.engine.capture (dir, cr3);
    expect (r3.wasOk() && ! cr3.toTimeline && cr3.files.size() == 1, "one file for the one armed track: " + r3.getErrorMessage());
    expect (quiet.takes().empty(), "nothing lands on the timeline");
    if (cr3.files.size() == 1)
    {
        const auto lead = (juce::int64) (0.25 * 48000) / 5;
        expect (cr3.files[0].getFileName().startsWith ("Vox capture "), "named after the track (" + cr3.files[0].getFileName() + ")");
        expect (readWavSample (cr3.files[0], lead) == RecordRig::inputAt (soundFrom), "it starts at the sound (after a short lead-in)");
        expect (std::abs (cr3.seconds - (400 * block + lead + 0.25 * 48000) / 48000.0) < 0.01, "about the sound's length plus edges (" + juce::String (cr3.seconds) + " s)");
    }

    section ("Capture off, or nothing armed");
    quiet.engine.setCaptureSettings (false, 5.0);
    Engine::CaptureResult cr4;
    expect (quiet.engine.capture (dir, cr4).failed() && ! quiet.engine.isCaptureOn(), "off in Preferences: refused, light off");
    quiet.engine.setCaptureSettings (true, 5.0);
    quiet.ed->setArmed (quiet.vox, false);
    quiet.rebuild();
    expect (quiet.engine.capture (dir, cr4).failed() && ! quiet.engine.isCaptureOn(), "nothing armed: refused, light off");
    quiet.engine.detach();
    expect (! quiet.songDir.getChildFile ("Cache").getChildFile ("Capture").getChildFile ("In 1.f32").exists(), "closing the song deletes the rolling files");
}


void testPreview()
{
    section ("Preview bus: after the master, at its own level, loops wait for the bar (Spec 20)");
    Rig rig ("preview");
    auto sound = std::make_shared<juce::AudioBuffer<float>> (1, 1000);
    for (int i = 0; i < 1000; ++i) sound->setSample (0, i, 1.0f);
    rig.engine.preview (sound, 0.5f);
    rig.run (10);
    expect (std::abs (rig.left[5] - 0.5f) < 1.0e-6f && std::abs (rig.right[5] - 0.5f) < 1.0e-6f, "mono sound plays on both sides at -6 dB while stopped");
    expect (rig.left[1100] == 0.0f, "and stops when it ends");
    expect (! rig.engine.isPreviewing(), "isPreviewing goes false at the end");

    rig.left.clear(); rig.right.clear();
    rig.engine.preview (sound, 0.5f);
    rig.run (2);
    rig.engine.stopPreview();
    rig.run (2);
    expect (rig.left[block * 2 + 70] == 0.0f, "stop fades out within 64 samples");
    rig.engine.service();

    rig.left.clear(); rig.right.clear();
    rig.engine.play();
    rig.run (4);
    const auto at = rig.engine.getPosition() + 300;
    rig.engine.preview (sound, 0.5f, at);
    const auto before = (juce::int64) rig.left.size();
    const auto posBefore = rig.engine.getPosition();
    rig.run (10);
    const auto first = (size_t) (before + (at - posBefore));
    expect (rig.left[first - 1] == 0.0f && std::abs (rig.left[first] - 0.5f) < 1.0e-6f, "a loop starts on the sample asked for while playing");
}

int main (int argc, char** argv)
{
    juce::ignoreUnused (argc, argv);
    std::setvbuf (stdout, nullptr, _IONBF, 0);   // a crash must not swallow the name of the test it was in
    juce::ScopedJuceInitialiser_GUI init;
    testHelpers();
    testTimeAndBeatLockedClips();
    testOverlapCrossfade();
    testCompPlayback();
    testLoop();
    testDelayCompensation();
    testParametersWithoutRebuild();
    testGraphSwap();
    testUnderrun();
    testPatterns();
    testRecordFromHere();
    testQuickPunch();
    testSelectionRecord();
    testRollFromPlayhead();
    testLoopRecord();
    testDiscard();
    testMonitoring();
    testMixerTaps();
    testNoOutput();
    testMetronome();
    testAutomation();
    testCountIn();
    testClipGainAndFx();
    testSnapshotRouting();
    testKitChannels();
    testCaptureBuffer();
    testCapture();
    testPreview();
    testThreaded();
    testClosing();
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
