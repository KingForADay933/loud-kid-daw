// LKA Campus timeline state. AGPLv3.
#include "TimelineState.h"
#include "MixerLogic.h"

namespace campus
{
TimelineState::TimelineState (SongDocument& d, Transport& t)
    : doc (&d), transport (t), edits (std::make_unique<TimelineEditor> (d)),
      automation (std::make_unique<AutomationWriter> (d, t))
{
    automation->rangeOf = [this] (const ParamRef& r) { return rangeOf (r); };
}

void TimelineState::setDocument (SongDocument& d)
{
    doc = &d;
    edits = std::make_unique<TimelineEditor> (d);
    automation->setDocument (d);
    shownAutomation.clear();
    autoSel = {};
    clearSelection();
    selectedTracks.clear();
    currentSource.clear();
    lastAudioSource.clear();
    rememberedTrack.clear();
    trackSizes.clear();
    foldedGroups.clear();
    foldedTakes.clear();
    takeFilters.clear();
    selectedTake.clear();
    selectedTakeTrack.clear();
    selectedCompSegment = -1;
    listening.clear();
    verticalScroll = 0;
    zoomHistory.clear();
    view.setScrollTick (0);
    view.showBars (quickZoomBars[2], map().ticksPerBar(), 0);
    transport.setSong (doc);
    playStartedAt = 0;
}

std::vector<TimelineRow> TimelineState::layoutRows() const
{
    std::vector<TimelineRow> rows;
    int y = 0;
    const auto tracks = edits->timelineTracks();
    std::set<juce::String> groupIds;
    for (auto& t : tracks)
        if (t.getType() == TrackType::group) groupIds.insert (t.getId());

    auto add = [&] (const Track& t, int depth)
    {
        TimelineRow r;
        r.track = t;
        r.isGroup = t.getType() == TrackType::group;
        r.depth = depth;
        if (! r.isGroup)
        {
            auto lanes = t.getLanes();
            r.laneId = lanes.empty() ? juce::String() : lanes.front().getId();
        }
        r.mainHeight = r.isGroup ? groupHeight : trackSizes.trackHeight (t.getId());
        r.height = r.mainHeight;
        r.y = y;
        if (t.getType() == TrackType::vocal)
        {
            r.hasTakes = ! t.getTakes().empty();
            if (foldedTakes.count (t.getId()) == 0)
                for (auto& take : vocal::laneTakes (t, filterFor (t.getId())))
                {
                    const int h = trackSizes.laneHeight (t.getId(), take.getId());
                    r.takeLanes.push_back ({ take.getId(), y + r.height, h });
                    r.height += h;
                }
        }
        if (! r.isGroup && shownAutomation.count (t.getId()) > 0)
            for (auto& lane : t.getAutomation())
            {
                r.autoLanes.push_back ({ lane.getId(), y + r.height, autoLaneHeight });
                r.height += autoLaneHeight;
            }
        y += r.height;
        rows.push_back (r);
    };

    // A group's tracks fold under it (Spec 9, S3), whatever order they are stored in.
    for (auto& t : tracks)
    {
        if (groupIds.count (t.getGroupId()) > 0) continue;
        add (t, 0);
        if (t.getType() == TrackType::group && foldedGroups.count (t.getId()) == 0)
            for (auto& child : tracks)
                if (child.getGroupId() == t.getId()) add (child, 1);
    }
    // Spec 18: buses and the master get a row at the bottom, for their automation.
    for (auto& t : doc->getSong().getTracks())
    {
        const auto type = t.getType();
        if (! (type == TrackType::bus || type == TrackType::master)) continue;
        TimelineRow r;
        r.track = t;
        r.isBusRow = true;
        r.mainHeight = trackSizes.trackHeight (t.getId(), busRowHeight);
        r.height = r.mainHeight;
        r.y = y;
        if (shownAutomation.count (t.getId()) > 0)
            for (auto& lane : t.getAutomation())
            {
                r.autoLanes.push_back ({ lane.getId(), y + r.height, autoLaneHeight });
                r.height += autoLaneHeight;
            }
        y += r.height;
        rows.push_back (r);
    }
    return rows;
}

void TimelineState::scrollTrackSizes (float wheelDelta, int mouseY)
{
    sizeWheel += wheelDelta;
    if (std::abs (sizeWheel) < 0.05f) return;
    const double factor = std::pow (1.5, (double) std::exchange (sizeWheel, 0.0f) * 2.0);

    // The spot under the mouse, as a lane of a row and how far down it is.
    struct Part { int y, height; };
    auto partsOf = [this]
    {
        std::vector<Part> parts;
        for (auto& r : layoutRows())
        {
            parts.push_back ({ r.y, r.mainHeight });
            for (auto& l : r.takeLanes) parts.push_back ({ l.y, l.height });
            for (auto& l : r.autoLanes) parts.push_back ({ l.y, l.height });
        }
        return parts;
    };
    const auto before = partsOf();
    for (auto& t : edits->timelineTracks())
    {
        if (t.getType() == TrackType::group) continue;
        juce::StringArray takes;
        for (auto& take : t.getTakes()) takes.add (take.getId());
        trackSizes.scaleTrack (t.getId(), takes, factor);
    }
    const auto after = partsOf();
    const int contentY = mouseY + verticalScroll;
    for (size_t i = 0; i < before.size() && i < after.size(); ++i)
        if (contentY >= before[i].y && contentY < before[i].y + before[i].height)
        {
            const double down = (double) (contentY - before[i].y) / before[i].height;
            verticalScroll = juce::jmax (0, after[i].y + juce::roundToInt (down * after[i].height) - mouseY);
            break;
        }
    changed();   // the panel keeps the scroll inside the song
}

int TimelineState::contentHeight() const
{
    auto rows = layoutRows();
    return rows.empty() ? 0 : rows.back().y + rows.back().height;
}

const TimelineRow* TimelineState::rowAt (const std::vector<TimelineRow>& rows, int y) const
{
    for (auto& r : rows)
        if (y >= r.y && y < r.y + r.height) return &r;
    return nullptr;
}

juce::StringArray TimelineState::selectedClipArray() const
{
    juce::StringArray a;
    for (auto& id : selectedClips) a.add (id);
    return a;
}

juce::String TimelineState::focusTrack() const
{
    if (! selectedTracks.isEmpty()) return selectedTracks[0];
    auto rows = layoutRows();
    for (auto& r : rows)
        if (! r.isGroup) return r.track.getId();
    return {};
}

juce::String TimelineState::lastSelectedTrack() const
{
    const auto id = selectedTracks.isEmpty() ? rememberedTrack : selectedTracks[selectedTracks.size() - 1];
    return doc->getSong().findTrack (id).isValid() ? id : juce::String();
}

void TimelineState::setWaveSteps (const juce::String& trackId, int steps)
{
    const auto track = doc->getSong().findTrack (trackId);
    if (! track.isValid() || ! hasWaveforms (track)) return;
    steps = wavezoom::clampSteps (steps);
    trackSizes.setWaveSteps (trackId, steps);
    transientMessage = track.getName() + ": waveform height " + wavezoom::label (steps)
                     + (steps == wavezoom::maxSteps ? " (the tallest)" : steps == wavezoom::minSteps ? " (the shortest)" : "")
                     + ". Only the picture changes, not the sound.";
    changed();
}

render::Request TimelineState::renderRequest() const
{
    render::Request r;
    auto s = doc->getSong();
    auto trackOf = [] (juce::ValueTree n) { while (n.isValid() && ! n.hasType (NodeType::Track)) n = n.getParent(); return n; };
    if (! selectedClips.empty())
    {
        // Clips in screen order are not needed: the planner sorts them by time.
        for (auto& id : selectedClipArray())
        {
            auto t = trackOf (s.findById (id));
            if (! t.isValid()) continue;
            if (r.trackId.isEmpty()) r.trackId = t[P::id].toString();
            if (t[P::id].toString() == r.trackId) r.clipIds.add (id);
        }
        if (r.trackId.isNotEmpty()) return r;
    }
    if (! range.isEmpty())
    {
        r.trackId = range.trackIds[0];
        r.startTick = range.start;
        r.endTick = range.end;
        return r;
    }
    if (! selectedTracks.isEmpty()) r.trackId = selectedTracks[0];
    return r;
}

juce::String TimelineState::sourceForTrack (const Track& t) const
{
    auto s = doc->getSong();
    if (auto it = currentSource.find (t.getId()); it != currentSource.end())
        if (s.findById (it->second).isValid()) return it->second;
    if (t.getType() == TrackType::instrument)
    {
        for (auto& p : s.getPatterns())
            if (p.getTrackId() == t.getId()) return p.getId();
        return {};
    }
    if (lastAudioSource.isNotEmpty() && s.findAudioFile (lastAudioSource).isValid())
        return lastAudioSource;
    return {};
}

void TimelineState::noteSourceUsed (const juce::String& trackId, const juce::String& sourceId)
{
    if (sourceId.isEmpty()) return;
    currentSource[trackId] = sourceId;
    if (sourceId.startsWith (IdPrefix::audioFile)) lastAudioSource = sourceId;
}

void TimelineState::togglePlay()
{
    if (transport.isPlaying())
    {
        transport.stop();
        // Stop returns to where playback started, unless "stay where stopped" (N) is on.
        if (! stayWhereStopped) transport.setPositionSamples (playStartedAt);
    }
    else
    {
        playStartedAt = transport.getPositionSamples();
        followPaused = false;
        activeRoll.reset();
        transport.play();
    }
    changed();
}

void TimelineState::beginRoll (const RollPlan& plan)
{
    activeRoll = plan;
    rollPlayed = false;
    rollAskedAt = juce::Time::getMillisecondCounter();
}

bool TimelineState::rollEnded()
{
    if (! activeRoll) return false;
    if (transport.isPlaying()) { rollPlayed = true; return false; }
    if (! rollPlayed && juce::Time::getMillisecondCounter() - rollAskedAt < 2000) return false;
    activeRoll.reset();
    return true;
}

std::optional<RollPlan> TimelineState::shownRoll() const
{
    if (transport.isPlaying()) return activeRoll;
    const auto song = doc->getSong();
    if (! roll.enabled || song.getPlayMode() != PlayMode::song || ! vocal::anyArmed (song)) return std::nullopt;
    const auto m = map();
    auto r = vocal::recordRange (song, { range.start, range.end });
    if (const auto loop = doc->getTree().getChildWithName (NodeType::Loop); ! r && loopRecord && loop.isValid() && (bool) loop[P::enabled])
        return vocal::rollPlan (std::nullopt, (juce::int64) loop[P::start], roll, m.ticksPerBar());
    return vocal::rollPlan (r, playheadTick(), roll, m.ticksPerBar());
}

Transport::RollPhase TimelineState::rollPhase() const
{
    using Phase = Transport::RollPhase;
    if (const auto p = transport.getRollPhase(); p != Phase::none) return p;
    if (! midiRecording || ! activeRoll || ! transport.isPlaying()) return Phase::none;
    if (transport.isCountingIn()) return Phase::countIn;
    const auto now = playheadTick();
    if (now < activeRoll->in) return Phase::preRoll;
    return activeRoll->out >= 0 && now >= activeRoll->out ? Phase::postRoll : Phase::none;
}

void TimelineState::setPlayheadTick (juce::int64 tick)
{
    const auto samples = map().ticksToSamples (juce::jmax<juce::int64> (0, tick));
    transport.setPositionSamples (samples);
    if (! transport.isPlaying()) playStartedAt = samples;
    changed();
}
} // namespace campus

namespace campus
{
autom::Range TimelineState::rangeOf (const ParamRef& r) const
{
    if (r.insertId.isEmpty() || r.param == autom::ParamId::bypass) return autom::stripRange (r.param);
    if (auto* a = mixerAudio())
        if (auto p = a->findProcessor (r.insertId))
            if (const int i = p->automationIndex (r.param); i >= 0)
                return p->automationRange (i);
    // No engine (tests, screenshots): VST3 values are 0..1; built-ins keep their saved value's scale.
    autom::Range range;
    auto ins = Insert (doc->getSong().findById (r.insertId));
    if (ins.isBuiltIn() && ins.getParams().hasProperty (r.param))
    {
        const double v = ins.getParams()[juce::Identifier (r.param)];
        range.max = juce::jmax (1.0, std::abs (v) * 2.0);
        range.min = v < 0 ? -range.max : 0.0;
    }
    return range;
}

juce::String TimelineState::paramName (const ParamRef& r) const
{
    auto song = doc->getSong();
    if (r.insertId.isEmpty())
    {
        if (r.param == autom::ParamId::fader) return "Fader";
        if (r.param == autom::ParamId::pan) return "Pan";
        if (r.param == autom::ParamId::mute) return "Mute";
        if (r.param.startsWith (autom::ParamId::sendPrefix))
        {
            const auto sendId = r.param.fromFirstOccurrenceOf (":", false, false);
            for (auto& s : song.findTrack (r.trackId).getStrip().getSends())
                if (s.getId() == sendId) return "Send " + mixer::sendLabel (song, s);
            return "Send";
        }
        return r.param;
    }
    auto ins = Insert (song.findById (r.insertId));
    juce::String insName = ins.getType() == InsertType::vst3 ? ins.getPluginName()
                         : ins.getType() == InsertType::vstrip ? "VStrip" : ins.getType() == InsertType::assembly ? "Assembly"
                         : ins.getType() == InsertType::honorRoll ? "Honor Roll" : ins.getType() == InsertType::vpitch ? "VPitch"
                         : ins.getType() == InsertType::talentShow ? "Talent Show" : ins.getType() == InsertType::duck ? "Duck"
                         : ins.getType() == InsertType::reverb ? "Reverb" : ins.getType() == InsertType::delay ? "Delay"
                         : ins.getType() == InsertType::bass808 ? "808" : ins.getType();
    if (r.param == autom::ParamId::bypass) return insName + ": Bypass";
    juce::String name = r.param;
    if (auto* a = mixerAudio())
        if (auto p = a->findProcessor (r.insertId))
            for (auto& ap : p->automatableParameters())
                if (ap.id == r.param) { name = ap.name; break; }
    return insName + ": " + name;
}

juce::String TimelineState::valueText (const ParamRef& r, double v) const
{
    if (r.insertId.isNotEmpty() && r.param != autom::ParamId::bypass)
        if (auto* a = mixerAudio())
            if (auto p = a->findProcessor (r.insertId))
                if (const int i = p->automationIndex (r.param); i >= 0)
                    if (auto t = p->automationText (i, v); t.isNotEmpty()) return t;
    return rangeOf (r).format (v);
}

juce::String TimelineState::showAutomationFor (const ParamRef& r)
{
    if (! r.isValid()) return {};
    auto track = doc->getSong().findTrack (r.trackId);
    auto lane = track.findAutoLane (r.param, r.insertId);
    juce::String id = lane.isValid() ? lane.getId() : juce::String();
    if (id.isEmpty())
    {
        // A new lane starts flat at the control's current value (Spec 18).
        const double v = automation->ownValue (r);
        id = SongEditor (*doc).addAutoLane (r.trackId, r.param, r.insertId, { { 0.0, rangeOf (r).round (v) } });
    }
    shownAutomation.insert (r.trackId);
    if (id.isNotEmpty() && onRevealLane) onRevealLane (id);
    changed();
    return id;
}
} // namespace campus
