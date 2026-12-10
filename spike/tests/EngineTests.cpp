// LKA Campus engine spike: headless engine tests. AGPLv3.
// These run without an audio device by calling EngineCore::process() directly,
// so they pass in CI and on any PC. The hardware checks live in the app.
#include "Analysis.h"
#include "RtCheck.h"
#include "Scene.h"
#include <cstdio>

using namespace campus;

namespace
{
int failures = 0;

void expect (bool ok, const juce::String& what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

constexpr double sr = 48000.0;
constexpr int block = 128;

struct Rig
{
    Rig()
    {
        formats.registerBasicFormats();
        engine.prepare (sr, block);
        in.setSize (2, block);
        out.setSize (2, block);
        in.clear();
    }

    /** Runs n blocks; the disk is serviced between blocks, as its thread would. */
    void run (int blocks, std::function<void (int)> beforeBlock = {})
    {
        for (int b = 0; b < blocks; ++b)
        {
            if (beforeBlock) beforeBlock (b);
            disk.serviceAllNow();
            engine.process (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, block);
            scene.tick();
        }
    }

    juce::AudioFormatManager formats;
    EngineCore engine;
    DiskStreamer disk;
    GraphBuilder builder { engine, disk };
    Scene scene { engine, builder, disk, formats };
    juce::AudioBuffer<float> in, out;
};

juce::File tempDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-engine-tests");
    d.createDirectory();
    return d;
}

juce::File writeNoiseClip (const juce::String& name, double seconds)
{
    auto f = tempDir().getChildFile (name);
    WavFileWriter w;
    w.open (f, sr, 2, WavFileWriter::Format::float32);
    juce::AudioBuffer<float> b (2, 4096);
    int64_t done = 0;
    const auto total = (int64_t) (seconds * sr);
    while (done < total)
    {
        const int n = (int) juce::jmin<int64_t> (4096, total - done);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                b.setSample (c, i, 0.25f * NoiseSource::valueAt (done + i, c));
        w.write (b.getArrayOfReadPointers(), n);
        done += n;
    }
    w.close();
    return f;
}

//==============================================================================
void testRingAndDelay()
{
    std::puts ("Ring buffer and delay line");
    AudioRing ring;
    ring.allocate (1, 100);
    std::vector<float> a (70), b (70);
    for (int i = 0; i < 70; ++i) a[(size_t) i] = (float) i;
    const float* src = a.data();
    float* dst = b.data();
    bool ok = ring.write (&src, 1, 70) == 70 && ring.read (&dst, 1, 50) == 50 && ring.write (&src, 1, 70) == 70;
    ok = ok && ring.available() == 90 && ring.write (&src, 1, 70) < 70;
    expect (ok, "ring wraps and refuses to overfill");

    DelayLine d;
    d.allocate (1, 857);
    std::vector<float> x (2000, 0.0f);
    x[10] = 1.0f;
    float* px = x.data();
    for (int i = 0; i < 2000; i += 128)
    {
        float* p = px + i;
        d.process (&p, 1, juce::jmin (128, 2000 - i), 857);
    }
    expect (juce::exactlyEqual (x[867], 1.0f) && juce::exactlyEqual (x[10], 0.0f), "delay line moves an impulse by exactly 857 samples");
}

//==============================================================================
void testDelayCompensationNull()
{
    std::puts ("Delay compensation null test (Spec 3 pass table)");
    Rig rig;
    auto clip = writeNoiseClip ("null.wav", 4.0);
    juce::String err;
    rig.scene.addClipTrack (clip, { std::make_shared<PureDelay> (857) }, 1.0f, 0.0f, err);
    rig.scene.addClipTrack (clip, { std::make_shared<FixedGain> (-1.0f) }, 1.0f, 0.0f, err);
    rig.scene.commit();
    expect (err.isEmpty(), "clips open: " + (err.isEmpty() ? juce::String ("ok") : err));

    rig.run (1);
    expect (rig.engine.stats.mixLatency.load() == 857, "L_mix is 857, got " + juce::String (rig.engine.stats.mixLatency.load()));
    rig.scene.playFromStart();
    rig.run (40); // warm-up: delay lines fill, 5 ms fade-in completes
    rig.engine.resetPeak();
    rig.run ((int) (8 * sr / block)); // 8 s, clips loop twice
    const float peak = rig.engine.stats.masterPeak.load();
    const double db = juce::Decibels::gainToDecibels ((double) peak, -200.0);
    expect (db < -90.0, "delayed copy and inverted dry copy cancel: peak " + juce::String (db, 1) + " dBFS");
    expect (rig.engine.stats.underrunEvents.load() == 0, "no disk under-runs");

    // The meter must see a single uncancelled track, or "silence" proves nothing.
    Rig one;
    one.scene.addSourceTrack (std::make_shared<NoiseSource> (0.25f), {}, 1.0f, 0.0f);
    one.scene.commit();
    one.engine.setPlaying (true);
    one.run (40);
    expect (one.engine.stats.masterPeak.load() > 0.1f, "master meter sees a single track");

    // Sanity: without compensation the same pair does not cancel.
    Rig bad;
    bad.scene.addSourceTrack (std::make_shared<NoiseSource> (0.25f), {}, 1.0f, 0.0f);
    bad.scene.addSourceTrack (std::make_shared<NoiseSource> (0.25f), { std::make_shared<FixedGain> (-1.0f), std::make_shared<PureDelay> (1) }, 1.0f, 0.0f);
    bad.scene.commit();
    bad.engine.setPlaying (true);
    bad.run (40);
    bad.engine.resetPeak();
    bad.run (100);
    expect (bad.engine.stats.masterPeak.load() < 1.0e-5f, "compensation also aligns a 1-sample path");
}

//==============================================================================
void testGraphSwap()
{
    std::puts ("Graph swap: add and remove a track 2,000 times during playback");
    Rig rig;
    for (int i = 0; i < 4; ++i)
        rig.scene.addSourceTrack (std::make_shared<NoiseSource> (0.05f), { std::make_shared<EqCompStandIn>() }, 1.0f, 0.0f);
    rig.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
    rig.scene.commit();
    rig.engine.setPlaying (true);
    rig.run (50);

    rt::resetCounters();
    const int baseTracks = TrackState::live.load();
    int extra = -1;
    bool finite = true;
    for (int cycle = 0; cycle < 2000; ++cycle)
    {
        if (extra < 0)
        {
            extra = rig.scene.addSourceTrack (std::make_shared<NoiseSource> (0.05f), { std::make_shared<EqCompStandIn>() }, 1.0f, 0.0f);
            rig.scene.commit();
        }
        else
        {
            rig.scene.removeTrack (extra);
            rig.scene.commit();
            extra = -1;
        }
        rig.run (4);
        for (int i = 0; i < block; ++i)
            finite = finite && std::isfinite (rig.out.getSample (0, i)) && std::isfinite (rig.out.getSample (1, i));
    }
    if (extra >= 0) { rig.scene.removeTrack (extra); rig.scene.commit(); }
    rig.run (10);

    expect (finite, "output stays finite");
    expect (rt::allocationsOnAudioThread() == 0, "no allocations on the audio thread: " + juce::String ((juce::int64) rt::allocationsOnAudioThread()));
    expect (TrackState::live.load() == baseTracks, "track states freed: " + juce::String (TrackState::live.load()) + " live, " + juce::String (baseTracks) + " expected");
    expect (CompiledGraph::live.load() <= 2, "old graphs freed on the message thread: " + juce::String (CompiledGraph::live.load()) + " live");
    expect (rig.engine.stats.retireQueueFull.load() == 0, "retire queue never full");
}

//==============================================================================
void testPlacementWithSimulatedLoopback()
{
    std::puts ("Record placement through a simulated loopback cable (out 2 -> in 2)");
    Rig rig;
    const int cableDelay = 311; // stands in for driver out + in latency
    std::vector<float> cable ((size_t) (cableDelay + block), 0.0f);

    auto burst = ClickSource::makeBurst (sr);
    const int64_t first = (int64_t) sr, every = (int64_t) sr / 2;
    auto clicks = std::make_shared<ClickSource> (burst, first, every, 12, 1, 0.5f);
    rig.scene.addSourceTrack (clicks, {}, 1.0f, 1.0f);
    rig.scene.setMaster ({ std::make_shared<MasterStandIn>() });
    rig.scene.commit();
    rig.run (1);
    const int lMix = rig.engine.stats.mixLatency.load();
    expect (lMix == 857, "L_mix through the Honor Roll stand-in is 857");

    rig.scene.playFromStart();
    auto dir = tempDir().getChildFile ("takes");
    auto r = rig.engine.recorder().startPass (dir, "placement", { 1 }, 0.0);
    expect (r.wasOk(), "pass starts");

    // Delay line standing in for the cable: in 2 = out 2, cableDelay samples later.
    int64_t written = 0;
    std::vector<float> cableLine (8192, 0.0f);
    auto feed = [&] (int)
    {
        for (int i = 0; i < block; ++i)
        {
            const int64_t t = written + i;
            rig.in.setSample (1, i, t >= cableDelay ? cableLine[(size_t) ((t - cableDelay) & 8191)] : 0.0f);
        }
    };
    for (int b = 0; b < (int) (8 * sr / block); ++b)
    {
        feed (b);
        rig.disk.serviceAllNow();
        rig.engine.process (rig.in.getArrayOfReadPointers(), 2, rig.out.getArrayOfWritePointers(), 2, block);
        for (int i = 0; i < block; ++i)
            cableLine[(size_t) ((written + i) & 8191)] = rig.out.getSample (1, i);
        written += block;
        rig.engine.recorder().serviceWriterNow();
    }
    rig.engine.recorder().stopPass();
    rig.run (1);
    rig.engine.recorder().serviceWriterNow();
    auto take = rig.engine.recorder().takeFinished();
    expect (take.has_value() && take->closedCleanly, "take finalised and closed");
    if (! take.has_value()) return;

    std::unique_ptr<juce::AudioFormatReader> reader (rig.formats.createReaderFor (take->files[0]));
    expect (reader != nullptr, "JUCE reads the take file");
    if (reader == nullptr) return;
    juce::AudioBuffer<float> rec (1, (int) reader->lengthInSamples);
    reader->read (&rec, 0, (int) reader->lengthInSamples, 0, true, false);

    int within = 0;
    double worst = 0;
    for (int k = 0; k < clicks->numClicks(); ++k)
    {
        const auto expectedArrival = clicks->clickPosition (k) + lMix + cableDelay; // timeline
        const auto hit = findBurst (rec.getReadPointer (0), rec.getNumSamples(), burst,
                                    expectedArrival - take->timelineStart, every / 3);
        if (! hit.found) continue;
        const double placed = take->timelineStart + hit.position - (lMix + cableDelay);
        const double err = placed - (double) clicks->clickPosition (k);
        worst = juce::jmax (worst, std::abs (err));
        if (std::abs (err) <= 1.0) ++within;
    }
    expect (within == clicks->numClicks(), juce::String (within) + " of " + juce::String (clicks->numClicks())
                                               + " clicks within 1 sample, worst " + juce::String (worst, 2));
}

//==============================================================================
void testCrashSafeHeader()
{
    std::puts ("Take file stays readable mid-pass (crash safety)");
    Rig rig;
    rig.scene.commit();
    rig.engine.setPlaying (true);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < block; ++i)
            rig.in.setSample (c, i, 0.1f);
    rig.run ((int) (3 * sr / block)); // fills the capture history
    auto dir = tempDir().getChildFile ("crash");
    auto r = rig.engine.recorder().startPass (dir, "crash", { 0, 1 }, 2.0);
    expect (r.wasOk(), "pass starts");
    const int blocks = (int) (3 * sr / block);
    for (int b = 0; b < blocks; ++b)
    {
        rig.engine.process (rig.in.getArrayOfReadPointers(), 2, rig.out.getArrayOfWritePointers(), 2, block);
        if (b % 50 == 0) rig.engine.recorder().serviceWriterNow();
    }
    juce::Thread::sleep (1100);
    rig.engine.recorder().serviceWriterNow(); // header update is due now
    const auto captured = rig.engine.recorder().framesCaptured();

    // Without closing: what would another app see if the process died now?
    auto files = dir.findChildFiles (juce::File::findFiles, false, "crash_in*.wav");
    expect (files.size() == 2, "two take files exist");
    for (auto& f : files)
    {
        const auto info = inspectWav (f);
        std::unique_ptr<juce::AudioFormatReader> reader (rig.formats.createReaderFor (f));
        const bool readable = reader != nullptr && reader->lengthInSamples == info.framesInHeader;
        expect (info.parsed && readable, f.getFileName() + " opens mid-pass with " + juce::String (info.framesInHeader) + " frames");
        expect (captured - info.framesInHeader <= (int64_t) sr, "missing at most 1 s: " + juce::String (captured - info.framesInHeader) + " frames");
    }
    rig.engine.recorder().stopPass();
    rig.run (1);
    rig.engine.recorder().serviceWriterNow();
    auto take = rig.engine.recorder().takeFinished();
    expect (take.has_value() && take->prerollFrames == (int64_t) (2 * sr), "2 s pre-roll handle taken from the capture history");
}
}

//==============================================================================
struct SineSource : Source
{
    explicit SineSource (double hz) : freq (hz) {}
    int render (float* const* ch, int numChannels, int n, int64_t pos, bool playing) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = playing ? 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (double) (pos + i) / sr) : 0.0f;
            for (int c = 0; c < numChannels; ++c) ch[c][i] = v;
        }
        return 0;
    }
    double freq;
};

/** Largest sample-to-sample step on the left output over `blocks` blocks. */
float maxStep (Rig& rig, int blocks, std::function<void (int)> each)
{
    float prev = rig.out.getSample (0, block - 1), worst = 0.0f;
    for (int b = 0; b < blocks; ++b)
    {
        each (b);
        rig.disk.serviceAllNow();
        rig.engine.process (rig.in.getArrayOfReadPointers(), 2, rig.out.getArrayOfWritePointers(), 2, block);
        rig.scene.tick();
        for (int i = 0; i < block; ++i)
        {
            const float x = rig.out.getSample (0, i);
            worst = juce::jmax (worst, std::abs (x - prev));
            prev = x;
        }
    }
    return worst;
}

void testSwapContinuity()
{
    std::puts ("Swap continuity: do graph swaps put steps into tracks that keep playing?");
    auto setup = [] (Rig& rig)
    {
        for (double hz : { 110.0, 220.0, 330.0 })
            rig.scene.addSourceTrack (std::make_shared<SineSource> (hz), { std::make_shared<EqCompStandIn>() }, 1.0f, 0.0f);
        rig.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
        rig.scene.commit();
        rig.engine.setPlaying (true);
        rig.run (2000); // let compressors settle
    };
    const int blocks = (int) (20 * sr / block);

    Rig still;
    setup (still);
    const float baseline = maxStep (still, blocks, [] (int) {});

    Rig swapping;
    setup (swapping);
    int extra = -1;
    const int every = (int) (0.5 * sr / block);
    const float withSwaps = maxStep (swapping, blocks, [&] (int b)
    {
        if (b % every != 0) return;
        if (extra < 0) extra = swapping.scene.addSourceTrack (std::make_shared<NoiseSource> (0.5f), { std::make_shared<EqCompStandIn>() }, 0.0f, 0.0f);
        else { swapping.scene.removeTrack (extra); extra = -1; }
        swapping.scene.commit();
    });
    std::printf ("  largest step: %.5f steady, %.5f with a silent track swapped every 0.5 s\n", baseline, withSwaps);
    expect (withSwaps <= baseline * 1.05f + 1.0e-4f, "swapping a silent track adds no step to the tracks that keep playing");
}

//==============================================================================
void testThroughput()
{
    std::puts ("Throughput: 16 tracks of EQ+comp into the bus and master stand-ins (no device)");
    Rig rig;
    for (int i = 0; i < 16; ++i)
        rig.scene.addSourceTrack (std::make_shared<NoiseSource> (0.05f), { std::make_shared<EqCompStandIn>() }, 0.22f, 0.0f);
    rig.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
    rig.scene.commit();
    rig.engine.setPlaying (true);
    rig.run (100);
    const int blocks = (int) (30 * sr / block);
    const auto start = juce::Time::getHighResolutionTicks();
    for (int b = 0; b < blocks; ++b)
        rig.engine.process (rig.in.getArrayOfReadPointers(), 2, rig.out.getArrayOfWritePointers(), 2, block);
    const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
    const double share = seconds / 30.0;
    std::printf ("  30 s of audio in %.2f s: %.1f%% of one core, about %.2f%% per track\n", seconds, 100.0 * share, 100.0 * share / 16.0);
    expect (share < 0.5, "16 tracks use under half of one core on this machine");
}

int main()
{
    {
        // The allocation trap itself must work, or "0 allocations" means nothing.
        rt::resetCounters();
        {
            rt::AudioThreadScope scope;
            static int* volatile sink = nullptr; // volatile so the optimiser keeps the pair
            sink = new int (1);
            delete sink;
        }
        expect (rt::allocationsOnAudioThread() == 2, "audio-thread allocation trap counts new and delete");
        rt::resetCounters();
    }
    testRingAndDelay();
    testDelayCompensationNull();
    testGraphSwap();
    testPlacementWithSimulatedLoopback();
    testCrashSafeHeader();
    testSwapContinuity();
    testThroughput();
    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    tempDir().deleteRecursively();
    return failures == 0 ? 0 : 1;
}
