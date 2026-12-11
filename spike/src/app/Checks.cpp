// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Checks.h"
#include "Analysis.h"
#include "RtCheck.h"
#include "SystemInfo.h"

namespace campus
{
juce::String checkKey (CheckId id)
{
    switch (id)
    {
        case CheckId::delayComp:     return "delayComp";
        case CheckId::placement:     return "placement";
        case CheckId::graphSwap:     return "graphSwap";
        case CheckId::longPlayback:  return "longPlayback";
        case CheckId::longRecording: return "longRecording";
        case CheckId::crashSafety:   return "crashSafety";
    }
    return {};
}

juce::String checkTitle (CheckId id)
{
    switch (id)
    {
        case CheckId::delayComp:     return "Delay compensation";
        case CheckId::placement:     return "Record placement (loopback)";
        case CheckId::graphSwap:     return "Graph swap";
        case CheckId::longPlayback:  return "Long playback";
        case CheckId::longRecording: return "Long recording";
        case CheckId::crashSafety:   return "Crash safety";
    }
    return {};
}

juce::String checkPassRule (CheckId id)
{
    switch (id)
    {
        case CheckId::delayComp:     return "An 857-sample delayed copy and an inverted dry copy cancel to below -90 dBFS";
        case CheckId::placement:     return "Looped-back clicks land within 1 sample of where they were played, after calibration";
        case CheckId::graphSwap:     return "Add/remove a track every 0.5 s for 5 min: no clicks heard, no dropouts, memory flat";
        case CheckId::longPlayback:  return "16 stereo clips through EQ+comp, bus and master chains: 30 min, 0 dropouts, 0 disk under-runs";
        case CheckId::longRecording: return "Same playback while recording In 1 and In 2: 30 min, 0 dropouts, both takes complete";
        case CheckId::crashSafety:   return "Kill the app mid-recording: the take opens in another app, missing at most the last 1 s";
    }
    return {};
}

juce::String statusText (Status s)
{
    switch (s)
    {
        case Status::notRun:            return "Not run";
        case Status::running:           return "Running";
        case Status::passed:            return "PASS";
        case Status::failed:            return "FAIL";
        case Status::needsConfirmation: return "Waiting for your answer";
        case Status::aborted:           return "Stopped";
    }
    return {};
}

static juce::String fmtTime (double seconds)
{
    const int s = (int) seconds;
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

static juce::String fmtMs (double samples, double rate)
{
    return juce::String (samples / rate * 1000.0, 2) + " ms";
}

//==============================================================================
void ResultsStore::load()
{
    drivers.clear();
    const auto root = juce::JSON::parse (file);
    if (auto* d = root.getProperty ("drivers", {}).getDynamicObject())
    {
        for (auto& prop : d->getProperties())
        {
            DriverResults r;
            const auto& v = prop.value;
            r.deviceName = v["deviceName"].toString();
            r.sampleRate = (double) v["sampleRate"];
            r.bufferSize = (int) v["bufferSize"];
            r.inputLatency = (int) v["inputLatency"];
            r.outputLatency = (int) v["outputLatency"];
            r.haveCalibration = (bool) v["haveCalibration"];
            r.calibration = (int) v["calibration"];
            for (int i = 0; i < numChecks; ++i)
            {
                const auto c = v["checks"][juce::Identifier (checkKey ((CheckId) i))];
                if (! c.isObject()) continue;
                CheckResult cr;
                cr.status = (Status) (int) c["status"];
                if (cr.status == Status::running) cr.status = Status::aborted;
                cr.summary = c["summary"].toString();
                cr.fullLength = (bool) c["fullLength"];
                cr.gateSettings = (bool) c["gateSettings"];
                cr.when = c["when"].toString();
                cr.seconds = (double) c["seconds"];
                cr.confirmQuestion = c["confirmQuestion"].toString();
                cr.confirmAnswer = c["confirmAnswer"].toString();
                if (auto* m = c["metrics"].getArray())
                    for (auto& pair : *m)
                        cr.metric (pair[0].toString(), pair[1].toString());
                r.checks[i] = cr;
            }
            drivers[prop.name.toString()] = r;
        }
    }
}

void ResultsStore::save() const
{
    auto* d = new juce::DynamicObject();
    for (auto& [name, r] : drivers)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("deviceName", r.deviceName);
        o->setProperty ("sampleRate", r.sampleRate);
        o->setProperty ("bufferSize", r.bufferSize);
        o->setProperty ("inputLatency", r.inputLatency);
        o->setProperty ("outputLatency", r.outputLatency);
        o->setProperty ("haveCalibration", r.haveCalibration);
        o->setProperty ("calibration", r.calibration);
        auto* checks = new juce::DynamicObject();
        for (auto& [i, c] : r.checks)
        {
            auto* co = new juce::DynamicObject();
            co->setProperty ("status", (int) c.status);
            co->setProperty ("summary", c.summary);
            co->setProperty ("fullLength", c.fullLength);
            co->setProperty ("gateSettings", c.gateSettings);
            co->setProperty ("when", c.when);
            co->setProperty ("seconds", c.seconds);
            co->setProperty ("confirmQuestion", c.confirmQuestion);
            co->setProperty ("confirmAnswer", c.confirmAnswer);
            juce::Array<juce::var> metrics;
            for (auto& [k, v] : c.metrics)
                metrics.add (juce::Array<juce::var> { k, v });
            co->setProperty ("metrics", metrics);
            checks->setProperty (juce::Identifier (checkKey ((CheckId) i)), co);
        }
        o->setProperty ("checks", checks);
        d->setProperty (juce::Identifier (name), o);
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("drivers", d);
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::JSON::toString (juce::var (root)));
}

//==============================================================================
/** Counters at a point in time; a check compares the end against its start. */
struct Counters
{
    int xruns = -1;
    uint64_t late = 0, underrunEvents = 0, underrunFrames = 0, allocations = 0, swaps = 0, frames = 0;
    double wallSeconds = 0;

    static Counters now (AppCore& core)
    {
        Counters c;
        c.xruns = core.device->info().xruns;
        auto& s = core.engine.stats;
        c.late = s.lateCallbacks.load();
        c.underrunEvents = s.underrunEvents.load();
        c.underrunFrames = s.underrunFrames.load();
        c.allocations = rt::allocationsOnAudioThread();
        c.swaps = s.graphSwaps.load();
        c.frames = s.framesProcessed.load();
        c.wallSeconds = juce::Time::getMillisecondCounterHiRes() * 0.001;
        return c;
    }
};

class Check
{
public:
    Check (CheckRunner& r, AppCore& c, CheckId i, bool full)
        : runner (r), core (c), id (i), fullLength (full), result (r.driver().checks[(int) i]) {}
    virtual ~Check() = default;

    virtual void begin() = 0;
    virtual void tick() = 0;
    virtual void stop()
    {
        if (core.engine.recorder().isBusy())
            core.engine.recorder().stopPass();
        core.scene.stop();
        core.scene.clear();
        core.scene.commit();
    }
    virtual bool canKill() const { return false; }

    juce::String progress;
    bool done = false;

protected:
    CheckRunner& runner;
    AppCore& core;

public:
    const CheckId id;

protected:
    // ---- helpers ----
    double now() const { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
    double elapsed() const { return now() - phaseStart; }
    void nextPhase (int p) { phase = p; phaseStart = now(); }

    bool requireDevice (bool needLoopbackChannels)
    {
        dev = core.device->info();
        if (! dev.running)
            return fail ("The audio device is not running. Pick a device on the left first.");
        if (! dev.hasOut1 || ! dev.hasOut2)
            return fail ("Outputs 1 and 2 must both be on.");
        if (needLoopbackChannels && (! dev.hasIn1 || ! dev.hasIn2))
            return fail ("Inputs 1 and 2 must both be on.");
        result.gateSettings = std::abs (dev.sampleRate - 48000.0) < 1 && dev.bufferSize == 128;
        auto& d = runner.driver();
        d.deviceName = dev.deviceName;
        d.sampleRate = dev.sampleRate;
        d.bufferSize = dev.bufferSize;
        d.inputLatency = dev.inputLatency;
        d.outputLatency = dev.outputLatency;
        return true;
    }

    bool fail (const juce::String& why)
    {
        result.status = Status::failed;
        result.summary = why;
        done = true;
        return false;
    }

    void startResult()
    {
        result = {};
        result.status = Status::running;
        result.fullLength = fullLength;
        result.when = juce::Time::getCurrentTime().toString (true, true, false, true);
        startedAt = now();
    }

    void finish (bool passed, const juce::String& summary)
    {
        result.status = passed ? Status::passed : Status::failed;
        result.summary = summary;
        result.seconds = now() - startedAt;
        if (! result.gateSettings)
            result.metric ("Note", "Not at the gate settings (48 kHz, 128 samples); does not count for the gate");
        if (! fullLength)
            result.metric ("Note ", "Quick run; the gate needs the full length");
        done = true;
    }

    void needAnswer (const juce::String& question, const juce::String& autoSummary)
    {
        result.status = Status::needsConfirmation;
        result.summary = autoSummary;
        result.confirmQuestion = question;
        result.seconds = now() - startedAt;
        done = true;
    }

    juce::Array<juce::File> clips()
    {
        return core.media.clipsFor (dev.sampleRate);
    }

    /** 16 (or n) clips, each through the EQ+comp stand-in, into the Assembly and Honor Roll stand-ins. */
    bool buildPlaybackScene (int numClips)
    {
        auto files = clips();
        if (files.size() < numClips)
            return fail ("Test clips for " + juce::String ((int) dev.sampleRate) + " Hz are missing. Press \"Prepare test clips\" first.");
        core.scene.stop();
        core.scene.clear();
        core.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
        for (int i = 0; i < numClips; ++i)
        {
            juce::String err;
            const float pan = juce::jmap ((float) (i % 8), 0.0f, 7.0f, -0.7f, 0.7f);
            if (core.scene.addClipTrack (files[i], { std::make_shared<EqCompStandIn>() }, 0.22f, pan, err) < 0)
                return fail (err);
        }
        commitAndMark();
        return true;
    }

    void commitAndMark()
    {
        swapsAtCommit = core.engine.stats.graphSwaps.load();
        core.scene.commit();
    }

    juce::String graphTimeoutMessage()
    {
        const auto info = core.device->info();
        return "The graph was not built within 10 s. Device "
               + (info.running ? "running (" + info.typeName + ")" : juce::String ("NOT running"))
               + ", graph swaps " + juce::String ((juce::int64) core.engine.stats.graphSwaps.load())
               + ". Did the device type change during the check? Run it again.";
    }

    bool graphLive() const
    {
        return core.engine.stats.graphSwaps.load() > swapsAtCommit && core.builder.idle();
    }

    void countersStart()
    {
        core.engine.stats.firstUnderrunPos.store (-1);
        core.engine.stats.lastUnderrunPos.store (-1);
        core.disk.resetTiming();
        startCounters = Counters::now (core);
        cpuSum = 0; cpuMax = 0; cpuSamples = 0;
        core.engine.resetLoadMax();
    }

    void sampleCpu()
    {
        const auto c = core.device->info().cpu;
        cpuSum += c; cpuMax = juce::jmax (cpuMax, c); ++cpuSamples;
    }

    /** Adds the dropout metrics; returns true when there were none. */
    bool reportDropouts (bool includeUnderruns)
    {
        const auto end = Counters::now (core);
        const int xr = (startCounters.xruns >= 0 && end.xruns >= 0) ? end.xruns - startCounters.xruns : -1;
        const auto late = end.late - startCounters.late;
        const auto under = end.underrunEvents - startCounters.underrunEvents;
        const auto allocs = end.allocations - startCounters.allocations;
        result.metric ("Driver-reported dropouts (xruns)", xr >= 0 ? juce::String (xr) : "driver does not report");
        result.metric ("Late callbacks (took longer than the buffer)", juce::String ((juce::int64) late));
        if (includeUnderruns)
            result.metric ("Disk under-runs", juce::String ((juce::int64) under) + " (" + juce::String ((juce::int64) (end.underrunFrames - startCounters.underrunFrames)) + " frames)");
        result.metric ("Allocations on the audio thread", juce::String ((juce::int64) allocs));
        result.metric ("CPU (device manager) average / max",
                       juce::String (cpuSamples > 0 ? 100.0 * cpuSum / cpuSamples : 0.0, 1) + "% / " + juce::String (100.0 * cpuMax, 1) + "%");
        result.metric ("Worst callback (share of the buffer's time)", juce::String (100.0 * core.engine.stats.loadMax.load(), 1) + "%");

        // Audio the device asked for vs. wall-clock time. A driver that silently skips
        // callbacks shows up here even when it reports no xruns.
        const double wall = end.wallSeconds - startCounters.wallSeconds;
        const double audioSecs = (double) (end.frames - startCounters.frames) / dev.sampleRate;
        const double missing = wall - audioSecs;
        const bool clockOk = missing < 0.1;
        result.metric ("Audio processed vs wall clock", juce::String (audioSecs, 2) + " s of audio in " + juce::String (wall, 2)
                                                         + " s (" + juce::String (missing, 2) + " s missing; limit 0.1 s)");
        if (includeUnderruns && under > 0)
        {
            const auto first = core.engine.stats.firstUnderrunPos.load();
            const auto last = core.engine.stats.lastUnderrunPos.load();
            result.metric ("Under-runs happened between", fmtTime ((double) first / dev.sampleRate) + " and "
                                                          + fmtTime ((double) last / dev.sampleRate) + " into playback");
        }
        if (includeUnderruns)
            result.metric ("Longest disk-reader pass", juce::String (core.disk.longestPassMs(), 1) + " ms (the rings hold 2,000 ms)");
        return xr <= 0 && late == 0 && (! includeUnderruns || under == 0) && allocs == 0 && clockOk;
    }

    bool fullLength;
    CheckResult& result;
    DeviceInfo dev;
    int phase = 0;
    double phaseStart = 0, startedAt = 0;
    uint64_t swapsAtCommit = 0;
    Counters startCounters;
    double cpuSum = 0, cpuMax = 0;
    int cpuSamples = 0;
};

//==============================================================================
class DelayCompCheck : public Check
{
public:
    using Check::Check;

    void begin() override
    {
        startResult();
        if (! requireDevice (false)) return;
        core.scene.stop();
        core.scene.clear();
        auto files = clips();
        if (files.size() > 0)
        {
            juce::String err;
            core.scene.addClipTrack (files[0], { std::make_shared<PureDelay> (857) }, 1.0f, 0.0f, err);
            core.scene.addClipTrack (files[0], { std::make_shared<FixedGain> (-1.0f) }, 1.0f, 0.0f, err);
            if (err.isNotEmpty()) { fail (err); return; }
            source = "clip01.wav streamed twice from disk";
        }
        else
        {
            core.scene.addSourceTrack (std::make_shared<NoiseSource> (0.25f), { std::make_shared<PureDelay> (857) }, 1.0f, 0.0f);
            core.scene.addSourceTrack (std::make_shared<NoiseSource> (0.25f), { std::make_shared<FixedGain> (-1.0f) }, 1.0f, 0.0f);
            source = "generated noise (no test clips yet)";
        }
        commitAndMark();
        nextPhase (0);
    }

    void tick() override
    {
        const double length = fullLength ? 30.0 : 10.0;
        switch (phase)
        {
            case 0:
                progress = "Building the graph";
                if (graphLive()) { core.scene.playFromStart(); nextPhase (1); }
                else if (elapsed() > 10) fail (graphTimeoutMessage());
                break;
            case 1:
                progress = "Warming up";
                if (elapsed() > 1.0) { core.engine.resetPeak(); countersStart(); nextPhase (2); }
                break;
            case 2:
                progress = "Measuring the null: " + fmtTime (elapsed()) + " of " + fmtTime (length) + ". It should be silent.";
                sampleCpu();
                if (elapsed() >= length)
                {
                    const float peak = core.engine.stats.masterPeak.load();
                    const double db = juce::Decibels::gainToDecibels ((double) peak, -200.0);
                    const int lMix = core.engine.stats.mixLatency.load();
                    core.scene.stop();
                    result.metric ("Audio", source);
                    result.metric ("Compensation latency (L_mix)", juce::String (lMix) + " samples");
                    result.metric ("Residual peak after the sum", db <= -199.0 ? juce::String ("digital silence") : juce::String (db, 1) + " dBFS");
                    const bool clean = reportDropouts (true);
                    const bool pass = db < -90.0 && lMix == 857;
                    finish (pass, pass ? "Cancelled to " + (db <= -199.0 ? juce::String ("digital silence") : juce::String (db, 1) + " dBFS")
                                       : "Residual " + juce::String (db, 1) + " dBFS (needs below -90)");
                    if (! clean) result.metric ("Warning", "Dropouts during this check; see above");
                }
                break;
            default: break;
        }
    }

private:
    juce::String source;
};

//==============================================================================
class PlacementCheck : public Check
{
public:
    using Check::Check;

    void begin() override
    {
        startResult();
        if (! requireDevice (true)) return;
        burst = ClickSource::makeBurst (dev.sampleRate);
        startPass (8);
        nextPhase (0);
    }

    void tick() override
    {
        auto& rec = core.engine.recorder();
        switch (phase)
        {
            case 0:
                progress = (calibrating ? "Calibration pass: " : "Check pass: ") + juce::String ("building the graph");
                if (graphLive())
                {
                    core.scene.playFromStart();
                    auto r = rec.startPass (core.workFolder.getChildFile ("takes"),
                                            juce::String (calibrating ? "loopback-cal-" : "loopback-check-") + stamp(),
                                            { 1 }, 0.0);
                    if (r.failed()) { fail (r.getErrorMessage()); return; }
                    nextPhase (1);
                }
                else if (elapsed() > 10) fail (graphTimeoutMessage());
                break;
            case 1:
            {
                const auto lastArrival = clicks->clickPosition (clicks->numClicks() - 1) + expectedOffset() + (int64_t) dev.sampleRate;
                progress = juce::String (calibrating ? "Calibration pass" : "Check pass") + ": playing clicks on Out 2, recording In 2 ("
                           + fmtTime (elapsed()) + ")";
                if (core.engine.getPosition() > lastArrival)
                {
                    rec.stopPass();
                    nextPhase (2);
                }
                break;
            }
            case 2:
                progress = "Finalising the take";
                if (auto take = rec.takeFinished())
                {
                    core.scene.stop();
                    analyse (*take);
                }
                else if (elapsed() > 10) fail ("The take writer did not finish");
                break;
            default: break;
        }
    }

private:
    static juce::String stamp() { return juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"); }

    int64_t expectedOffset() const
    {
        const int lMix = core.engine.stats.mixLatency.load();
        return lMix + dev.outputLatency + dev.inputLatency + (calibrating ? 0 : lCal);
    }

    void startPass (int numClicks)
    {
        core.scene.stop();
        core.scene.clear();
        const auto every = (int64_t) dev.sampleRate; // one click a second
        clicks = std::make_shared<ClickSource> (burst, every, every, numClicks, 1, 0.5f);
        core.scene.setMaster ({ std::make_shared<MasterStandIn>() }); // realistic L_mix of 857
        core.scene.addSourceTrack (clicks, {}, 1.0f, 1.0f);           // hard right = Out 2
        commitAndMark();
    }

    void analyse (const Recorder::TakeInfo& take)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (core.formats.createReaderFor (take.files[0]));
        if (reader == nullptr) { fail ("Could not read the loopback take"); return; }
        juce::AudioBuffer<float> rec (1, (int) reader->lengthInSamples);
        reader->read (&rec, 0, rec.getNumSamples(), 0, true, false);

        const int lMix = core.engine.stats.mixLatency.load();
        const int64_t every = (int64_t) dev.sampleRate;
        std::vector<double> offsets;
        double minSnr = 1e9;
        bool inverted = false;
        for (int k = 0; k < clicks->numClicks(); ++k)
        {
            const auto expectedArrival = clicks->clickPosition (k) + expectedOffset();
            const auto hit = findBurst (rec.getReadPointer (0), rec.getNumSamples(), burst,
                                        expectedArrival - take.timelineStart, calibrating ? every * 2 / 5 : every / 5);
            if (! hit.found) continue;
            minSnr = juce::jmin (minSnr, hit.snr);
            inverted = inverted || hit.inverted;
            offsets.push_back (take.timelineStart + hit.position - (double) clicks->clickPosition (k));
        }

        if (offsets.size() < (size_t) clicks->numClicks())
        {
            finish (false, juce::String ((int) offsets.size()) + " of " + juce::String (clicks->numClicks())
                               + " clicks came back. Check the cable from Line Out 2 to Input 2, the Input 2 gain, and that Direct Monitor is off.");
            return;
        }

        const double reported = lMix + dev.outputLatency + dev.inputLatency;
        if (calibrating)
        {
            calOffsets = offsets;
            lCal = (int) std::lround (median (offsets) - reported);
            calibrating = false;
            startPass (16);
            nextPhase (0);
            return;
        }

        // Check pass: place each click with the shift Spec 4 uses and compare with where it was played.
        const double shift = reported + lCal;
        double worst = 0;
        juce::StringArray errs;
        int within = 0;
        for (auto o : offsets)
        {
            const double err = o - shift;
            worst = juce::jmax (worst, std::abs (err));
            errs.add (juce::String (err, 2));
            if (std::abs (err) <= 1.0) ++within;
        }
        const auto calRange = *std::max_element (calOffsets.begin(), calOffsets.end()) - *std::min_element (calOffsets.begin(), calOffsets.end());

        auto& d = runner.driver();
        d.haveCalibration = true;
        d.calibration = lCal;

        result.metric ("L_mix (graph)", juce::String (lMix) + " samples, " + fmtMs (lMix, dev.sampleRate));
        result.metric ("L_out (driver)", juce::String (dev.outputLatency) + " samples, " + fmtMs (dev.outputLatency, dev.sampleRate));
        result.metric ("L_in (driver)", juce::String (dev.inputLatency) + " samples, " + fmtMs (dev.inputLatency, dev.sampleRate));
        result.metric ("L_cal (measured correction)", juce::String (lCal) + " samples, " + fmtMs (lCal, dev.sampleRate));
        result.metric ("Total shift", juce::String (shift, 0) + " samples, " + fmtMs (shift, dev.sampleRate));
        result.metric ("Calibration pass spread (8 clicks)", juce::String (calRange, 2) + " samples");
        result.metric ("Check pass errors (16 clicks, samples)", errs.joinIntoString (", "));
        result.metric ("Lowest click SNR", juce::String (minSnr, 1));
        if (inverted) result.metric ("Polarity", "inverted somewhere in the loop");

        const bool pass = within == clicks->numClicks();
        finish (pass, juce::String (within) + " of " + juce::String (clicks->numClicks()) + " clicks within 1 sample (worst "
                          + juce::String (worst, 2) + "). Loopback correction " + juce::String (lCal) + " samples.");
    }

    std::vector<float> burst;
    std::shared_ptr<ClickSource> clicks;
    bool calibrating = true;
    int lCal = 0;
    std::vector<double> calOffsets;
};

//==============================================================================
class GraphSwapCheck : public Check
{
public:
    using Check::Check;

    void begin() override
    {
        startResult();
        if (! requireDevice (false)) return;
        if (clips().size() < 16)
        {
            fail ("Test clips for " + juce::String ((int) dev.sampleRate) + " Hz are missing. Press \"Prepare test clips\" first.");
            return;
        }
        // Eight steady tones (a C major chord over three octaves) through EQ+comp and the
        // master chain. They are smooth, so a click, pop or skip stands out; the beat clips
        // were full of sharp hits that hid one.
        core.scene.stop();
        core.scene.clear();
        core.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
        const double tones[] = { 130.81, 196.00, 261.63, 329.63, 392.00, 523.25, 659.25, 783.99 };
        for (int i = 0; i < 8; ++i)
            core.scene.addSourceTrack (std::make_shared<ToneSource> (tones[i], 0.06f, dev.sampleRate),
                                       { std::make_shared<EqCompStandIn>() }, 1.0f,
                                       juce::jmap ((float) i, 0.0f, 7.0f, -0.6f, 0.6f));
        commitAndMark();
        nextPhase (0);
    }

    void tick() override
    {
        const double length = fullLength ? 300.0 : 60.0;
        switch (phase)
        {
            case 0:
                progress = "Building the graph";
                if (graphLive())
                {
                    core.scene.playFromStart();
                    countersStart();
                    graphsAtStart = core.builder.graphsBuilt();
                    nextPhase (1);
                }
                else if (elapsed() > 10) fail (graphTimeoutMessage());
                break;
            case 1:
            {
                sampleCpu();
                const double t = elapsed();
                progress = "Adding and removing a silent track every 0.5 s: " + fmtTime (t) + " of " + fmtTime (length)
                           + ". Listen: the steady chord should never click, pop or skip.";
                if (memAtWarm == 0 && t > 20.0) memAtWarm = sys::privateMemoryBytes();
                if (t >= nextToggle)
                {
                    nextToggle += 0.5;
                    toggle();
                }
                if (t >= length)
                {
                    if (extra >= 0) { core.scene.removeTrack (extra); core.scene.commit(); extra = -1; }
                    nextPhase (2);
                }
                break;
            }
            case 2:
                progress = "Settling";
                if (elapsed() > 1.5) evaluate();
                break;
            default: break;
        }
    }

private:
    void toggle()
    {
        if (extra < 0)
        {
            auto files = clips();
            juce::String err;
            // The swapped track is silent, so anything heard is the engine disturbing the 8 tracks
            // that keep playing, not the new clip's own attack (a clip starting mid-loop sounds
            // like a hit). It still goes through EQ+comp, so every swap is a full rebuild.
            extra = core.scene.addClipTrack (files[8 + (cycles % 8)], { std::make_shared<EqCompStandIn>() }, 0.0f, 0.0f, err);
        }
        else
        {
            core.scene.removeTrack (extra);
            extra = -1;
        }
        ++cycles;
        core.scene.commit();
    }

    void evaluate()
    {
        const auto memEnd = sys::privateMemoryBytes();
        core.scene.stop();
        const bool clean = reportDropouts (true);
        const auto built = core.builder.graphsBuilt() - graphsAtStart;
        const double growthMb = memAtWarm > 0 ? (double) (memEnd - memAtWarm) / (1024.0 * 1024.0) : 0.0;
        result.metric ("Track adds + removes", juce::String (cycles));
        result.metric ("Graphs built / swapped in", juce::String ((juce::int64) built) + " / "
                                                    + juce::String ((juce::int64) (core.engine.stats.graphSwaps.load() - startCounters.swaps)));
        result.metric ("Graphs still alive", juce::String (CompiledGraph::live.load()));
        result.metric ("Clip streams alive (0 expected)", juce::String (ClipStream::live.load()));
        result.metric ("Private memory at 20 s / end", juce::String ((double) memAtWarm / 1048576.0, 1) + " MB / "
                                                       + juce::String ((double) memEnd / 1048576.0, 1) + " MB (" + juce::String (growthMb, 2) + " MB)");
        const bool memFlat = memAtWarm > 0 && growthMb < 2.0;
        const bool freed = CompiledGraph::live.load() <= 3;
        if (! clean || ! memFlat || ! freed)
        {
            finish (false, juce::String (! clean ? "Dropouts or under-runs during swaps. " : "")
                               + (! memFlat ? "Memory grew " + juce::String (growthMb, 2) + " MB. " : "")
                               + (! freed ? "Old graphs were not freed." : ""));
            return;
        }
        needAnswer ("Did the steady chord ever click, pop or skip? (The swapped track is silent.)",
                    "No dropouts, memory flat (" + juce::String (growthMb, 2) + " MB), " + juce::String (cycles) + " swaps. Waiting for your listening answer.");
    }

    int extra = -1, cycles = 0;
    double nextToggle = 2.0;
    int64_t memAtWarm = 0;
    uint64_t graphsAtStart = 0;
};

//==============================================================================
class LongRunCheck : public Check
{
public:
    LongRunCheck (CheckRunner& r, AppCore& c, CheckId i, bool full, bool recordToo)
        : Check (r, c, i, full), record (recordToo) {}

    void begin() override
    {
        startResult();
        if (! requireDevice (record)) return;
        if (! buildPlaybackScene (16)) return;
        if (record)
        {
            // Clear out earlier long-recording takes; each 30-minute pair is about 700 MB.
            for (auto& f : core.workFolder.getChildFile ("takes").findChildFiles (juce::File::findFiles, false, "longrec-*"))
                f.deleteFile();
        }
        nextPhase (0);
    }

    void tick() override
    {
        const double length = fullLength ? 1800.0 : 120.0;
        auto& rec = core.engine.recorder();
        switch (phase)
        {
            case 0:
                progress = "Building the graph";
                if (graphLive())
                {
                    core.scene.playFromStart();
                    countersStart();
                    if (record)
                    {
                        auto r = rec.startPass (core.workFolder.getChildFile ("takes"),
                                                "longrec-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"), { 0, 1 }, 2.0);
                        if (r.failed()) { fail (r.getErrorMessage()); return; }
                    }
                    nextPhase (1);
                }
                else if (elapsed() > 10) fail (graphTimeoutMessage());
                break;
            case 1:
            {
                sampleCpu();
                const auto now = Counters::now (core);
                progress = juce::String (record ? "Playing 16 tracks and recording In 1 + In 2: " : "Playing 16 tracks: ")
                           + fmtTime (elapsed()) + " of " + fmtTime (length)
                           + "  |  dropouts " + juce::String ((juce::int64) (now.late - startCounters.late))
                           + (now.xruns >= 0 && startCounters.xruns >= 0 ? " + " + juce::String (now.xruns - startCounters.xruns) + " driver" : juce::String())
                           + ", under-runs " + juce::String ((juce::int64) (now.underrunEvents - startCounters.underrunEvents))
                           + ", audio behind clock " + juce::String ((now.wallSeconds - startCounters.wallSeconds)
                                                                     - (double) (now.frames - startCounters.frames) / dev.sampleRate, 2) + " s";
                if (elapsed() >= length)
                {
                    capturedAtStop = rec.framesCaptured();
                    if (record) rec.stopPass();
                    nextPhase (2);
                }
                break;
            }
            case 2:
                progress = "Finalising";
                if (! record)
                {
                    core.scene.stop();
                    const bool clean = reportDropouts (true);
                    finish (clean, clean ? "No dropouts and no disk under-runs for " + fmtTime (length)
                                         : "Dropouts or under-runs; see the numbers");
                }
                else if (auto take = rec.takeFinished())
                {
                    core.scene.stop();
                    evaluateTake (*take, length);
                }
                else if (elapsed() > 60) fail ("The take writer did not finish within 60 s");
                break;
            default: break;
        }
    }

private:
    void evaluateTake (const Recorder::TakeInfo& take, double length)
    {
        const bool clean = reportDropouts (true);
        bool filesOk = take.files.size() == 2 && take.closedCleanly;
        juce::StringArray notes;
        for (auto& f : take.files)
        {
            const auto info = inspectWav (f);
            std::unique_ptr<juce::AudioFormatReader> reader (core.formats.createReaderFor (f));
            const bool ok = info.parsed && info.framesInHeader == info.framesOnDisk && reader != nullptr
                            && reader->lengthInSamples == info.framesInHeader
                            && info.framesInHeader >= (int64_t) (length * dev.sampleRate);
            filesOk = filesOk && ok;
            notes.add (f.getFileName() + ": " + juce::String (info.framesInHeader) + " frames ("
                       + fmtTime ((double) info.framesInHeader / dev.sampleRate) + ")" + (ok ? ", complete" : ", PROBLEM"));
        }
        result.metric ("Take files", notes.joinIntoString ("; "));
        result.metric ("Frames captured / written", juce::String (capturedAtStop) + " / " + juce::String (take.frames));
        result.metric ("Gaps from a full record buffer", juce::String (take.gapCount) + " (" + juce::String (take.gapFrames) + " frames)");
        result.metric ("Record buffer peak fill", juce::String (100.0f * take.maxRingFill, 1) + "% (Spec 4 shows a disk warning above 50%)");
        result.metric ("Pre-roll handle", juce::String (take.prerollFrames) + " frames");
        result.metric ("Slowest take-header update and flush", juce::String (core.engine.recorder().slowestHeaderUpdateMs(), 1) + " ms");
        const bool pass = clean && filesOk && take.gapCount == 0;
        finish (pass, pass ? "No dropouts; both takes complete and readable (" + fmtTime (length) + ")"
                           : juce::String (! clean ? "Dropouts or under-runs. " : "") + (! filesOk ? "A take file is incomplete. " : "")
                                 + (take.gapCount > 0 ? "The take has gaps." : ""));
    }

    bool record;
    int64_t capturedAtStop = 0;
};

//==============================================================================
class CrashCheck : public Check
{
public:
    using Check::Check;

    void begin() override
    {
        startResult();
        if (! requireDevice (true)) return;
        if (! buildPlaybackScene (8)) return;
        runner.results.save();
        nextPhase (0);
    }

    bool canKill() const override { return phase == 2; }

    void tick() override
    {
        auto& rec = core.engine.recorder();
        switch (phase)
        {
            case 0:
                progress = "Building the graph";
                if (graphLive())
                {
                    core.scene.playFromStart();
                    auto r = rec.startPass (core.workFolder.getChildFile ("takes"),
                                            "crash-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"), { 0, 1 }, 2.0);
                    if (r.failed()) { fail (r.getErrorMessage()); return; }
                    nextPhase (1);
                }
                else if (elapsed() > 10) fail (graphTimeoutMessage());
                break;
            case 1:
            case 2:
                writeMarker();
                if (phase == 1)
                {
                    progress = "Recording In 1 + In 2 for 10 s before the kill (" + fmtTime (elapsed()) + ")";
                    if (elapsed() > 10) nextPhase (2);
                }
                else
                {
                    progress = "Recording. Press \"Kill the app now\", or end Campus Engine Spike in Task Manager. Then open the app again.";
                    if (elapsed() > 300) fail ("The app was not killed within 5 minutes; the check was stopped.");
                }
                break;
            default: break;
        }
    }

    void stop() override
    {
        runner.crashMarkerFile().deleteFile();
        Check::stop();
    }

private:
    void writeMarker()
    {
        // Updated every tick (about 50 ms), so after a kill it is at most that stale.
        auto& rec = core.engine.recorder();
        auto* o = new juce::DynamicObject();
        o->setProperty ("driver", dev.typeName);
        o->setProperty ("sampleRate", dev.sampleRate);
        o->setProperty ("framesCaptured", (juce::int64) rec.framesCaptured());
        o->setProperty ("sidecar", rec.currentSidecar().getFullPathName());
        o->setProperty ("fullLength", fullLength);
        o->setProperty ("gateSettings", result.gateSettings);
        o->setProperty ("when", result.when);
        runner.crashMarkerFile().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
};

//==============================================================================
CheckRunner::CheckRunner (AppCore& c) : results (c.workFolder.getChildFile ("results-state.json")), core (c) {}
CheckRunner::~CheckRunner() = default;

DriverResults& CheckRunner::driver()
{
    auto info = core.device->info();
    return results.drivers[info.typeName.isNotEmpty() ? info.typeName : juce::String ("No device")];
}

void CheckRunner::start (CheckId id, bool fullLength)
{
    if (active != nullptr) return;
    switch (id)
    {
        case CheckId::delayComp:     active = std::make_unique<DelayCompCheck> (*this, core, id, fullLength); break;
        case CheckId::placement:     active = std::make_unique<PlacementCheck> (*this, core, id, fullLength); break;
        case CheckId::graphSwap:     active = std::make_unique<GraphSwapCheck> (*this, core, id, fullLength); break;
        case CheckId::longPlayback:  active = std::make_unique<LongRunCheck> (*this, core, id, fullLength, false); break;
        case CheckId::longRecording: active = std::make_unique<LongRunCheck> (*this, core, id, fullLength, true); break;
        case CheckId::crashSafety:   active = std::make_unique<CrashCheck> (*this, core, id, fullLength); break;
    }
    active->begin();
    results.save();
    if (active->done) finished();
}

void CheckRunner::runAll (bool fullLength)
{
    if (active != nullptr) return;
    queue = { CheckId::delayComp, CheckId::placement, CheckId::graphSwap, CheckId::longPlayback, CheckId::longRecording };
    queueFull = fullLength;
    auto next = queue.front();
    queue.erase (queue.begin());
    start (next, fullLength);
}

void CheckRunner::abort (const juce::String& reason)
{
    queue.clear();
    if (active == nullptr) return;
    auto& r = driver().checks[(int) active->id];
    r.status = Status::aborted;
    r.summary = reason;
    active->stop();
    active.reset();
    results.save();
}

void CheckRunner::tick()
{
    core.scene.tick();
    if (active == nullptr) return;
    active->tick();
    if (active->done) finished();
}

void CheckRunner::finished()
{
    active->stop();
    active.reset();
    results.save();
    if (! queue.empty())
    {
        auto next = queue.front();
        queue.erase (queue.begin());
        start (next, queueFull);
    }
}

std::optional<CheckId> CheckRunner::currentCheck() const
{
    if (active == nullptr) return {};
    return active->id;
}

juce::String CheckRunner::liveText() const
{
    return active != nullptr ? checkTitle (active->id) + ": " + active->progress : juce::String();
}

void CheckRunner::confirm (CheckId id, bool good)
{
    auto& r = driver().checks[(int) id];
    if (r.status != Status::needsConfirmation) return;
    r.confirmAnswer = (id == CheckId::graphSwap) ? (good ? "No clicks heard" : "Clicks heard")
                                                 : (good ? "Opened and played in another app" : "Did not open in another app");
    r.status = good ? Status::passed : Status::failed;
    r.summary = r.summary.upToFirstOccurrenceOf (" Waiting for", false, false) + " Owner: " + r.confirmAnswer + ".";
    r.confirmQuestion = {};
    results.save();
}

bool CheckRunner::killAvailable() const { return active != nullptr && active->canKill(); }

void CheckRunner::killNow()
{
    if (killAvailable())
        sys::killProcessNow();
}

void CheckRunner::deviceRestarted()
{
    if (active != nullptr)
        abort ("The audio device restarted during the check");
}

void CheckRunner::checkCrashMarker()
{
    const auto marker = crashMarkerFile();
    if (! marker.existsAsFile()) return;
    const auto m = juce::JSON::parse (marker);
    marker.moveFileTo (marker.withFileExtension ("done.json"));

    auto& d = results.drivers[m["driver"].toString()];
    auto& r = d.checks[(int) CheckId::crashSafety];
    r = {};
    r.when = m["when"].toString();
    r.fullLength = true;
    r.gateSettings = (bool) m["gateSettings"];

    const double rate = (double) m["sampleRate"];
    const auto captured = (int64_t) (juce::int64) m["framesCaptured"];
    const juce::File sidecar (m["sidecar"].toString());
    const auto side = juce::JSON::parse (sidecar);
    juce::Array<juce::File> files;
    if (auto* arr = side["files"].getArray())
        for (auto& f : *arr)
            files.add (sidecar.getSiblingFile (f.toString()));

    bool allOk = files.size() == 2;
    int64_t worstMissing = 0;
    juce::StringArray notes;
    for (auto& f : files)
    {
        const auto info = inspectWav (f);
        std::unique_ptr<juce::AudioFormatReader> reader (core.formats.createReaderFor (f));
        const auto missing = captured - info.framesInHeader;
        worstMissing = juce::jmax (worstMissing, missing);
        // The marker can be up to about 50 ms old, so leave that much of the 1 s limit spare.
        const bool ok = info.parsed && reader != nullptr && reader->lengthInSamples > 0 && missing <= (int64_t) (0.95 * rate);
        allOk = allOk && ok;
        notes.add (f.getFileName() + ": header says " + juce::String (info.framesInHeader) + " frames, "
                   + juce::String (info.framesOnDisk) + " on disk" + (reader != nullptr ? ", JUCE opens it" : ", JUCE cannot open it"));
    }
    r.metric ("Take files after the kill", notes.joinIntoString ("; "));
    r.metric ("Frames captured at the last marker (up to 50 ms before the kill)", juce::String (captured));
    r.metric ("Missing from the file", juce::String (worstMissing) + " frames, " + juce::String ((double) worstMissing / rate * 1000.0, 0) + " ms (limit 1 s)");
    r.metric ("Take sidecar finalised", juce::String ((bool) side["finalised"] ? "true" : "false") + " (false means crash recovery would offer this take back)");
    if (! r.gateSettings)
        r.metric ("Note", "Not at the gate settings (48 kHz, 128 samples); does not count for the gate");

    if (! allOk)
    {
        r.status = Status::failed;
        r.summary = files.size() != 2 ? "The take files were not found after the kill" : "A take file is unreadable or missing more than 1 s";
    }
    else
    {
        r.status = Status::needsConfirmation;
        r.summary = "Both take files are readable after the kill, missing " + juce::String ((double) worstMissing / rate * 1000.0, 0)
                    + " ms. Waiting for your answer.";
        r.confirmQuestion = "Open " + (files.isEmpty() ? juce::String ("the take") : files[0].getFileName())
                            + " in another app (Audacity, or Windows Media Player). Does it open and play?";
        r.metric ("Take folder", files.isEmpty() ? juce::String() : files[0].getParentDirectory().getFullPathName());
    }
    results.save();
}
}
