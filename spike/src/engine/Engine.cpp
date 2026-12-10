// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Engine.h"
#include "RtCheck.h"

namespace campus
{
EngineCore::EngineCore() = default;

EngineCore::~EngineCore()
{
    dropCurrentGraph();
    if (auto* p = pending.exchange (nullptr))
        delete p;
    collectGarbage();
}

void EngineCore::prepare (double sampleRate, int maxBlockSize)
{
    dropCurrentGraph();
    rate.store (sampleRate);
    maxBlock.store (maxBlockSize);
    configSerial.fetch_add (1);
    rec.prepare (sampleRate);
}

void EngineCore::dropCurrentGraph()
{
    if (current != nullptr)
    {
        const juce::ScopedLock sl (deferredLock);
        deferred.push_back (current);
        current = nullptr;
    }
    stats.mixLatency.store (0);
}

void EngineCore::publish (std::unique_ptr<CompiledGraph> graph)
{
    if (auto* old = pending.exchange (graph.release()))
    {
        // Superseded before the audio thread saw it: free it later on the message thread.
        const juce::ScopedLock sl (deferredLock);
        deferred.push_back (old);
    }
}

void EngineCore::collectGarbage()
{
    CompiledGraph* g = nullptr;
    while (retired.pop (g))
        delete g;

    std::vector<CompiledGraph*> toFree;
    {
        const juce::ScopedLock sl (deferredLock);
        toFree.swap (deferred);
    }
    for (auto* d : toFree)
        delete d;
}

bool EngineCore::stopAndWait (int timeoutMs)
{
    setPlaying (false);
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (playingAck.load() && deviceRunning.load())
    {
        if (juce::Time::getMillisecondCounter() > until)
            return false;
        juce::Thread::sleep (1);
    }
    playingAck.store (false);
    return true;
}

void EngineCore::process (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int n) noexcept
{
    rt::AudioThreadScope audioScope;
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks(); // measurement only

    // Pick up a new graph between blocks, hand the old one back (Spec 3 step 4).
    if (auto* fresh = pending.exchange (nullptr))
    {
        if (fresh->configSerial() != configSerial.load())
        {
            stats.staleGraphsRejected.fetch_add (1);
            if (! retired.push (fresh)) stats.retireQueueFull.fetch_add (1);
        }
        else
        {
            if (current != nullptr && ! retired.push (current))
                stats.retireQueueFull.fetch_add (1); // leak rather than free here
            current = fresh;
            stats.graphSwaps.fetch_add (1);
            stats.mixLatency.store (current->mixLatency());
        }
    }

    const bool playing = playRequested.load();
    if (! playing)
    {
        const auto loc = pendingLocate.exchange (-1);
        if (loc >= 0) position.store (loc);
    }
    playingAck.store (playing);

    std::array<const float*, Recorder::maxInputs> in {};
    for (int i = 0; i < Recorder::maxInputs; ++i)
        in[(size_t) i] = i < numInputs ? inputs[i] : nullptr;

    float* outL = numOutputs > 0 ? outputs[0] : nullptr;
    float* outR = numOutputs > 1 ? outputs[1] : nullptr;
    const int block = juce::jmax (1, maxBlock.load());
    int64_t pos = position.load();
    float blockPeak = 0.0f;

    for (int done = 0; done < n;)
    {
        const int len = juce::jmin (block, n - done);
        std::array<const float*, Recorder::maxInputs> inSub {};
        for (size_t i = 0; i < in.size(); ++i)
            inSub[i] = in[i] != nullptr ? in[i] + done : nullptr;
        rec.processBlock (inSub.data(), len, pos);

        if (current != nullptr)
            blockPeak = juce::jmax (blockPeak, current->process (outL != nullptr ? outL + done : nullptr,
                                                                 outR != nullptr ? outR + done : nullptr,
                                                                 len, pos, playing, stats));
        else
        {
            if (outL != nullptr) juce::FloatVectorOperations::clear (outL + done, len);
            if (outR != nullptr) juce::FloatVectorOperations::clear (outR + done, len);
        }
        if (playing) pos += len;
        done += len;
    }
    for (int c = 2; c < numOutputs; ++c)
        if (outputs[c] != nullptr)
            juce::FloatVectorOperations::clear (outputs[c], n);
    position.store (pos);

    // Master meter, taken from the mix itself so it works even with no outputs active.
    if (peakReset.exchange (false))
        peakSinceReset = 0.0f;
    peakSinceReset = juce::jmax (peakSinceReset, blockPeak);
    stats.masterPeak.store (peakSinceReset);

    const double r = rate.load();
    const auto elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
    const float load = r > 0 ? (float) (elapsed / (n / r)) : 0.0f;
    stats.loadNow.store (load);
    if (load > stats.loadMax.load()) stats.loadMax.store (load);
    if (load >= 1.0f) stats.lateCallbacks.fetch_add (1);
    stats.callbacks.fetch_add (1);
    stats.framesProcessed.fetch_add ((uint64_t) n);
}

//==============================================================================
void GraphBuilder::submit (GraphSpec spec)
{
    if (! isThreadRunning())
    {
        build (spec, false); // tests and offline use: build at once on the caller's thread
        return;
    }
    {
        const juce::ScopedLock sl (lock);
        latest = std::move (spec);
        hasPending.store (true);
    }
    wake.signal();
}

void GraphBuilder::buildNow (const GraphSpec& spec)
{
    build (spec, false);
}

void GraphBuilder::build (const GraphSpec& spec, bool waitForDisk)
{
    if (waitForDisk)
    {
        std::vector<std::shared_ptr<ClipStream>> clips;
        for (auto& t : spec.tracks)
            if (auto c = std::dynamic_pointer_cast<ClipStream> (t.source))
                clips.push_back (c);
        disk.waitUntilPrimed (clips, 500);
    }
    auto g = std::make_unique<CompiledGraph> (spec, engine.getSampleRate(), juce::jmax (1, engine.getMaxBlock()),
                                              engine.getConfigSerial(), built.load() + 1);
    engine.publish (std::move (g));
    built.fetch_add (1);
}

void GraphBuilder::run()
{
    while (! threadShouldExit())
    {
        wake.wait (100);
        if (! hasPending.load()) continue;
        building.store (true);
        wait (20); // batch edits that arrive close together
        std::optional<GraphSpec> spec;
        {
            const juce::ScopedLock sl (lock);
            spec.swap (latest);
            hasPending.store (false);
        }
        if (spec.has_value() && engine.getMaxBlock() > 0)
            build (*spec, true);
        building.store (false);
    }
}
}
