// LKA Campus timeline: "Automation follows edits" (Spec 18). AGPLv3.
#include "AutomationEdits.h"

namespace campus::autoedit
{
bool isToggleLane (const AutoLane& l)
{
    return l.getParam() == autom::ParamId::mute || l.getParam() == autom::ParamId::bypass;
}

namespace
{
template <typename Fn>
void eachLane (SongDocument& doc, const juce::String& trackId, Fn&& fn)
{
    auto track = doc.getSong().findTrack (trackId);
    if (! track.isValid() || ! doc.getSong().automationFollowsEdits()) return;
    for (auto& lane : track.getAutomation())
        fn (lane);
}
} // namespace

void move (SongDocument& doc, const juce::String& trackId, juce::int64 from, juce::int64 to, juce::int64 delta)
{
    if (delta == 0 || to <= from) return;
    SongEditor ed (doc);
    eachLane (doc, trackId, [&] (const AutoLane& lane)
    {
        auto pts = lane.getPoints();
        autom::moveRange (pts, (double) from, (double) to, (double) delta, isToggleLane (lane));
        ed.setAutoPoints (lane.getId(), pts, "Move automation");
        // Automation clips that start in the span move with it (latest first, so none collide).
        auto clips = lane.getClips();
        if (delta > 0) std::reverse (clips.begin(), clips.end());
        for (auto& c : clips)
            if (c.getStart() >= from && c.getStart() < to)
                ed.setAutoClipBounds (c.getId(), juce::jmax<juce::int64> (0, c.getStart() + delta), c.getLength());
    });
}

void copy (SongDocument& doc, const juce::String& trackId, juce::int64 from, juce::int64 to, juce::int64 dest)
{
    if (to <= from || dest == from) return;
    SongEditor ed (doc);
    eachLane (doc, trackId, [&] (const AutoLane& lane)
    {
        auto pts = lane.getPoints();
        autom::copyRange (pts, (double) from, (double) to, (double) dest, isToggleLane (lane));
        ed.setAutoPoints (lane.getId(), pts, "Copy automation");
        for (auto& c : lane.getClips())
            if (c.getStart() >= from && c.getStart() < to)
                ed.duplicateAutoClip (c.getId(), dest + (c.getStart() - from));
    });
}

void clear (SongDocument& doc, const juce::String& trackId, juce::int64 from, juce::int64 to)
{
    if (to <= from) return;
    SongEditor ed (doc);
    eachLane (doc, trackId, [&] (const AutoLane& lane)
    {
        auto pts = lane.getPoints();
        autom::clearRange (pts, (double) from, (double) to, isToggleLane (lane));
        ed.setAutoPoints (lane.getId(), pts, "Clear automation");
        for (auto& c : lane.getClips())
            if (c.getStart() >= from && c.getEnd() <= to)
                ed.removeAutoClip (c.getId());
    });
}

void insertTime (SongDocument& doc, juce::int64 at, juce::int64 length)
{
    if (length <= 0) return;
    SongEditor ed (doc);
    for (auto& t : doc.getSong().getTracks())
        eachLane (doc, t.getId(), [&] (const AutoLane& lane)
        {
            auto pts = lane.getPoints();
            autom::insertTime (pts, (double) at, (double) length);
            ed.setAutoPoints (lane.getId(), pts, "Insert time");
            auto clips = lane.getClips();
            std::reverse (clips.begin(), clips.end());
            for (auto& c : clips)
                if (c.getStart() >= at)
                    ed.setAutoClipBounds (c.getId(), c.getStart() + length, c.getLength());
        });
}

void deleteTime (SongDocument& doc, juce::int64 from, juce::int64 to)
{
    if (to <= from) return;
    SongEditor ed (doc);
    for (auto& t : doc.getSong().getTracks())
        eachLane (doc, t.getId(), [&] (const AutoLane& lane)
        {
            auto pts = lane.getPoints();
            autom::deleteTime (pts, (double) from, (double) to, isToggleLane (lane));
            ed.setAutoPoints (lane.getId(), pts, "Delete time");
            for (auto& c : lane.getClips())
            {
                if (c.getStart() >= from && c.getEnd() <= to) ed.removeAutoClip (c.getId());
                else if (c.getStart() >= to) ed.setAutoClipBounds (c.getId(), c.getStart() - (to - from), c.getLength());
            }
        });
}
} // namespace campus::autoedit
