// LKA Campus engine: the audio-thread core, the graph builder and the engine facade. AGPLv3.
#include "Engine.h"
#include "RtCheck.h"
#include <cmath>
#include <set>

namespace campus::engine
{
namespace
{
float levelToGain (const juce::var& v)
{
    if (v.isString()) return 0.0f; // "-inf" (Spec 2 writes -inf as a string)
    const double db = (double) v;
    return db <= -150.0 || std::isinf (db) ? 0.0f : (float) juce::Decibels::decibelsToGain (db, -150.0);
}
} // namespace

//==============================================================================
EngineCore::EngineCore() { rec.setCaptureBuffer (&capture); }

EngineCore::~EngineCore()
{
    dropCurrentGraph();
    if (auto* p = pending.exchange (nullptr))
        delete p;
    collectGarbage();
}

void EngineCore::prepare (double sampleRate, int maxBlockSize, int numInputs, int numOutputs)
{
    dropCurrentGraph();
    rate.store (sampleRate);
    maxBlock.store (maxBlockSize);
    inputs.store (numInputs);
    outputs.store (numOutputs);
    configSerial.fetch_add (1);
    rec.prepare (sampleRate, numInputs);
    capture.prepare (sampleRate, numInputs);
    stats.masterTap.allocate (2, juce::jmax (4096, (int) sampleRate));   // 1 s
    playing.store (false);
    starting.store (false);
    punchedIn.store (false);
    writingPass.store (false);
    punchInAt = punchOutAt = stopAt = -1;
    punchInAhead.store (false);
    stopAhead.store (false);
    beginPreroll = -1;
    pendingDiscontinuity = true;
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
    preview.collect();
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

void EngineCore::stopNow (juce::int64 pos, bool discard) noexcept
{
    countInLeft.store (0);
    countInPending = 0;
    if (punchedIn.load())
    {
        rec.mark (PassMark::Kind::punchOut, pos);
        punchedIn.store (false);
    }
    if (rec.isWriting())
        rec.endAudio (discard);
    writingPass.store (false);
    playing.store (false);
    starting.store (false);
    punchInAt = punchOutAt = stopAt = -1;
    punchInAhead.store (false);
    stopAhead.store (false);
    if (beginPreroll >= 0)
    {
        // Stopped before it started: the pass never wrote, so close it as empty.
        rec.beginAudio (pos, 0);
        rec.endAudio (discard);
        beginPreroll = -1;
    }
}

void EngineCore::startPendingPass (juce::int64 pos) noexcept
{
    if (beginPreroll < 0) return;
    rec.beginAudio (pos, beginPreroll);
    writingPass.store (rec.isWriting());
    if (beginPunch && rec.isWriting())
    {
        rec.mark (PassMark::Kind::punchIn, pos);
        punchedIn.store (true);
    }
    beginPreroll = -1;
    beginPunch = false;
}

void EngineCore::applyCommand (const TransportCommand& c, juce::int64& pos, bool& discontinuity) noexcept
{
    switch (c.type)
    {
        case TransportCommand::Type::play:
            if (! playing.load() && ! starting.load())
            {
                starting.store (true);
                startWaited = 0;
            }
            break;
        case TransportCommand::Type::stop:
            stopNow (pos, false);
            discontinuity = true;
            break;
        case TransportCommand::Type::discardPass:
            stopNow (pos, true);
            discontinuity = true;
            break;
        case TransportCommand::Type::locate:
            if (rec.isWriting() && playing.load())
                rec.mark (PassMark::Kind::jump, juce::jmax<juce::int64> (0, c.a));
            pos = juce::jmax<juce::int64> (0, c.a);
            discontinuity = true;
            break;
        case TransportCommand::Type::beginPass:
            // The file starts when the transport does, so its frames map straight onto the timeline.
            beginPreroll = (int) c.a;
            beginPunch = c.b != 0;
            if (playing.load())
                startPendingPass (pos);
            break;
        case TransportCommand::Type::punchIn:
            if (rec.isWriting() && ! punchedIn.load())
            {
                rec.mark (PassMark::Kind::punchIn, pos);
                punchedIn.store (true);
            }
            break;
        case TransportCommand::Type::punchOut:
            if (punchedIn.load())
            {
                rec.mark (PassMark::Kind::punchOut, pos);
                punchedIn.store (false);
            }
            break;
        case TransportCommand::Type::countIn:
            countInPending = juce::jmax<juce::int64> (0, c.a);
            break;
        case TransportCommand::Type::schedule:
            punchInAt = c.a;
            punchOutAt = c.b;
            stopAt = c.c;
            punchInAhead.store (punchInAt >= 0);
            stopAhead.store (stopAt >= 0);
            break;
    }
}

void EngineCore::process (const float* const* in, int numIn, float* const* out, int numOut, int n) noexcept
{
    rt::AudioThreadScope audioScope;
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks(); // measurement only

    // Pick up a new graph between blocks; hand the old one back (Spec 3 step 4).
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

    juce::int64 pos = position.load();
    bool disc = pendingDiscontinuity;
    pendingDiscontinuity = false;
    TransportCommand cmd;
    while (commands.pop (cmd))
        applyCommand (cmd, pos, disc);

    // The loop the disk reader follows comes from the graph's snapshot (song loop, or the pattern loop).
    bool loopOn = false;
    juce::int64 loopStart = 0, loopEnd = 0;
    if (current != nullptr)
    {
        const auto& snap = current->snapshot();
        loopOn = snap.loopEnabled && snap.loopEnd > snap.loopStart;
        loopStart = snap.loopStart;
        loopEnd = snap.loopEnd;
    }

    // Starting: wait (briefly) until every clip stream has audio ready from here (Spec 3).
    bool play = playing.load();
    if (starting.load())
    {
        const bool ready = current == nullptr || current->isPrimedAt (pos);
        const bool timedOut = (double) startWaited * n >= startTimeoutMs.load() * 0.001 * juce::jmax (1.0, rate.load());
        if (ready || timedOut)
        {
            starting.store (false);
            playing.store (true);
            play = true;
            disc = true;
            countInTotal = countInPending;
            countInLeft.store (countInPending);
            countInPending = 0;
            startPendingPass (pos);
        }
        else
        {
            ++startWaited;
            stats.startWaitBlocks.fetch_add (1);
        }
    }

    const int block = juce::jmax (1, maxBlock.load());
    for (int done = 0; done < n;)
    {
        int len = juce::jmin (block, n - done);
        if (play && countInLeft.load() <= 0)
        {
            // Events at this exact sample (Spec 4: punches and the selection's end are sample-exact).
            if (punchInAt >= 0 && pos == punchInAt)
            {
                if (rec.isWriting() && ! punchedIn.load())
                {
                    rec.mark (PassMark::Kind::punchIn, pos);
                    punchedIn.store (true);
                }
                punchInAt = -1;
                punchInAhead.store (false);
            }
            if (punchOutAt >= 0 && pos == punchOutAt)
            {
                if (punchedIn.load())
                {
                    rec.mark (PassMark::Kind::punchOut, pos);
                    punchedIn.store (false);
                }
                punchOutAt = -1;
            }
            if (stopAt >= 0 && pos == stopAt)
            {
                stopNow (pos, false);
                play = false;
                disc = true;
            }
        }
        // Count-in (Spec 16): clicks only, the position holds still.
        const auto countLeft = play ? countInLeft.load() : 0;
        const bool counting = countLeft > 0;
        if (counting) len = (int) juce::jmin<juce::int64> (len, countLeft);
        if (play && ! counting)
        {
            auto limit = [&] (juce::int64 at) { if (at > pos && at - pos < len) len = (int) (at - pos); };
            limit (punchInAt);
            limit (punchOutAt);
            limit (stopAt);
            if (loopOn) limit (loopEnd);
        }

        std::array<const float*, Recorder::maxInputChannels> inSub {};
        const int numInSub = juce::jmin (numIn, Recorder::maxInputChannels);
        for (int i = 0; i < numInSub; ++i)
            inSub[(size_t) i] = in[i] != nullptr ? in[i] + done : nullptr;
        std::array<float*, 64> outSub {};
        const int numOutSub = juce::jmin (numOut, (int) outSub.size());
        for (int c = 0; c < numOutSub; ++c)
            outSub[(size_t) c] = out[c] != nullptr ? out[c] + done : nullptr;

        rec.capture (inSub.data(), numInSub, len);
        capture.push (inSub.data(), numInSub, len, pos, play && ! counting);
        if (play && ! counting && rec.isWriting())
            rec.write (inSub.data(), numInSub, len);

        if (current != nullptr)
        {
            BlockInfo b;
            b.pos = pos;
            b.numSamples = len;
            b.playing = play && ! counting;
            b.countIn = counting;
            b.countInPos = countInTotal - countLeft;
            b.countInTotal = countInTotal;
            b.punchedIn = punchedIn.load();
            b.discontinuity = disc;
            b.metronome = metronome.load();
            b.metronomeGain = metronomeGain.load();
            b.inputs = inSub.data();
            b.numInputs = numInSub;
            current->process (b, outSub.data(), numOutSub, stats);
        }
        else
        {
            for (int c = 0; c < numOutSub; ++c)
                if (outSub[(size_t) c] != nullptr)
                    juce::FloatVectorOperations::clear (outSub[(size_t) c], len);
        }
        preview.mix (outSub.data(), numOutSub, len, pos, play && ! counting);
        disc = false;

        if (counting)
        {
            countInLeft.store (countLeft - len);
            if (countLeft - len <= 0) disc = true;
        }
        else if (play)
        {
            pos += len;
            if (loopOn && pos == loopEnd)
            {
                pos = loopStart;
                disc = true;
                if (rec.isWriting())
                    rec.mark (PassMark::Kind::jump, pos);
            }
        }
        done += len;
    }
    for (int c = 64; c < numOut; ++c)
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], n);
    position.store (pos);
    pendingDiscontinuity = disc;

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
void GraphBuilder::submit (GraphInput input)
{
    if (! isThreadRunning())
    {
        build (std::move (input), true);
        return;
    }
    {
        const juce::ScopedLock sl (lock);
        latest = std::move (input);
        hasPending.store (true);
    }
    wake.signal();
}

void GraphBuilder::buildNow (GraphInput input)
{
    build (std::move (input), true);
}

void GraphBuilder::build (GraphInput input, bool waitForDisk)
{
    const juce::ScopedLock sl (buildLock); // compiling touches the tracks' shared delay lines
    if (engine.getMaxBlock() <= 0) return;
    if (waitForDisk)
    {
        // New streams fill from the play position before the graph that plays them goes live,
        // so an edit during playback never leaves a hole.
        std::vector<std::shared_ptr<TrackStream>> fresh;
        for (auto& t : input.tracks)
            if (t.stream != nullptr && t.stream->framesReady() < t.stream->primeTarget())
                fresh.push_back (t.stream);
        if (! fresh.empty())
            disk.waitUntilPrimed (fresh, 500);
    }
    auto g = std::make_unique<CompiledGraph> (std::move (input), engine.getMaxBlock(), juce::jmax (2, engine.getNumOutputs()),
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
        std::optional<GraphInput> input;
        {
            const juce::ScopedLock sl (lock);
            input.swap (latest);
            hasPending.store (false);
        }
        if (input.has_value())
            build (std::move (*input), true);
        building.store (false);
    }
}

//==============================================================================
Engine::Engine (ProcessorFactory f) : factory (std::move (f)) {}

Engine::~Engine()
{
    detach();
    stopThreads();
    engineCore.dropCurrentGraph();
    engineCore.collectGarbage();
}

void Engine::startThreads()
{
    disk.start();
    builder.start();
    engineCore.recorder().startWriterThread();
}

void Engine::stopThreads()
{
    builder.stop();
    disk.stop();
    engineCore.recorder().stopWriterThread();
}

void Engine::prepare (double sampleRate, int maxBlock, int numInputs, int numOutputs)
{
    engineCore.prepare (sampleRate, maxBlock, numInputs, numOutputs);
    deviceConfigured();
}

void Engine::deviceConfigured()
{
    for (auto& [id, slot] : slots)
        if (slot->processor != nullptr)
            slot->processor->prepare (engineCore.getSampleRate(), engineCore.getMaxBlock());
    streams.clear(); // ring sizes follow the device rate
    lastTracks.clear();
    if (doc != nullptr)
        rebuildNow();
}

void Engine::deviceStopped (const juce::String& deviceName)
{
    const bool wasRecording = engineCore.isWriting();
    engineCore.stopWithoutDevice();
    if (wasRecording && onProblem)
        onProblem ("Recording stopped: " + (deviceName.isNotEmpty() ? deviceName : juce::String ("the audio interface"))
                   + " stopped or was unplugged. The take up to that point is kept.");
}

void Engine::attach (SongDocument& d, const juce::File& songFolder)
{
    detach();
    doc = &d;
    folder = std::make_unique<SongFolder> (songFolder);
    chainedStructure = d.onStructureChanged;
    chainedParameter = d.onParameterChanged;
    d.onStructureChanged = [this]
    {
        if (chainedStructure) chainedStructure();
        songChanged();
    };
    d.onParameterChanged = [this] (const juce::ValueTree& node, const juce::Identifier& p)
    {
        if (chainedParameter) chainedParameter (node, p);
        parameterChanged (node, p);
    };
    streams.clear();
    lastTracks.clear();
    soloFlags.clear();
    options.currentPatterns.clear();
    options.listenTakes.clear();
    if (engineCore.getMaxBlock() > 0)
        rebuildNow();
    captureMaskFor.reset();
    updateCapture();
}

void Engine::detach()
{
    // Spec 19: the rolling capture files go when the song closes.
    engineCore.captureBuffer().setStorage ({}, 0.0);
    engineCore.captureBuffer().setChannels (0);
    captureMaskFor.reset();
    if (doc == nullptr) return;
    doc->onStructureChanged = chainedStructure;
    doc->onParameterChanged = chainedParameter;
    chainedStructure = nullptr;
    chainedParameter = nullptr;
    doc = nullptr;
}

void Engine::setListenTake (const juce::String& trackId, const juce::String& takeId)
{
    if (getListenTake (trackId) == takeId) return;
    if (takeId.isEmpty()) options.listenTakes.erase (trackId);
    else options.listenTakes[trackId] = takeId;
    songChanged();
}

juce::String Engine::getListenTake (const juce::String& trackId) const
{
    auto it = options.listenTakes.find (trackId);
    return it != options.listenTakes.end() ? it->second : juce::String();
}

void Engine::setCurrentPattern (const juce::String& trackId, const juce::String& patternId)
{
    options.currentPatterns[trackId] = patternId;
    songChanged();
}

void Engine::songChanged()
{
    if (! dirty)
        dirtySince = juce::Time::getMillisecondCounter();
    dirty = true;
}

std::shared_ptr<InsertSlot> Engine::slotFor (const InsertInfo& info)
{
    auto& s = slots[info.id];
    // Talent Show loads its pad sounds when it is made, so a changed sound (a sample dropped on
    // the step grid, Spec 6) makes a new one. The old one plays on until the graph swap.
    const auto padsJson = info.type == InsertType::talentShow
                              ? juce::JSON::toString (info.extra.getProperty ("pads", {}), true) : juce::String();
    // A VST3 slot that now names another plug-in (Replace with) gets a new processor too.
    if (s == nullptr || s->type != info.type || s->padsJson != padsJson || s->classId != info.classId)
    {
        s = std::make_shared<InsertSlot>();
        s->type = info.type;
        s->padsJson = padsJson;
        s->classId = info.classId;
        s->processor = factory ? factory (info) : nullptr;
        s->params = info.params;
        if (s->processor != nullptr && nonRealtime)
            s->processor->setNonRealtime (true);
        if (s->processor != nullptr && engineCore.getMaxBlock() > 0)
            s->processor->prepare (engineCore.getSampleRate(), engineCore.getMaxBlock());
    }
    s->bypass.store (info.bypass);
    return s;
}

GraphInput Engine::resolve (std::shared_ptr<const SessionSnapshot> snap)
{
    const auto previous = snapshot;
    GraphInput in;
    in.snapshot = snap;
    in.positionHint = engineCore.getPosition();
    files = std::make_shared<const std::vector<FileRef>> (snap->files);
    const double rate = engineCore.getSampleRate() > 0 ? engineCore.getSampleRate() : snap->sampleRate;

    // The disk reader follows this graph's loop from now on, so new streams prefetch across it.
    auto& loop = engineCore.diskLoop();
    loop.start.store (snap->loopStart);
    loop.end.store (snap->loopEnd);
    loop.enabled.store (snap->loopEnabled && snap->loopEnd > snap->loopStart);

    std::set<juce::String> trackIds, insertIds, sendIds, chainKeys, laneIds, automatedNow;
    for (auto& info : snap->tracks)
    {
        ResolvedTrack rt;
        rt.info = info;
        trackIds.insert (info.id);

        auto& st = trackStates[info.id];
        if (st == nullptr)
        {
            st = std::make_shared<TrackState> (info.id);
            st->midi.ensureSize (4096);
        }
        st->fader.store (info.fader);
        st->pan.store (info.pan);
        st->mute.store (info.mute);
        soloFlags[info.id] = info.solo;
        rt.state = st;

        if (info.instrument.has_value())
        {
            rt.instrument = slotFor (*info.instrument);
            insertIds.insert (info.instrument->id);
        }
        const bool live = info.armed && info.inputFirst >= 0 && info.inputChannels > 0;
        for (auto& ins : info.inserts)
        {
            rt.inserts.push_back (slotFor (ins));
            if (auto& p = rt.inserts.back()->processor)
                p->setLiveMonitoring (live);   // Spec 10: VStrip with 0 latency while armed
            insertIds.insert (ins.id);
        }
        for (auto& snd : info.sends)
        {
            auto& lvl = sendLevels[snd.id];
            if (lvl == nullptr) lvl = std::make_shared<std::atomic<float>> (snd.level);
            lvl->store (snd.level);
            rt.sendLevels.push_back (lvl);
            sendIds.insert (snd.id);
        }

        if (info.type == TrackType::audio || info.type == TrackType::vocal)
        {
            auto existing = streams.count (info.id) ? streams[info.id] : nullptr;
            // A track with nothing to play needs no stream, except for one graph after its last
            // clip went, so the old audio can crossfade out instead of cutting.
            const bool wasEmpty = existing == nullptr || existing->getRegions().empty();
            if (info.regions.empty() && wasEmpty)
                streams.erase (info.id);
            else if (existing != nullptr && existing->sameContent (info.regions, *files))
                rt.stream = existing;
            else
            {
                auto s = std::make_shared<TrackStream> (info.regions, files, rate);
                s->setInitialPosition (in.positionHint);
                disk.add (s);
                rt.stream = s;
                rt.previousStream = existing; // crossfaded out over 5 ms
                streams[info.id] = s;
            }
        }
        // Clip FX chains (Spec 17): their own stream and inserts each.
        for (auto& fx : info.clipFx)
        {
            ResolvedClipFx rc;
            const auto key = info.id + "/" + fx.id;
            chainKeys.insert (key);
            for (auto& ins : fx.inserts)
            {
                rc.inserts.push_back (slotFor (ins));
                insertIds.insert (ins.id);
            }
            auto& state = chainStates[key];
            if (state == nullptr) state = std::make_shared<ClipFxState>();
            rc.state = state;
            auto& existing = chainStreams[key];
            if (existing != nullptr && existing->sameContent (fx.regions, *files))
                rc.stream = existing;
            else
            {
                auto s = std::make_shared<TrackStream> (fx.regions, files, rate);
                s->setInitialPosition (in.positionHint);
                disk.add (s);
                existing = s;
                rc.stream = s;
            }
            rt.clipFx.push_back (std::move (rc));
        }
        // Automation (Spec 18): each lane's live-control override, and for insert parameters the
        // processor's index and range.
        for (auto& a : rt.info.automation)
        {
            auto& o = autoOverrides[a.id];
            if (o == nullptr) o = std::make_shared<AutoOverride>();
            rt.autoOverrides.push_back (o);
            laneIds.insert (a.id);
            if (a.target != AutoLaneInfo::Target::param) continue;
            automatedNow.insert (a.insertId + "\n" + a.paramId);
            std::shared_ptr<InsertSlot> slot;
            if (info.instrument && info.instrument->id == a.insertId) slot = rt.instrument;
            for (size_t k = 0; k < info.inserts.size() && k < rt.inserts.size(); ++k)
                if (info.inserts[k].id == a.insertId) slot = rt.inserts[k];
            if (slot == nullptr || slot->processor == nullptr) continue;
            a.paramIndex = slot->processor->automationIndex (a.paramId);
            if (a.paramIndex < 0) continue;
            auto lane = *a.lane;
            lane.range = slot->processor->automationRange (a.paramIndex);
            for (auto& c : lane.clips) autom::prepareClip (c, lane.range);
            a.lane = std::make_shared<const autom::Lane> (std::move (lane));
        }
        in.tracks.push_back (std::move (rt));
    }

    // Tracks that were deleted keep playing for one more graph while they fade out (Spec 3).
    const int masterIndex = [&] { for (size_t i = 0; i < snap->tracks.size(); ++i) if (snap->tracks[i].type == TrackType::master) return (int) i; return -1; }();
    for (auto& old : lastTracks)
    {
        if (trackIds.count (old.info.id) || old.state->fadedOut.load()) continue;
        ResolvedTrack ghost = old;
        ghost.removing = true;
        ghost.previousStream = nullptr;
        ghost.info.sends.clear();
        ghost.sendLevels.clear();
        juce::String targetId;
        if (previous != nullptr && old.info.output.track >= 0 && old.info.output.track < (int) previous->tracks.size())
            targetId = previous->tracks[(size_t) old.info.output.track].id;
        ghost.info.output = {};
        ghost.info.output.track = snap->indexOf (targetId);
        if (ghost.info.output.track < 0)
        {
            if (masterIndex >= 0) ghost.info.output = snap->tracks[(size_t) masterIndex].output;
            else ghost.info.output.firstChannel = 0;
        }
        trackIds.insert (old.info.id);
        in.tracks.push_back (std::move (ghost));
    }

    // Forget what nothing uses any more (the graphs that still use them keep them alive).
    for (auto it = trackStates.begin(); it != trackStates.end();)
        it = trackIds.count (it->first) ? std::next (it) : trackStates.erase (it);
    {
        std::map<juce::String, std::vector<LiveVoice>> voices;
        for (auto& info : snap->tracks)
            if (info.isVoice() && info.voiceOf < (int) snap->tracks.size())
                if (auto it = trackStates.find (info.id); it != trackStates.end())
                    voices[snap->tracks[(size_t) info.voiceOf].id].push_back ({ info.voiceChannel, info.voiceNote, it->second });
        liveVoices.swap (voices);   // the old ones are released here, on the message thread
    }
    // The MIDI keyboard's track may have been added (or removed) by this change.
    if (liveInputTrack.isNotEmpty()) setLiveInputTrack (liveInputTrack);
    for (auto it = slots.begin(); it != slots.end();)
        it = insertIds.count (it->first) ? std::next (it) : slots.erase (it);
    for (auto it = sendLevels.begin(); it != sendLevels.end();)
        it = sendIds.count (it->first) ? std::next (it) : sendLevels.erase (it);
    for (auto it = streams.begin(); it != streams.end();)
        it = snap->indexOf (it->first) >= 0 ? std::next (it) : streams.erase (it);
    for (auto it = chainStreams.begin(); it != chainStreams.end();)
        it = chainKeys.count (it->first) ? std::next (it) : chainStreams.erase (it);
    for (auto it = chainStates.begin(); it != chainStates.end();)
        it = chainKeys.count (it->first) ? std::next (it) : chainStates.erase (it);
    for (auto it = autoOverrides.begin(); it != autoOverrides.end();)
        it = laneIds.count (it->first) ? std::next (it) : autoOverrides.erase (it);
    for (auto it = soloFlags.begin(); it != soloFlags.end();)
        it = snap->indexOf (it->first) >= 0 ? std::next (it) : soloFlags.erase (it);

    // A parameter no lane drives any more goes back to the insert's own saved value (Spec 18).
    for (auto& key : lastAutomated)
    {
        if (automatedNow.count (key)) continue;
        const auto insertId = key.upToFirstOccurrenceOf ("\n", false, false);
        const auto paramId = key.fromFirstOccurrenceOf ("\n", false, false);
        auto it = slots.find (insertId);
        if (it == slots.end() || it->second->processor == nullptr) continue;
        auto& proc = *it->second->processor;
        double value = 0.0;
        bool found = false;
        for (auto& info : snap->tracks)
        {
            auto check = [&] (const InsertInfo& ins)
            {
                if (ins.id == insertId && ins.params.hasProperty (paramId)) { value = ins.params[juce::Identifier (paramId)]; found = true; }
            };
            for (auto& ins : info.inserts) check (ins);
            if (info.instrument) check (*info.instrument);
        }
        if (! found)
            if (const int index = proc.automationIndex (paramId); index >= 0) { value = proc.automationRange (index).def; found = true; }
        if (found) proc.setParameter (paramId, value);
    }
    lastAutomated = automatedNow;

    lastLatencies.clear();
    for (auto& [id, slot] : slots)
        lastLatencies[id] = slot->processor != nullptr ? slot->processor->latencySamples() : 0;

    snapshot = snap;
    lastTracks = in.tracks;
    updateSoloMutes();
    return in;
}

void Engine::setAutomationOverride (const juce::String& laneId, bool active, float value, int glideSamples)
{
    auto it = autoOverrides.find (laneId);
    if (it == autoOverrides.end())
    {
        if (! active) return;
        // The lane is not in a graph yet (it was just made, or was empty): it joins with the
        // next rebuild, already held.
        it = autoOverrides.emplace (laneId, std::make_shared<AutoOverride>()).first;
    }
    auto& o = *it->second;
    o.value.store (value);
    o.glideSamples.store (juce::jmax (0, glideSamples));
    o.active.store (active);
}

void Engine::releaseAllAutomationOverrides()
{
    for (auto& [id, o] : autoOverrides)
    {
        o->glideSamples.store (0);
        o->active.store (false);
    }
}

void Engine::updateSoloMutes()
{
    if (snapshot == nullptr) return;
    const auto& tracks = snapshot->tracks;
    const int n = (int) tracks.size();
    std::vector<std::vector<int>> down ((size_t) n), up ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        auto link = [&] (int t) { if (t >= 0 && t < n && t != i) { down[(size_t) i].push_back (t); up[(size_t) t].push_back (i); } };
        link (tracks[(size_t) i].output.track);
        for (auto& s : tracks[(size_t) i].sends) link (s.target);
    }
    std::vector<bool> soloed ((size_t) n, false), audible ((size_t) n, false);
    bool any = false;
    for (int i = 0; i < n; ++i)
    {
        // A kit sound on its own channel is soloed with its kit (voices come after the song's tracks).
        const auto& t = tracks[(size_t) i];
        soloed[(size_t) i] = t.isVoice() && t.voiceOf < i ? soloed[(size_t) t.voiceOf]
                                                          : soloFlags[t.id] && ! t.soloSafe;
        any = any || soloed[(size_t) i];
    }
    // Solo in place (Spec 10): a soloed track, everything it feeds and everything feeding it plays.
    auto walk = [&] (int start, const std::vector<std::vector<int>>& g)
    {
        std::vector<int> stack { start };
        while (! stack.empty())
        {
            const int i = stack.back();
            stack.pop_back();
            for (int t : g[(size_t) i])
                if (! audible[(size_t) t]) { audible[(size_t) t] = true; stack.push_back (t); }
        }
    };
    for (int i = 0; i < n; ++i)
        if (soloed[(size_t) i])
        {
            audible[(size_t) i] = true;
            walk (i, down);
            walk (i, up);
        }
    for (int i = 0; i < n; ++i)
        if (auto it = trackStates.find (tracks[(size_t) i].id); it != trackStates.end())
            it->second->soloMuted.store (any && ! audible[(size_t) i] && ! tracks[(size_t) i].soloSafe);
}

void Engine::rebuildNow()
{
    if (doc == nullptr || engineCore.getMaxBlock() <= 0) return;
    dirty = false;
    auto snap = std::make_shared<const SessionSnapshot> (makeSnapshot (doc->getSong(), folder->getFolder(), options));
    builder.buildNow (resolve (snap));
}

void Engine::parameterChanged (const juce::ValueTree& node, const juce::Identifier& p)
{
    if (node.hasType (NodeType::Strip))
    {
        const auto id = node.getParent()[P::id].toString();
        if (auto it = trackStates.find (id); it != trackStates.end())
        {
            if (p == P::fader) it->second->fader.store (levelToGain (node[P::fader]));
            if (p == P::pan)   it->second->pan.store ((float) juce::jlimit (-1.0, 1.0, (double) node[P::pan]));
        }
    }
    else if (node.hasType (NodeType::Send))
    {
        if (auto it = sendLevels.find (node[P::id].toString()); it != sendLevels.end())
            it->second->store (levelToGain (node[P::level]));
    }
    else if (node.hasType (NodeType::Track))
    {
        const auto id = node[P::id].toString();
        if (p == P::mute)
        {
            if (auto it = trackStates.find (id); it != trackStates.end())
                it->second->mute.store ((bool) node[P::mute]);
            // Muting a kit mutes its sounds on their own channels too.
            if (auto v = liveVoices.find (id); v != liveVoices.end())
                for (auto& voice : v->second)
                    voice.state->mute.store ((bool) node[P::mute]);
        }
        if (p == P::solo)
        {
            soloFlags[id] = (bool) node[P::solo];
            updateSoloMutes();
        }
    }
    else if (node.hasType (NodeType::Insert) || node.hasType (NodeType::Instrument))
    {
        // A kit's voices (format 9) are copies of its instrument, "<instrument id>/<row id>".
        const auto id = node[P::id].toString();
        for (auto it = slots.lower_bound (id); it != slots.end() && it->first.startsWith (id); ++it)
        {
            if (it->first != id && ! (node.hasType (NodeType::Instrument) && it->first.startsWith (id + "/")))
                continue;
            if (p == P::bypass)
                it->second->bypass.store ((bool) node[P::bypass]);
            if (p == P::params && it->second->processor != nullptr)
            {
                auto& proc = *it->second->processor;
                auto* now = node[P::params].getDynamicObject();
                // The map only holds what was changed. Undoing a parameter's first change takes it
                // out again, which means its default.
                if (auto* before = it->second->params.getDynamicObject())
                    for (auto& prop : before->getProperties())
                        if (now == nullptr || ! now->hasProperty (prop.name))
                            if (const auto def = proc.defaultValue (prop.name.toString()))
                                proc.setParameter (prop.name.toString(), *def);
                if (now != nullptr)
                    for (auto& prop : now->getProperties())
                        proc.setParameter (prop.name.toString(), (double) prop.value);
                it->second->params = node[P::params];
            }
        }
    }
}

void Engine::checkLatencyChanges()
{
    for (auto& [id, slot] : slots)
    {
        const int now = slot->processor != nullptr ? slot->processor->latencySamples() : 0;
        auto it = lastLatencies.find (id);
        if (it == lastLatencies.end() || it->second != now)
        {
            songChanged(); // Spec 3: a latency change rebuilds the graph
            return;
        }
    }
}

void Engine::service()
{
    engineCore.collectGarbage();
    const auto now = juce::Time::getMillisecondCounter();

    if (now - lastLatencyCheck >= 250)
    {
        lastLatencyCheck = now;
        checkLatencyChanges();
    }

    // Removed tracks that have faded out leave the graph.
    bool ghostsGone = false;
    for (auto& t : lastTracks)
        ghostsGone = ghostsGone || (t.removing && t.state->fadedOut.load());
    if (ghostsGone)
        songChanged();

    if (dirty && doc != nullptr && engineCore.getMaxBlock() > 0 && now - dirtySince >= 20)
    {
        dirty = false;
        auto snap = std::make_shared<const SessionSnapshot> (makeSnapshot (doc->getSong(), folder->getFolder(), options));
        builder.submit (resolve (snap));
    }

    updateCapture();

    auto& rec = engineCore.recorder();
    if (loopSetAside)
    {
        // Set aside for one pass only: back once that pass has played and its file is closed.
        if (isPlaying()) loopSetAsidePlayed = true;
        else if (loopSetAsidePlayed && ! rec.isPassOpen())
        {
            loopSetAside = options.ignoreLoop = false;
            songChanged();
        }
    }
    if (rec.hasFailed() && engineCore.isWriting())
    {
        stop();
        if (onProblem) onProblem ("The disk is full or cannot be written. Recording stopped; everything up to now is kept.");
    }
    if (! rec.writerRunning())
        rec.serviceWriterNow();
    if (auto pass = rec.takeFinished())
    {
        CommitResult result;
        if (doc != nullptr && folder != nullptr)
            result = commitPass (*doc, *folder, *pass);
        if (onPassFinished) onPassFinished (*pass, result);
    }
}

//==============================================================================
void Engine::play()
{
    if (isPlaying()) return;
    restoreLoop();
    // QuickPunch without a mode (Spec 4, R2): with a track armed, playback writes a pass file from
    // the start, so a punch has handles back to here. With no punch it is deleted at stop.
    if (! engineCore.recorder().isPassOpen())
        openPass (false, 0, false);
    engineCore.post ({ TransportCommand::Type::play });
}

void Engine::stop()
{
    engineCore.post ({ TransportCommand::Type::stop });
}

void Engine::discardPass()
{
    engineCore.post ({ TransportCommand::Type::discardPass });
}

void Engine::locate (juce::int64 samples)
{
    samples = juce::jmax<juce::int64> (0, samples);
    engineCore.forcePosition (samples);
    engineCore.post ({ TransportCommand::Type::locate, samples });
}

void Engine::locateTicks (juce::int64 ticks)
{
    if (snapshot != nullptr)
        locate (snapshot->tempo.ticksToSamples (ticks));
}

juce::int64 Engine::getAudiblePosition() const noexcept
{
    const auto pos = engineCore.getPosition();
    if (! engineCore.isPlaying()) return pos;
    return juce::jmax<juce::int64> (0, pos - engineCore.stats.mixLatency.load() - latOut);
}

juce::int64 Engine::placementShift() const
{
    return (juce::int64) engineCore.stats.mixLatency.load() + latOut + latIn + latCal;
}

double Engine::liveLatencyMs() const
{
    const double r = engineCore.getSampleRate();
    return r > 0 ? (latIn + latOut) * 1000.0 / r : 0.0;
}

bool Engine::sampleRateMismatch() const
{
    return snapshot != nullptr && engineCore.getSampleRate() > 0
        && std::abs (snapshot->sampleRate - engineCore.getSampleRate()) > 0.5;
}

//==============================================================================
std::vector<const TrackInfo*> Engine::armedInputs() const
{
    std::vector<const TrackInfo*> armed;
    if (snapshot != nullptr)
        for (auto& t : snapshot->tracks)
            if (t.armed && t.inputFirst >= 0 && t.inputChannels > 0 && (t.type == TrackType::vocal || t.type == TrackType::audio))
                armed.push_back (&t);
    return armed;
}

void Engine::setCaptureSettings (bool enabled, double minutes)
{
    captureEnabled = enabled;
    captureMinutes = juce::jlimit (0.5, 60.0, minutes);
    captureMaskFor.reset();
    updateCapture();
}

void Engine::updateCapture()
{
    auto& cb = engineCore.captureBuffer();
    if (doc == nullptr || nonRealtime || ! captureEnabled)
    {
        cb.setChannels (0);
        cb.setStorage ({}, 0.0);
        return;
    }
    // Cache/Capture in the song folder; a song not saved yet keeps it in the temp folder.
    juce::File where;
    if (folder != nullptr && folder->getFolder() != juce::File())
        where = folder->getSubfolder ("Cache").getChildFile ("Capture");
    else
    {
        if (captureTemp == juce::File())
            captureTemp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("Campus capture " + juce::String (juce::Time::currentTimeMillis()));
        where = captureTemp;
    }
    cb.setStorage (where, captureMinutes);
    if (snapshot == captureMaskFor) return;
    captureMaskFor = snapshot;
    juce::uint32 mask = 0;
    for (auto* t : armedInputs())
        for (int c = 0; c < t->inputChannels; ++c)
            if (t->inputFirst + c < CaptureBuffer::maxChannels) mask |= 1u << (t->inputFirst + c);
    cb.setChannels (mask);
}

juce::Result Engine::capture (const juce::File& capturesFolder, CaptureResult& out)
{
    out = {};
    if (doc == nullptr || snapshot == nullptr) return juce::Result::fail ("No song is open");
    if (! captureEnabled)
        return juce::Result::fail ("The capture buffer is off (Options > Keep a capture buffer while armed).");
    const auto armed = armedInputs();
    if (armed.empty())
        return juce::Result::fail ("Arm a track first: Capture keeps what armed tracks hear.");
    if (engineCore.isPunchedIn())
        return juce::Result::fail ("Already recording: this pass is being recorded, so there is nothing to capture.");

    updateCapture();
    auto& cb = engineCore.captureBuffer();
    cb.flush();
    const double rate = cb.getSampleRate();
    juce::uint32 mask = 0;
    for (auto* t : armed)
        for (int c = 0; c < t->inputChannels; ++c) mask |= 1u << (t->inputFirst + c);
    const auto end = cb.end();
    const auto first = cb.firstKept (mask);

    if (! isPlaying())
    {
        // Stopped: the last phrase goes to the Captures list as audio files (Spec 19).
        juce::int64 from = 0, to = 0;
        if (! cb.lastPhrase (mask, captureSilence, (juce::int64) (2.0 * rate), (juce::int64) (0.25 * rate), from, to))
            return juce::Result::fail ("Nothing to capture: the armed inputs were silent.");
        if (! capturesFolder.createDirectory())
            return juce::Result::fail ("Could not create " + capturesFolder.getFullPathName());
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
        for (auto* t : armed)
        {
            auto f = capturesFolder.getChildFile (SongFolder::safeFileName (t->name) + " capture " + stamp + ".wav").getNonexistentSibling();
            auto r = cb.extract (t->inputFirst, t->inputChannels, from, to, f);
            if (r.failed()) return r;
            out.files.add (f);
        }
        out.seconds = (double) (to - from) / rate;
        return juce::Result::ok();
    }

    // Playing: everything since play started becomes a take where it was heard (Spec 19).
    if (folder == nullptr || folder->getFolder() == juce::File())
        return juce::Result::fail ("Save the song first: captured takes are written into the song's folder.");
    if (doc->isReadOnly())
        return juce::Result::fail ("This song was made by a newer Campus and opens read-only");
    const auto segs = cb.segments();
    int k = -1;
    for (int i = (int) segs.size() - 1; i >= 0 && segs[(size_t) i].playing; --i)
        k = i;
    if (k < 0) return juce::Result::fail ("Nothing played yet: Capture keeps what was played since play started.");
    auto start = juce::jmax (segs[(size_t) k].frame, first);
    if (start >= end) return juce::Result::fail ("Nothing kept yet: the armed input was only just armed.");
    // Up to 2 s of handle from before play started, as record on the fly has (Spec 4).
    const auto handle = start == segs[(size_t) k].frame ? juce::jmin<juce::int64> ((juce::int64) (2.0 * rate), start - first) : 0;
    int piece = k;
    for (int i = k; i < (int) segs.size(); ++i)
        if (segs[(size_t) i].frame <= start) piece = i;
    const auto fileStart = start - handle;

    PassResult pass;
    pass.startTimeline = segs[(size_t) piece].timeline + (start - segs[(size_t) piece].frame) - handle;
    pass.frames = end - fileStart;
    pass.shift = placementShift();
    pass.marks.push_back ({ PassMark::Kind::punchIn, handle, pass.startTimeline + handle });
    for (int i = piece + 1; i < (int) segs.size(); ++i)
        pass.marks.push_back ({ PassMark::Kind::jump, segs[(size_t) i].frame - fileStart, segs[(size_t) i].timeline });
    pass.loopRecord = piece + 1 < (int) segs.size(); // loop cycles: one take each, the last full one wins

    int number = 0;
    pass.passId = SongEditor (*doc).allocatePass (&number);
    pass.passNumber = number;
    for (auto* t : armed)
    {
        PassTrack pt;
        pt.trackId = t->id;
        pt.trackName = t->name;
        pt.inputFirst = t->inputFirst;
        pt.numChannels = t->inputChannels;
        pt.file = folder->newCaptureFile (t->name);
        pt.file.getParentDirectory().createDirectory();
        if (auto r = cb.extract (t->inputFirst, t->inputChannels, fileStart, end, pt.file); r.failed())
        {
            for (auto& done : pass.tracks) done.file.deleteFile();
            return r;
        }
        pass.hashes.add (SongFolder::hashFile (pt.file));
        pass.tracks.push_back (pt);
    }
    out.toTimeline = true;
    out.commit = commitPass (*doc, *folder, pass, "Capture");
    out.seconds = (double) (end - start) / rate;
    return juce::Result::ok();
}

juce::Result Engine::openPass (bool punchNow, int preroll, bool loopRec)
{
    if (doc == nullptr || folder == nullptr || snapshot == nullptr)
        return juce::Result::fail ("No song is open");
    if (doc->isReadOnly())
        return juce::Result::fail ("This song was made by a newer Campus and opens read-only");

    std::vector<const TrackInfo*> armed;
    for (auto& t : snapshot->tracks)
        if (t.armed && t.inputFirst >= 0 && t.inputChannels > 0 && (t.type == TrackType::vocal || t.type == TrackType::audio))
            armed.push_back (&t);
    if (armed.empty())
        return juce::Result::fail ("Arm a track to record");

    SongEditor editor (*doc);
    passId = editor.allocatePass (&passNumber);
    std::vector<PassTrack> tracks;
    for (auto* t : armed)
    {
        PassTrack pt;
        pt.trackId = t->id;
        pt.trackName = t->name;
        pt.inputFirst = t->inputFirst;
        pt.numChannels = t->inputChannels;
        pt.file = folder->newTakeFile (t->name, passNumber, 1);
        pt.file.create(); // claims the name, so two tracks with one name never share a file
        tracks.push_back (pt);
    }
    auto r = engineCore.recorder().openPass (tracks, passId, passNumber, placementShift(), loopRec);
    if (r.failed())
    {
        for (auto& t : tracks)
            if (t.file.getSize() == 0) t.file.deleteFile();
        return r;
    }
    engineCore.post ({ TransportCommand::Type::beginPass, preroll, punchNow ? 1 : 0 });
    return juce::Result::ok();
}

juce::Result Engine::record (std::optional<RecordRange> selection)
{
    if (snapshot == nullptr) return juce::Result::fail ("No song is open");
    const double rate = snapshot->sampleRate;
    const int twoSeconds = (int) (2.0 * rate);

    if (isPlaying())
    {
        if (engineCore.recorder().isPassOpen())
        {
            engineCore.post ({ engineCore.isPunchedIn() ? TransportCommand::Type::punchOut : TransportCommand::Type::punchIn });
            return juce::Result::ok();
        }
        // Armed after play started: the pass starts now, with 2 s of handle from the capture history.
        return openPass (true, juce::jmin (twoSeconds, engineCore.recorder().historyAvailable()), false);
    }

    restoreLoop();   // the last pass may have set it aside a moment ago
    const auto& map = snapshot->tempo;
    const auto bar = map.ticksToSamples (map.ticksPerBar()), beat = map.ticksToSamples (ticksPerQuarter);
    const bool songMode = snapshot->playMode == PlayMode::song;
    const bool hasRange = selection.has_value() && selection->end > selection->start;
    const bool rangeIsLoop = hasRange && selection->start == snapshot->loopStart && selection->end == snapshot->loopEnd;

    if (loopRecord && snapshot->loopEnabled && songMode && (! hasRange || rangeIsLoop))
    {
        // Loop record: one continuous file, one take per cycle (Spec 4).
        if (auto r = openPass (false, 0, true); r.failed()) return r;
        startRoll (planRoll (snapshot->loopStart, -1, prerollBars, 0.0, bar, beat));
        return juce::Result::ok();
    }
    if (hasRange)
    {
        // Selection record (Spec 4): pre-roll, punch over the range, post-roll, stop.
        if (auto r = openPass (false, 0, false); r.failed()) return r;
        startRoll (planRoll (selection->start, selection->end, prerollBars, postrollBars, bar, beat));
        return juce::Result::ok();
    }
    if (songMode && prerollBars > 0.0)
    {
        // From the playhead: the song starts earlier and the take starts where the playhead was.
        const auto here = getPosition();
        if (auto r = openPass (false, 0, false); r.failed()) return r;
        startRoll (planRoll (here, -1, prerollBars, 0.0, bar, beat));
        return juce::Result::ok();
    }
    // Record from here, with 2 s of handle before the press (Spec 4 default).
    if (auto r = openPass (true, juce::jmin (twoSeconds, engineCore.recorder().historyAvailable()), false); r.failed())
        return r;
    engineCore.post ({ TransportCommand::Type::play });
    return juce::Result::ok();
}

void Engine::startRoll (const RollPlan& plan)
{
    // A loop that ends inside the pass would jump back before the punch-in or the end is reached,
    // so the pass plays through it; service() puts it back after the pass.
    const bool loopRecording = plan.stop < 0 && loopRecord && plan.in == snapshot->loopStart;
    if (snapshot->playMode == PlayMode::song && snapshot->loopEnabled && ! loopRecording && plan.loopWouldCut (snapshot->loopEnd))
    {
        loopSetAside = options.ignoreLoop = true;
        loopSetAsidePlayed = false;
        rebuildNow();
    }
    locate (plan.start);
    if (engineCore.recorder().isPassOpen())
        engineCore.post ({ TransportCommand::Type::schedule, plan.in, plan.out, plan.stop });
    if (plan.countIn > 0)
        engineCore.post ({ TransportCommand::Type::countIn, plan.countIn });
    engineCore.post ({ TransportCommand::Type::play });
}

void Engine::playRoll (const RollPlan& plan)
{
    if (isPlaying() || snapshot == nullptr) return;
    restoreLoop();
    startRoll (plan);
}

void Engine::restoreLoop()
{
    if (! loopSetAside) return;
    loopSetAside = options.ignoreLoop = false;
    rebuildNow();
}

Engine::RollPhase Engine::getRollPhase() const noexcept
{
    if (! isPlaying() || engineCore.isPunchedIn()) return RollPhase::none;
    if (engineCore.isPunchInAhead())
        return engineCore.getCountInLeft() > 0 ? RollPhase::countIn : RollPhase::preRoll;
    return engineCore.isStopAhead() ? RollPhase::postRoll : RollPhase::none;
}

double Engine::recordMinutesLeft() const
{
    if (folder == nullptr || snapshot == nullptr) return 0.0;
    int channels = 0;
    for (auto& t : snapshot->tracks)
        if (t.armed && t.inputFirst >= 0) channels += t.inputChannels;
    if (channels == 0) return 1.0e9;
    const double bytesPerSecond = snapshot->sampleRate * 4.0 * channels;
    return (double) folder->getFolder().getBytesFreeOnVolume() / bytesPerSecond / 60.0;
}

namespace
{
juce::uint32 packMidi (const juce::MidiMessage& m) noexcept
{
    const auto* d = m.getRawData();
    juce::uint32 packed = d[0];
    if (m.getRawDataSize() > 1) packed |= (juce::uint32) d[1] << 8;
    if (m.getRawDataSize() > 2) packed |= (juce::uint32) d[2] << 16;
    return packed;
}

/** The voice that plays a live note (format 9), or the kit track itself. */
TrackState* liveTarget (const std::vector<LiveVoice>& voices, TrackState* kit, juce::uint32 packed) noexcept
{
    const int status = (int) (packed & 0xF0);
    if (status != 0x80 && status != 0x90 && status != 0xA0) return kit;
    const int channel = (int) (packed & 0x0F) + 1, note = (int) ((packed >> 8) & 0x7F);
    for (auto& v : voices)
        if (v.channel == channel && (v.note < 0 || v.note == note)) return v.state.get();
    return kit;
}
} // namespace

void Engine::sendLiveMidi (const juce::String& trackId, const juce::MidiMessage& m)
{
    auto it = trackStates.find (trackId);
    if (it == trackStates.end() || m.getRawDataSize() > 3 || m.getRawDataSize() < 1) return;
    const auto packed = packMidi (m);
    auto* target = it->second.get();
    if (auto v = liveVoices.find (trackId); v != liveVoices.end())
        target = liveTarget (v->second, target, packed);
    const juce::SpinLock::ScopedLockType sl (liveLock);
    target->liveMidi.push (packed);
}

void Engine::setLiveInputTrack (const juce::String& trackId)
{
    auto it = trackStates.find (trackId);
    auto target = it != trackStates.end() ? it->second : nullptr;
    std::vector<LiveVoice> voices;
    if (auto v = liveVoices.find (trackId); v != liveVoices.end()) voices = v->second;
    liveInputTrack = trackId;
    const juce::SpinLock::ScopedLockType sl (liveLock);
    liveInput.swap (target);   // the old target is released below, outside the lock
    liveInputVoices.swap (voices);
}

void Engine::sendLiveInput (const juce::MidiMessage& m) noexcept
{
    if (m.getRawDataSize() > 3 || m.getRawDataSize() < 1 || m.isSysEx()) return;
    const auto packed = packMidi (m);
    const juce::SpinLock::ScopedLockType sl (liveLock);
    if (liveInput != nullptr) liveTarget (liveInputVoices, liveInput.get(), packed)->liveMidi.push (packed);
}

void Engine::playWithCountIn (juce::int64 samples)
{
    if (isPlaying()) return;
    engineCore.post ({ TransportCommand::Type::countIn, samples });
    play();
}

Engine::Meter Engine::readMeter (const juce::String& trackId)
{
    auto it = trackStates.find (trackId);
    if (it == trackStates.end()) return {};
    auto& st = *it->second;
    return { st.peakL.exchange (0.0f), st.peakR.exchange (0.0f), st.rmsL.exchange (0.0f), st.rmsR.exchange (0.0f) };
}

int Engine::readMasterTap (float* left, float* right, int maxFrames)
{
    auto& ring = engineCore.stats.masterTap;
    const int n = juce::jmin (maxFrames, ring.available());
    if (n <= 0) return 0;
    float* dst[2] { left, right };
    return ring.read (dst, 2, n);
}

std::shared_ptr<Processor> Engine::findProcessor (const juce::String& insertId) const
{
    auto it = slots.find (insertId);
    return it != slots.end() ? it->second->processor : nullptr;
}
} // namespace campus::engine
