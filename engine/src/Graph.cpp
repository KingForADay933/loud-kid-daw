// LKA Campus engine: the compiled playback graph. AGPLv3.
#include "Graph.h"
#include "Engine.h"
#include <cmath>

namespace campus::engine
{
namespace
{
std::shared_ptr<DelayLine> delayFor (TrackState& st, const juce::String& key, int samples)
{
    auto& d = st.delays[key];
    if (d == nullptr || d->maxDelay() < samples)
    {
        d = std::make_shared<DelayLine>();
        d->allocate (2, juce::jmax (samples, 64));
    }
    return d;
}
} // namespace

CompiledGraph::CompiledGraph (GraphInput in, int maxBlock, int numOutputs, uint32_t configSerial, uint64_t serialNumber_)
    : input (std::move (in)), config (configSerial), serial (serialNumber_)
{
    ++live;
    const auto& snap = *input.snapshot;
    const int count = (int) input.tracks.size();
    fadeStep = (float) (1.0 / (0.005 * snap.sampleRate));
    streamFadeLength = juce::jmax (1, (int) (0.005 * snap.sampleRate));

    // ---- Order: every node after everything that feeds it (Kahn's algorithm). ----------------
    std::vector<std::vector<int>> feeds ((size_t) count);  // i -> targets
    std::vector<int> indegree ((size_t) count, 0);
    auto addFeed = [&] (int from, int to)
    {
        if (to < 0 || to >= count || to == from) return;
        feeds[(size_t) from].push_back (to);
        ++indegree[(size_t) to];
    };
    for (int i = 0; i < count; ++i)
    {
        const auto& t = input.tracks[(size_t) i].info;
        addFeed (i, t.output.track);
        for (auto& snd : t.sends)
            addFeed (i, snd.target);
    }
    std::vector<int> order;
    {
        std::vector<int> ready;
        for (int i = 0; i < count; ++i)
            if (indegree[(size_t) i] == 0) ready.push_back (i);
        while (! ready.empty())
        {
            const int i = ready.front();
            ready.erase (ready.begin());
            order.push_back (i);
            for (int t : feeds[(size_t) i])
                if (--indegree[(size_t) t] == 0) ready.push_back (t);
        }
        // A loop cannot come from the model (the editor refuses them); if one did, play the rest
        // in song order and let the feedback edges drop below.
        for (int i = 0; i < count; ++i)
            if (std::find (order.begin(), order.end(), i) == order.end())
                order.push_back (i);
    }
    std::vector<int> position ((size_t) count);
    for (int k = 0; k < count; ++k)
        position[(size_t) order[(size_t) k]] = k;

    // ---- Latency along every path (Spec 3, playback compensation). ----------------------------
    std::vector<int> own ((size_t) count, 0), inLat ((size_t) count, 0), outLat ((size_t) count, 0);
    for (int i = 0; i < count; ++i)
    {
        const auto& rt = input.tracks[(size_t) i];
        int l = 0;
        if (rt.instrument != nullptr && rt.instrument->processor != nullptr)
            l += juce::jmax (0, rt.instrument->processor->latencySamples());
        for (auto& slot : rt.inserts)
            if (slot != nullptr && slot->processor != nullptr)
                l += juce::jmax (0, slot->processor->latencySamples()); // bypass keeps latency (Spec 10)
        own[(size_t) i] = l;
    }
    for (int i : order)
    {
        outLat[(size_t) i] = inLat[(size_t) i] + own[(size_t) i];
        for (int t : feeds[(size_t) i])
            if (position[(size_t) t] > position[(size_t) i])
                inLat[(size_t) t] = juce::jmax (inLat[(size_t) t], outLat[(size_t) i]);
    }
    physLatency = 0;
    for (int i = 0; i < count; ++i)
        if (const auto& o = input.tracks[(size_t) i].info.output; o.track < 0 && o.firstChannel >= 0)
            physLatency = juce::jmax (physLatency, outLat[(size_t) i]);

    // ---- Buffers ------------------------------------------------------------------------------
    std::vector<bool> needsSide ((size_t) count, false);
    for (auto& rt : input.tracks)
        for (auto& snd : rt.info.sends)
            if (snd.sidechainOnly && snd.target >= 0 && snd.target < count)
                needsSide[(size_t) snd.target] = true;
    int numBuffers = count * 2;
    for (bool b : needsSide) numBuffers += b ? 2 : 0;
    bufferPool.assign ((size_t) (numBuffers * maxBlock), 0.0f);
    temp.setSize (2, maxBlock);
    temp2.setSize (2, maxBlock);
    chainBuffer.setSize (2, maxBlock);
    outBuffer.setSize (juce::jmax (2, numOutputs), maxBlock);
    monitorBuffer.setSize (juce::jmax (2, numOutputs), maxBlock);

    // Where each track's audio finally leaves the graph (for the monitor path).
    auto finalPhys = [&] (int i) -> std::pair<int, int>
    {
        for (int guard = 0; guard < count && i >= 0; ++guard)
        {
            const auto& o = input.tracks[(size_t) i].info.output;
            if (o.track < 0)
                return { juce::jmax (0, o.firstChannel), o.numChannels };
            i = o.track;
        }
        return { 0, 2 };
    };

    // ---- Nodes in processing order ------------------------------------------------------------
    nodes.resize ((size_t) count);
    int nextBuffer = 0;
    auto takeBuffer = [&] { return bufferPool.data() + (size_t) (nextBuffer++) * (size_t) maxBlock; };
    for (int k = 0; k < count; ++k)
    {
        const int i = order[(size_t) k];
        auto& rt = input.tracks[(size_t) i];
        auto& n = nodes[(size_t) k];
        n.state = rt.state.get();
        n.info = &rt.info;
        n.stream = rt.stream.get();
        n.previousStream = rt.previousStream.get();
        n.instrument = rt.instrument != nullptr ? rt.instrument->processor.get() : nullptr;
        n.removing = rt.removing;
        removals = removals || rt.removing;
        n.inLatency = inLat[(size_t) i];
        n.outLatency = outLat[(size_t) i];
        n.liveCapable = rt.info.armed && rt.info.inputFirst >= 0 && rt.info.inputChannels > 0;
        n.in[0] = takeBuffer();
        n.in[1] = takeBuffer();
        if (needsSide[(size_t) i])
        {
            n.side[0] = takeBuffer();
            n.side[1] = takeBuffer();
        }
        std::tie (n.finalPhysFirst, n.finalPhysCount) = finalPhys (i);
        if (rt.info.type == TrackType::master)
            masterPhysFirst = n.finalPhysFirst;
        if (rt.info.busKind == BusKind::cue)
            cuePhysFirst = finalPhys (i).first;

        // Automation lanes (Spec 18)
        for (size_t a = 0; a < rt.info.automation.size() && a < rt.autoOverrides.size(); ++a)
        {
            const auto& ai = rt.info.automation[a];
            if (ai.lane == nullptr || rt.autoOverrides[a] == nullptr) continue;
            const int idx = (int) n.autos.size();
            n.autos.push_back ({ &ai, rt.autoOverrides[a].get() });
            using T = AutoLaneInfo::Target;
            if (ai.target == T::fader) n.faderAuto = idx;
            if (ai.target == T::pan) n.panAuto = idx;
            if (ai.target == T::mute) n.muteAuto = idx;
            if (ai.target == T::param && rt.info.instrument && ai.insertId == rt.info.instrument->id && ai.paramIndex >= 0)
                n.instrumentAutos.push_back (idx);
        }

        for (size_t s = 0; s < rt.inserts.size(); ++s)
        {
            auto& slot = rt.inserts[s];
            if (slot == nullptr) continue;
            Ins ins;
            ins.processor = slot->processor.get();
            ins.bypass = &slot->bypass;
            ins.latency = ins.processor != nullptr ? juce::jmax (0, ins.processor->latencySamples()) : 0;
            if (ins.latency > 0)
                ins.bypassDelay = delayFor (*rt.state, "byp:" + rt.info.inserts[s].id, ins.latency).get();
            for (int a = 0; a < (int) n.autos.size(); ++a)
            {
                const auto& ai = *n.autos[(size_t) a].info;
                if (ai.insertId != rt.info.inserts[s].id) continue;
                if (ai.target == AutoLaneInfo::Target::bypass) ins.bypassAuto = a;
                else if (ai.paramIndex >= 0 && ins.processor != nullptr) ins.paramAutos.push_back (a);
            }
            ins.subBlocks = ! ins.paramAutos.empty() && ins.processor->automatesInSubBlocks();
            n.inserts.push_back (std::move (ins));
        }

        // Clip FX chains (Spec 17): no delay compensation; each stream reads ahead instead.
        for (size_t c = 0; c < rt.clipFx.size() && c < rt.info.clipFx.size(); ++c)
        {
            auto& rc = rt.clipFx[c];
            Chain ch;
            ch.info = &rt.info.clipFx[c];
            ch.stream = rc.stream.get();
            ch.state = rc.state.get();
            for (size_t s = 0; s < rc.inserts.size(); ++s)
            {
                auto& slot = rc.inserts[s];
                if (slot == nullptr) continue;
                Ins ins;
                ins.processor = slot->processor.get();
                ins.bypass = &slot->bypass;
                ins.latency = ins.processor != nullptr ? juce::jmax (0, ins.processor->latencySamples()) : 0;
                if (ins.latency > 0)
                    ins.bypassDelay = delayFor (*rt.state, "byp:" + ch.info->inserts[s].id, ins.latency).get();
                ch.latency += ins.latency;
                ch.inserts.push_back (ins);
            }
            ch.tailEnd = ch.info->end + (ch.info->cutTail ? 0 : (juce::int64) (ClipFxInfo::maxTailSeconds * snap.sampleRate));
            if (ch.stream != nullptr && ch.state != nullptr)
                n.chains.push_back (ch);
        }

        // Main output
        Edge main;
        if (rt.info.output.track >= 0 && position[(size_t) rt.info.output.track] > k)
        {
            main.target = rt.info.output.track;
            main.delaySamples = inLat[(size_t) main.target] - outLat[(size_t) i];
        }
        else if (rt.info.output.track < 0 && rt.info.output.firstChannel < 0)
        {
            main.physFirst = -1;   // no output: heard only through its sends
        }
        else
        {
            main.physFirst = rt.info.output.track >= 0 ? 0 : rt.info.output.firstChannel;
            main.physCount = rt.info.output.numChannels;
            main.delaySamples = physLatency - outLat[(size_t) i];
        }
        main.delay = delayFor (*rt.state, "main", main.delaySamples).get();
        n.edges.push_back (main);

        for (size_t si = 0; si < rt.info.sends.size(); ++si)
        {
            const auto& snd = rt.info.sends[si];
            if (snd.target < 0 || snd.target >= count || position[(size_t) snd.target] <= k) continue;
            Edge e;
            e.target = snd.target;
            e.fixedLevel = snd.level;
            e.level = si < rt.sendLevels.size() ? rt.sendLevels[si].get() : nullptr;
            e.preFader = snd.preFader;
            e.sidechain = snd.sidechainOnly;
            e.toCue = input.tracks[(size_t) snd.target].info.busKind == BusKind::cue;
            for (int a = 0; a < (int) n.autos.size(); ++a)
                if (n.autos[(size_t) a].info->target == AutoLaneInfo::Target::send && n.autos[(size_t) a].info->send == (int) si)
                    e.levelAuto = a;
            e.delaySamples = inLat[(size_t) snd.target] - outLat[(size_t) i];
            e.delay = delayFor (*rt.state, "send:" + snd.id, e.delaySamples).get();
            n.edges.push_back (e);
        }
    }
    // Edge targets are track indices; turn them into node indices.
    for (auto& n : nodes)
        for (auto& e : n.edges)
            if (e.target >= 0)
                e.target = position[(size_t) e.target];
    for (auto& n : nodes)
        for (auto& e : n.edges)
            if (e.toCue && e.target >= 0)
                n.cueFinalPhysFirst = nodes[(size_t) e.target].finalPhysFirst;
}

bool CompiledGraph::isPrimedAt (juce::int64 pos) noexcept
{
    bool all = true;
    for (auto& n : nodes)
    {
        if (n.removing) continue;
        if (n.stream != nullptr)
            all = n.stream->isPrimedAt (pos) && all;
        for (auto& c : n.chains)
            all = c.stream->isPrimedAt (chainReadPos (c, pos)) && all;
    }
    return all;
}

juce::int64 CompiledGraph::chainReadPos (const Chain& c, juce::int64 pos) const noexcept
{
    auto read = pos + c.latency;
    const auto& snap = *input.snapshot;
    if (snap.loopEnabled && snap.loopEnd > snap.loopStart && pos < snap.loopEnd && read >= snap.loopEnd)
        read = snap.loopStart + (read - snap.loopEnd) % (snap.loopEnd - snap.loopStart);
    return read;
}

void CompiledGraph::runInsert (Ins& ins, float* const* work, int n, const ProcessContext& ctx, bool liveIn) noexcept
{
    if (ins.bypass->load (std::memory_order_relaxed))
    {
        if (! liveIn && ins.bypassDelay != nullptr)
            ins.bypassDelay->process (work, 2, n, ins.latency); // bypass keeps latency (Spec 10)
        return;
    }
    if (ins.bypassDelay != nullptr && ! liveIn)
    {
        // Keep the bypass line fed with the dry signal, so bypassing later is seamless.
        float* dry[2] { temp2.getWritePointer (0), temp2.getWritePointer (1) };
        juce::FloatVectorOperations::copy (dry[0], work[0], n);
        juce::FloatVectorOperations::copy (dry[1], work[1], n);
        ins.bypassDelay->process (dry, 2, n, ins.latency);
    }
    if (ins.processor != nullptr)
        ins.processor->process (work, 2, n, ctx);
}

void CompiledGraph::runInserts (std::vector<Ins>& inserts, float* const* work, int n, const ProcessContext& ctx, bool liveIn, Node* node) noexcept
{
    for (auto& ins : inserts)
    {
        if (liveIn && ins.latency > monitorLatencyLimit)
            continue; // the low-latency monitor path skips slow inserts (Spec 3)
        if (node == nullptr || (ins.bypassAuto < 0 && ins.paramAutos.empty()))
        {
            runInsert (ins, work, n, ctx, liveIn);
            continue;
        }
        // Spec 18: a bypass lane decides at the block start; parameter lanes every 32 samples for
        // built-ins (each piece processed with its values), once per block for VST3.
        bool bypassed = ins.bypass->load (std::memory_order_relaxed);
        if (ins.bypassAuto >= 0)
        {
            const double v = autoValue (node->autos[(size_t) ins.bypassAuto], ctx.position);
            if (! std::isnan (v)) bypassed = v >= 0.5;
        }
        if (bypassed)
        {
            if (! liveIn && ins.bypassDelay != nullptr)
                ins.bypassDelay->process (work, 2, n, ins.latency);
            continue;
        }
        const int step = ins.subBlocks ? 32 : n;
        for (int o = 0; o < n; o += step)
        {
            const int len = juce::jmin (step, n - o);
            for (int a : ins.paramAutos)
            {
                auto& au = node->autos[(size_t) a];
                const double v = autoValue (au, ctx.position + o);
                if (! std::isnan (v)) ins.processor->setAutomatedValue (au.info->paramIndex, v);
            }
            float* piece[2] { work[0] + o, work[1] + o };
            auto c = ctx;
            c.position = ctx.position + o;
            // runInsert checks the slot's own bypass; the lane already decided, so skip that.
            if (ins.bypassDelay != nullptr && ! liveIn)
            {
                float* dry[2] { temp2.getWritePointer (0), temp2.getWritePointer (1) };
                juce::FloatVectorOperations::copy (dry[0], piece[0], len);
                juce::FloatVectorOperations::copy (dry[1], piece[1], len);
                ins.bypassDelay->process (dry, 2, len, ins.latency);
            }
            ins.processor->process (piece, 2, len, c);
        }
    }
}

double CompiledGraph::autoValue (Auto& a, juce::int64 pos) noexcept
{
    double v = autom::valueAt (*a.info->lane, (double) pos * input.snapshot->ticksPerSample);
    auto& o = *a.live;
    if (o.active.load (std::memory_order_relaxed))
    {
        o.wasActive = true;
        o.last = o.value.load (std::memory_order_relaxed);
        return o.last;
    }
    if (o.wasActive)
    {
        o.wasActive = false;
        o.releasedAt = pos;
        o.glideFrom = o.last;
        o.glideLength = o.glideSamples.load (std::memory_order_relaxed);
    }
    if (o.glideLength > 0 && pos >= o.releasedAt && pos < o.releasedAt + o.glideLength && ! std::isnan (v))
    {
        const double x = (double) (pos - o.releasedAt) / (double) o.glideLength;
        v = o.glideFrom + (v - o.glideFrom) * x;
    }
    return v;
}

void CompiledGraph::gainsAt (Node& node, juce::int64 pos, float& tl, float& tr, bool& muted) noexcept
{
    auto& st = *node.state;
    bool m = st.mute.load (std::memory_order_relaxed);
    float g = st.fader.load (std::memory_order_relaxed);
    float pan = st.pan.load (std::memory_order_relaxed);
    if (node.muteAuto >= 0)
        if (const double v = autoValue (node.autos[(size_t) node.muteAuto], pos); ! std::isnan (v)) m = v >= 0.5;
    if (node.faderAuto >= 0)
        if (const double v = autoValue (node.autos[(size_t) node.faderAuto], pos); ! std::isnan (v))
            g = v <= autom::silenceDb + 0.01 ? 0.0f : juce::Decibels::decibelsToGain ((float) v, -200.0f);
    if (node.panAuto >= 0)
        if (const double v = autoValue (node.autos[(size_t) node.panAuto], pos); ! std::isnan (v))
            pan = (float) juce::jlimit (-1.0, 1.0, v);
    muted = m || st.soloMuted.load (std::memory_order_relaxed);
    if (muted) g = 0.0f;
    if (node.info->monoPanLaw)
    {
        const float theta = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f; // -3 dB at centre
        tl = g * std::cos (theta);
        tr = g * std::sin (theta);
    }
    else
    {
        tl = g * juce::jmin (1.0f, 1.0f - pan);
        tr = g * juce::jmin (1.0f, 1.0f + pan);
    }
}

void CompiledGraph::renderChains (Node& node, const BlockInfo& b, EngineStats& stats) noexcept
{
    // Spec 17: gain (already in the stream), then the clip's slots 1 to 4, mixed into the track
    // before its inserts. A chain runs only while its clip or its tail plays.
    const int n = b.numSamples;
    const auto& snap = *input.snapshot;
    const bool loopOn = snap.loopEnabled && snap.loopEnd > snap.loopStart;
    const float quiet = 3.1623e-5f; // -90 dB
    const int quietHold = (int) (0.05 * snap.sampleRate);
    float* fx[2] { chainBuffer.getWritePointer (0), chainBuffer.getWritePointer (1) };
    for (auto& c : node.chains)
    {
        auto& st = *c.state;
        const auto read = chainReadPos (c, b.pos);
        if (! b.playing)
        {
            c.stream->isPrimedAt (read); // cue it where play will start
            st.running = false;
            continue;
        }
        // The stream is read every block, so it never has to seek when its clip comes up.
        const int missing = c.stream->render (fx, n, read, loopOn, snap.loopStart, snap.loopEnd);
        if (missing > 0)
        {
            stats.underrunEvents.fetch_add (1, std::memory_order_relaxed);
            stats.underrunFrames.fetch_add ((uint64_t) missing, std::memory_order_relaxed);
        }
        const auto blockEnd = b.pos + n;
        const bool inClip = blockEnd + c.latency > c.info->start && b.pos < c.info->end;
        if (b.discontinuity && st.running)
        {
            st.running = false; // a locate or loop wrap: the old tail is not this place's sound
            for (auto& ins : c.inserts)
                if (ins.processor != nullptr) ins.processor->allNotesOff();
        }
        if (inClip)
        {
            if (! st.running)
                for (auto& ins : c.inserts)
                    if (ins.processor != nullptr) ins.processor->allNotesOff();
            st.running = true;
            st.quietSamples = 0;
        }
        else if (st.running && (b.pos >= c.tailEnd || b.pos < c.info->start))
            st.running = false;
        if (! st.running) continue;

        ProcessContext ctx;
        ctx.playing = true;
        ctx.position = read;
        ctx.bpm = snap.bpm;
        ctx.beatsPerBar = snap.beatsPerBar;
        ctx.sampleRate = snap.sampleRate;
        runInserts (c.inserts, fx, n, ctx, false);

        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const auto t = b.pos + i;
            if (t >= c.tailEnd) { fx[0][i] = fx[1][i] = 0.0f; continue; } // "Cut tail" or the 5 s limit
            node.in[0][i] += fx[0][i];
            node.in[1][i] += fx[1][i];
            if (t >= c.info->end) peak = juce::jmax (peak, std::abs (fx[0][i]), std::abs (fx[1][i]));
        }
        if (! inClip)
        {
            st.quietSamples = peak < quiet ? st.quietSamples + n : 0;
            if (st.quietSamples >= quietHold)
                st.running = false; // the tail has died away
        }
    }
}

void CompiledGraph::scheduleNotes (Node& node, const BlockInfo& b) noexcept
{
    auto& st = *node.state;
    auto& midi = st.midi;
    midi.clear();

    auto noteOff = [&] (int idx, int offset)
    {
        const auto& a = st.active[(size_t) idx];
        const juce::uint8 msg[3] { (juce::uint8) (0x80 | ((a.channel - 1) & 15)), (juce::uint8) a.note, 0 };
        midi.addEvent (msg, 3, offset);
        st.active[(size_t) idx] = st.active[(size_t) (st.numActive - 1)];
        --st.numActive;
    };

    if (b.discontinuity || ! b.playing)
        while (st.numActive > 0)
            noteOff (st.numActive - 1, 0);

    juce::uint32 packed = 0;
    while (st.liveMidi.pop (packed))
    {
        const juce::uint8 msg[3] { (juce::uint8) (packed & 0xff), (juce::uint8) ((packed >> 8) & 0xff), (juce::uint8) ((packed >> 16) & 0xff) };
        const int len = juce::MidiMessage::getMessageLengthFromFirstByte (msg[0]);
        midi.addEvent (msg, juce::jlimit (1, 3, len), 0);
    }

    if (! b.playing) return;

    const auto end = b.pos + b.numSamples;
    auto releaseUpTo = [&] (juce::int64 t)
    {
        for (int i = st.numActive - 1; i >= 0; --i)
            if (st.active[(size_t) i].off <= t)
                noteOff (i, (int) juce::jlimit<juce::int64> (0, b.numSamples - 1, st.active[(size_t) i].off - b.pos));
    };

    const auto& notes = node.info->notes;
    auto it = std::lower_bound (notes.begin(), notes.end(), b.pos, [] (const NoteEvent& e, juce::int64 p) { return e.time < p; });
    for (; it != notes.end() && it->time < end; ++it)
    {
        releaseUpTo (it->time);
        const int offset = (int) (it->time - b.pos);
        for (int i = st.numActive - 1; i >= 0; --i) // retrigger: end the ringing copy first
            if (st.active[(size_t) i].channel == it->channel && st.active[(size_t) i].note == it->note)
                noteOff (i, offset);
        const juce::uint8 on[3] { (juce::uint8) (0x90 | ((it->channel - 1) & 15)), (juce::uint8) it->note, (juce::uint8) it->velocity };
        midi.addEvent (on, 3, offset);
        if (st.numActive < (int) st.active.size())
            st.active[(size_t) st.numActive++] = { it->time + it->length, it->channel, it->note };
    }
    releaseUpTo (end - 1);
}

void CompiledGraph::renderSource (Node& node, const BlockInfo& b, EngineStats& stats, bool liveInput) noexcept
{
    const int n = b.numSamples;
    float* const* work = node.in;
    auto& st = *node.state;
    const auto& snap = *input.snapshot;
    const bool loopOn = snap.loopEnabled && snap.loopEnd > snap.loopStart;

    if (liveInput)
    {
        const auto& info = *node.info;
        for (int c = 0; c < 2; ++c)
        {
            const int ch = info.inputFirst + (info.inputChannels > 1 ? c : 0);
            const float* src = ch >= 0 && ch < b.numInputs ? b.inputs[ch] : nullptr;
            if (src != nullptr) juce::FloatVectorOperations::copy (work[c], src, n);
            else                juce::FloatVectorOperations::clear (work[c], n);
        }
    }
    else if (node.stream != nullptr)
    {
        if (b.playing)
        {
            const int missing = node.stream->render (work, n, b.pos, loopOn, snap.loopStart, snap.loopEnd);
            if (missing > 0)
            {
                stats.underrunEvents.fetch_add (1, std::memory_order_relaxed);
                stats.underrunFrames.fetch_add ((uint64_t) missing, std::memory_order_relaxed);
            }

            // The track's audio changed under the playhead: crossfade from the old stream (5 ms).
            if (node.stream != st.lastStream)
            {
                st.streamFade = (st.lastStream != nullptr && node.previousStream == st.lastStream) ? streamFadeLength : 0;
                st.lastStream = node.stream;
            }
            if (st.streamFade > 0 && node.previousStream != nullptr)
            {
                float* old[2] { temp2.getWritePointer (0), temp2.getWritePointer (1) };
                node.previousStream->render (old, n, b.pos, loopOn, snap.loopStart, snap.loopEnd);
                for (int i = 0; i < n && st.streamFade > 0; ++i, --st.streamFade)
                {
                    const float x = (float) st.streamFade / (float) streamFadeLength; // 1 -> 0
                    for (int c = 0; c < 2; ++c)
                        work[c][i] = work[c][i] * (1.0f - x) + old[c][i] * x;
                }
            }
        }
        else
        {
            node.stream->isPrimedAt (b.pos); // cue the stream where play will start
            st.lastStream = node.stream;
            st.streamFade = 0;
        }
    }
    if (! liveInput && ! node.chains.empty())
        renderChains (node, b, stats);

    if (node.instrument != nullptr || ! node.info->notes.empty() || st.numActive > 0)
    {
        scheduleNotes (node, b);
        if (node.instrument != nullptr)
        {
            ProcessContext ctx;
            ctx.midi = &st.midi;
            ctx.playing = b.playing;
            ctx.position = b.pos;
            ctx.bpm = snapshot().bpm;
            ctx.beatsPerBar = snapshot().beatsPerBar;
            ctx.sampleRate = snapshot().sampleRate;
            for (int a : node.instrumentAutos) // Spec 18: Talent Show's two, once per block
            {
                auto& au = node.autos[(size_t) a];
                if (const double v = autoValue (au, b.pos); ! std::isnan (v))
                    node.instrument->setAutomatedValue (au.info->paramIndex, v);
            }
            node.instrument->process (work, 2, n, ctx);
        }
    }
}

void CompiledGraph::addCountIn (const BlockInfo& b, float* const* outs, int numOuts) noexcept
{
    // The same click as the metronome, on the count-in's own beats (Spec 16), whatever the
    // metronome switch says.
    const auto& snap = *input.snapshot;
    const double spb = 60.0 * snap.sampleRate / juce::jmax (1.0, snap.bpm);
    const int len = (int) (0.015 * snap.sampleRate);
    const auto at = b.countInPos;
    // Accents count back from the end, so a count-in that is not whole bars still leads into beat 1.
    const auto beats = (juce::int64) std::llround ((double) b.countInTotal / spb);
    const auto lo = (juce::int64) std::floor ((double) (at - len) / spb);
    for (auto k = juce::jmax<juce::int64> (0, lo); (double) k * spb < (double) (at + b.numSamples); ++k)
    {
        const auto beat = (juce::int64) std::llround ((double) k * spb);
        const bool accent = snap.beatsPerBar > 0 && ((beats - k) % snap.beatsPerBar) == 0;
        const double freq = accent ? 1500.0 : 1000.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const auto t = at + i - beat;
            if (t < 0 || t >= len) continue;
            const double env = std::exp (-(double) t / (0.003 * snap.sampleRate));
            const float v = b.metronomeGain * (float) (env * std::sin (juce::MathConstants<double>::twoPi * freq * (double) t / snap.sampleRate));
            for (int first : { masterPhysFirst, cuePhysFirst })
            {
                if (first < 0) continue;
                for (int c = first; c < juce::jmin (numOuts, first + 2); ++c)
                    outs[c][i] += v;
                if (first == cuePhysFirst && cuePhysFirst == masterPhysFirst) break;
            }
        }
    }
}

void CompiledGraph::addMetronome (const BlockInfo& b, float* const* outs, int numOuts) noexcept
{
    const auto& snap = *input.snapshot;
    const double spb = 60.0 * snap.sampleRate / juce::jmax (1.0, snap.bpm);
    const int len = (int) (0.015 * snap.sampleRate);
    // The listener hears timeline position pos - L_mix right now; click on the beats they hear.
    const auto heard = b.pos - physLatency;
    const auto lo = (juce::int64) std::floor ((double) (heard - len) / spb);
    for (auto k = juce::jmax<juce::int64> (0, lo); (double) k * spb < (double) (heard + b.numSamples); ++k)
    {
        const auto beat = (juce::int64) std::llround ((double) k * spb);
        const bool accent = snap.beatsPerBar > 0 && (k % snap.beatsPerBar) == 0;
        const double freq = accent ? 1500.0 : 1000.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const auto t = heard + i - beat;
            if (t < 0 || t >= len) continue;
            const double env = std::exp (-(double) t / (0.003 * snap.sampleRate));
            const float v = b.metronomeGain * (float) (env * std::sin (juce::MathConstants<double>::twoPi * freq * (double) t / snap.sampleRate));
            for (int first : { masterPhysFirst, cuePhysFirst })
            {
                if (first < 0) continue;
                for (int c = first; c < juce::jmin (numOuts, first + 2); ++c)
                    outs[c][i] += v;
                if (first == cuePhysFirst && cuePhysFirst == masterPhysFirst) break;
            }
        }
    }
}

void CompiledGraph::process (const BlockInfo& b, float* const* outputs, int numOutputs, EngineStats& stats) noexcept
{
    const int n = juce::jmin (b.numSamples, temp.getNumSamples());
    BlockInfo blk = b;
    blk.numSamples = n;

    for (auto& node : nodes)
    {
        juce::FloatVectorOperations::clear (node.in[0], n);
        juce::FloatVectorOperations::clear (node.in[1], n);
        if (node.side[0] != nullptr)
        {
            juce::FloatVectorOperations::clear (node.side[0], n);
            juce::FloatVectorOperations::clear (node.side[1], n);
        }
    }
    const int outs = outBuffer.getNumChannels();
    outBuffer.clear (0, n);
    monitorBuffer.clear (0, n);
    float* const* phys = outBuffer.getArrayOfWritePointers();
    float* const* mon = monitorBuffer.getArrayOfWritePointers();

    for (auto& node : nodes)
    {
        auto& st = *node.state;
        const auto& info = *node.info;
        float* const* work = node.in;

        if (node.removing && st.fade <= 0.0f)
        {
            st.fadedOut.store (true, std::memory_order_release);
            continue;
        }

        // Spec 4 monitor table: what an armed track plays right now.
        bool liveIn = false, silent = false;
        if (node.liveCapable)
        {
            switch (info.monitor)
            {
                case Monitor::on:       liveIn = true; break;
                case Monitor::off:      silent = ! b.playing || b.punchedIn; break;
                case Monitor::autoMode: liveIn = ! b.playing || b.punchedIn; break;
            }
        }

        if (! info.isBus())
            renderSource (node, blk, stats, liveIn);
        if (silent)
        {
            juce::FloatVectorOperations::clear (work[0], n);
            juce::FloatVectorOperations::clear (work[1], n);
        }

        ProcessContext ctx;
        ctx.playing = b.playing;
        ctx.position = b.pos;
        ctx.bpm = snapshot().bpm;
        ctx.beatsPerBar = snapshot().beatsPerBar;
        ctx.sampleRate = snapshot().sampleRate;
        ctx.sidechain = node.side[0] != nullptr ? node.side : nullptr;
        runInserts (node.inserts, work, n, ctx, liveIn, node.autos.empty() ? nullptr : &node);

        // Appear / disappear fade (Spec 3: 5 ms), applied to everything the track sends on.
        const float fadeTarget = node.removing ? 0.0f : 1.0f;
        if (! juce::exactlyEqual (st.fade, fadeTarget))
        {
            float f = st.fade;
            for (int i = 0; i < n; ++i)
            {
                f = f < fadeTarget ? juce::jmin (fadeTarget, f + fadeStep) : juce::jmax (fadeTarget, f - fadeStep);
                work[0][i] *= f;
                work[1][i] *= f;
            }
            st.fade = f;
        }

        float blockL = 0, blockR = 0;
        bool muted = false;
        gainsAt (node, b.pos, blockL, blockR, muted);
        const bool autoGains = node.faderAuto >= 0 || node.panAuto >= 0 || node.muteAuto >= 0;

        // A send's level: its lane (Spec 18) or its knob, as a start and end for the block.
        auto sendLevel = [&] (const Edge& e, juce::int64 at) -> float
        {
            if (e.levelAuto >= 0)
                if (const double v = autoValue (node.autos[(size_t) e.levelAuto], at); ! std::isnan (v))
                    return v <= autom::silenceDb + 0.01 ? 0.0f : juce::Decibels::decibelsToGain ((float) v, -200.0f);
            return e.level != nullptr ? e.level->load (std::memory_order_relaxed) : e.fixedLevel;
        };

        auto sendEdge = [&] (const Edge& e, const float* const* src, float level, bool addToTarget, float levelEnd = -1.0f)
        {
            float* t[2] { temp.getWritePointer (0), temp.getWritePointer (1) };
            const bool ramp = levelEnd >= 0.0f && ! juce::exactlyEqual (level, levelEnd);
            for (int c = 0; c < 2; ++c)
            {
                if (addToTarget && ramp)
                {
                    const float d = (levelEnd - level) / (float) juce::jmax (1, n);
                    for (int i = 0; i < n; ++i) t[c][i] = src[c][i] * (level + d * (float) (i + 1));
                }
                else if (addToTarget && ! juce::exactlyEqual (level, 0.0f))
                    juce::FloatVectorOperations::copyWithMultiply (t[c], src[c], level, n);
                else
                    juce::FloatVectorOperations::clear (t[c], n);
            }
            if (e.delay != nullptr)
                e.delay->process (t, 2, n, e.delaySamples);
            if (e.target >= 0)
            {
                auto& dst = nodes[(size_t) e.target];
                float* const* d = e.sidechain ? dst.side : dst.in;
                if (d[0] == nullptr) return;
                juce::FloatVectorOperations::add (d[0], t[0], n);
                juce::FloatVectorOperations::add (d[1], t[1], n);
            }
            else
            {
                const int first = e.physFirst;
                if (first < 0) return;   // no output
                if (e.physCount == 1)
                {
                    if (first < outs)
                        for (int i = 0; i < n; ++i)
                            phys[first][i] += 0.5f * (t[0][i] + t[1][i]);
                }
                else
                    for (int c = 0; c < 2; ++c)
                        if (first + c < outs)
                            juce::FloatVectorOperations::add (phys[first + c], t[c], n);
            }
        };

        // Pre-fader sends (cue mixes): straight to the headphones when the input is live (Spec 3).
        for (auto& e : node.edges)
        {
            if (&e == &node.edges.front() || ! e.preFader) continue;
            const float level = muted ? 0.0f : sendLevel (e, b.pos);
            const float levelEnd = muted ? 0.0f : (e.levelAuto >= 0 ? sendLevel (e, b.pos + n) : level);
            if (liveIn && e.toCue && node.cueFinalPhysFirst >= 0)
            {
                for (int c = 0; c < 2; ++c)
                    if (node.cueFinalPhysFirst + c < outs)
                        juce::FloatVectorOperations::addWithMultiply (mon[node.cueFinalPhysFirst + c], work[c], level, n);
                sendEdge (e, work, 0.0f, false);
            }
            else
                sendEdge (e, work, level, true, levelEnd);
        }

        // Fader, pan, mute and solo: smoothed over the block so a move never clicks. Automated
        // gains (Spec 18) are worked out every 32 samples and ramped between.
        {
            if (! st.gainsValid) { st.gainL = blockL; st.gainR = blockR; st.gainsValid = true; }
            const int step = autoGains ? 32 : n;
            for (int o = 0; o < n; o += step)
            {
                const int len = juce::jmin (step, n - o);
                float tl = blockL, tr = blockR;
                if (autoGains) { bool m = false; gainsAt (node, b.pos + o + len, tl, tr, m); }
                if (juce::exactlyEqual (st.gainL, tl) && juce::exactlyEqual (st.gainR, tr))
                {
                    juce::FloatVectorOperations::multiply (work[0] + o, tl, len);
                    juce::FloatVectorOperations::multiply (work[1] + o, tr, len);
                }
                else
                {
                    const float dl = (tl - st.gainL) / (float) len, dr = (tr - st.gainR) / (float) len;
                    float gl = st.gainL, gr = st.gainR;
                    for (int i = o; i < o + len; ++i)
                    {
                        gl += dl; gr += dr;
                        work[0][i] *= gl;
                        work[1][i] *= gr;
                    }
                    st.gainL = tl; st.gainR = tr;
                }
            }
        }

        // Post-fader sends, then the main output.
        for (auto& e : node.edges)
        {
            if (&e == &node.edges.front() || e.preFader) continue;
            sendEdge (e, work, sendLevel (e, b.pos), true, e.levelAuto >= 0 ? sendLevel (e, b.pos + n) : -1.0f);
        }
        const auto& mainEdge = node.edges.front();
        if (liveIn)
        {
            // Monitor path: straight to where the track's audio leaves the graph, no compensation.
            for (int c = 0; c < 2; ++c)
                if (node.finalPhysFirst + c < outs)
                    juce::FloatVectorOperations::add (mon[node.finalPhysFirst + c], work[c], n);
            sendEdge (mainEdge, work, 0.0f, false); // keeps the compensation line flowing
        }
        else
            sendEdge (mainEdge, work, 1.0f, true);

        // Meter (Spec 3: atomics, read and decayed by the UI).
        const auto rl = juce::FloatVectorOperations::findMinAndMax (work[0], n);
        const auto rr = juce::FloatVectorOperations::findMinAndMax (work[1], n);
        const float pl = juce::jmax (-rl.getStart(), rl.getEnd()), pr = juce::jmax (-rr.getStart(), rr.getEnd());
        if (pl > st.peakL.load (std::memory_order_relaxed)) st.peakL.store (pl, std::memory_order_relaxed);
        if (pr > st.peakR.load (std::memory_order_relaxed)) st.peakR.store (pr, std::memory_order_relaxed);
        if (n > 0)
        {
            float sl = 0.0f, sr = 0.0f;
            for (int i = 0; i < n; ++i) { sl += work[0][i] * work[0][i]; sr += work[1][i] * work[1][i]; }
            const float ql = std::sqrt (sl / (float) n), qr = std::sqrt (sr / (float) n);
            if (ql > st.rmsL.load (std::memory_order_relaxed)) st.rmsL.store (ql, std::memory_order_relaxed);
            if (qr > st.rmsR.load (std::memory_order_relaxed)) st.rmsR.store (qr, std::memory_order_relaxed);
        }
    }

    if (b.metronome && b.playing)
        addMetronome (blk, phys, outs);
    if (b.countIn)
        addCountIn (blk, phys, outs);

    for (int c = 0; c < outs; ++c)
        juce::FloatVectorOperations::add (phys[c], mon[c], n);

    float peak = 0.0f;
    for (int c = 0; c < numOutputs; ++c)
    {
        if (outputs[c] == nullptr) continue;
        if (c < outs) juce::FloatVectorOperations::copy (outputs[c], phys[c], n);
        else          juce::FloatVectorOperations::clear (outputs[c], n);
    }
    for (int c = masterPhysFirst; c < juce::jmin (outs, masterPhysFirst + 2); ++c)
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (phys[c], n);
        peak = juce::jmax (peak, -r.getStart(), r.getEnd());
    }
    if (peak > stats.masterPeak.load (std::memory_order_relaxed))
        stats.masterPeak.store (peak, std::memory_order_relaxed);

    // Master tap for the loudness and true-peak meters (Spec 10): what leaves the master, after
    // Honor Roll. When the UI falls behind the newest audio is dropped, never waited for.
    if (stats.masterTap.capacityFrames() > 0 && masterPhysFirst + 1 < outs)
    {
        const float* tap[2] { phys[masterPhysFirst], phys[masterPhysFirst + 1] };
        stats.masterTap.write (tap, 2, juce::jmin (n, stats.masterTap.freeSpace()));
    }
}
} // namespace campus::engine
