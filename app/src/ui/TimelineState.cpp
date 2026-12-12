// LKA Campus timeline state. AGPLv3.
#include "TimelineState.h"

namespace campus
{
void TimelineState::setDocument (SongDocument& d)
{
    doc = &d;
    edits = std::make_unique<TimelineEditor> (d);
    clearSelection();
    selectedTracks.clear();
    currentSource.clear();
    lastAudioSource.clear();
    trackHeights.clear();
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
        auto h = trackHeights.find (t.getId());
        r.mainHeight = r.isGroup ? groupHeight : (h != trackHeights.end() ? h->second : defaultTrackHeight);
        r.height = r.mainHeight;
        r.y = y;
        if (t.getType() == TrackType::vocal)
        {
            r.hasTakes = ! t.getTakes().empty();
            if (foldedTakes.count (t.getId()) == 0)
                for (auto& take : vocal::laneTakes (t, filterFor (t.getId())))
                {
                    r.takeLanes.push_back ({ take.getId(), y + r.height, takeLaneHeight });
                    r.height += takeLaneHeight;
                }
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
    return rows;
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
        transport.play();
    }
    changed();
}

void TimelineState::setPlayheadTick (juce::int64 tick)
{
    const auto samples = map().ticksToSamples (juce::jmax<juce::int64> (0, tick));
    transport.setPositionSamples (samples);
    if (! transport.isPlaying()) playStartedAt = samples;
    changed();
}
} // namespace campus
