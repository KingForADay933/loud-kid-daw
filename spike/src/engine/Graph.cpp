// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Graph.h"
#include "Engine.h"

namespace campus
{
CompiledGraph::CompiledGraph (const GraphSpec& spec, double sampleRate, int maxBlock, uint32_t configSerial, uint64_t s)
    : keepAlive (spec), config (configSerial), serial (s)
{
    ++live;
    // Sum latency along every path, then pad the shorter ones (Spec 3, playback compensation).
    for (auto& t : spec.tracks)
    {
        Node node {};
        node.state = t.state.get();
        node.source = t.source.get();
        node.pathLatency = 0;
        for (auto& p : t.inserts)
        {
            node.inserts.push_back (p.get());
            node.pathLatency += p->latencySamples();
        }
        // Balance law: centre leaves both sides at full gain; hard right silences the left.
        const float pan = juce::jlimit (-1.0f, 1.0f, t.pan);
        node.gainL = t.gain * juce::jmin (1.0f, 1.0f - pan);
        node.gainR = t.gain * juce::jmin (1.0f, 1.0f + pan);
        node.removing = t.removing;
        maxTrackLatency = juce::jmax (maxTrackLatency, node.pathLatency);
        nodes.push_back (std::move (node));
    }
    for (auto& n : nodes)
        n.compensation = maxTrackLatency - n.pathLatency;

    for (auto& p : spec.master)
    {
        master.push_back (p.get());
        masterLatency += p->latencySamples();
    }

    trackBuffer.setSize (2, maxBlock);
    mixBuffer.setSize (2, maxBlock);
    fadeStep = (float) (1.0 / (0.005 * sampleRate));
}

float CompiledGraph::process (float* outL, float* outR, int n, int64_t pos, bool playing, EngineStats& stats) noexcept
{
    n = juce::jmin (n, mixBuffer.getNumSamples());
    mixBuffer.clear (0, n);
    float* const* tb = trackBuffer.getArrayOfWritePointers();
    float* mixL = mixBuffer.getWritePointer (0);
    float* mixR = mixBuffer.getWritePointer (1);

    for (auto& node : nodes)
    {
        auto& st = *node.state;
        if (node.removing && st.fade <= 0.0f)
        {
            st.fadedOut.store (true, std::memory_order_release);
            continue;
        }

        const int missing = node.source->render (tb, 2, n, pos, playing);
        if (missing > 0)
        {
            stats.underrunEvents.fetch_add (1, std::memory_order_relaxed);
            if (stats.firstUnderrunPos.load (std::memory_order_relaxed) < 0)
                stats.firstUnderrunPos.store (pos, std::memory_order_relaxed);
            stats.lastUnderrunPos.store (pos, std::memory_order_relaxed);
            stats.underrunFrames.fetch_add ((uint64_t) missing, std::memory_order_relaxed);
        }

        for (auto* p : node.inserts)
            p->process (tb, 2, n);

        st.pdc.process (tb, 2, n, node.compensation);

        const float target = node.removing ? 0.0f : 1.0f;
        float fade = st.fade;
        for (int i = 0; i < n; ++i)
        {
            if (fade < target)      fade = juce::jmin (target, fade + fadeStep);
            else if (fade > target) fade = juce::jmax (target, fade - fadeStep);
            mixL[i] += tb[0][i] * node.gainL * fade;
            mixR[i] += tb[1][i] * node.gainR * fade;
        }
        st.fade = fade;
    }

    float* const* mix = mixBuffer.getArrayOfWritePointers();
    for (auto* p : master)
        p->process (mix, 2, n);

    if (outL != nullptr) std::memcpy (outL, mixL, sizeof (float) * (size_t) n);
    if (outR != nullptr) std::memcpy (outR, mixR, sizeof (float) * (size_t) n);

    const auto rangeL = juce::FloatVectorOperations::findMinAndMax (mixL, n);
    const auto rangeR = juce::FloatVectorOperations::findMinAndMax (mixR, n);
    return juce::jmax (-rangeL.getStart(), rangeL.getEnd(), -rangeR.getStart(), rangeR.getEnd());
}
}
