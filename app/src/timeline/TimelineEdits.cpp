// LKA Campus timeline edits. AGPLv3.
#include "TimelineEdits.h"
#include "AutomationEdits.h"
#include "ClipGain.h"
#include <algorithm>
#include <set>

namespace campus
{
namespace
{
bool isAudio (const juce::ValueTree& c) { return Clip (c).getKind() == ClipKind::audio; }
juce::ValueTree laneOf (const juce::ValueTree& clip) { return clip.getParent().getParent(); }

juce::ValueTree trackOfNode (juce::ValueTree n)
{
    while (n.isValid() && ! n.hasType (NodeType::Track))
        n = n.getParent();
    return n;
}

bool sameSource (const Clip& a, const Clip& b)
{
    return a.getKind() == b.getKind() && a.getSource() == b.getSource() && a.getLock() == b.getLock();
}
} // namespace

// ---- Queries -----------------------------------------------------------------------------------

std::vector<Track> TimelineEditor::timelineTracks() const
{
    std::vector<Track> out;
    for (auto& t : doc.getSong().getTracks())
        if (! t.getLanes().empty() || t.getType() == TrackType::group)
            out.push_back (t);
    return out;
}

juce::ValueTree TimelineEditor::findClip (const juce::String& clipId) const
{
    auto c = doc.getSong().findById (clipId);
    return c.hasType (NodeType::Clip) ? c : juce::ValueTree();
}

juce::String TimelineEditor::firstLaneOf (const juce::String& trackId) const
{
    auto lanes = doc.getSong().findTrack (trackId).getLanes();
    return lanes.empty() ? juce::String() : lanes.front().getId();
}

std::vector<Clip> TimelineEditor::clipsOverlapping (const TimeRange& r) const
{
    std::vector<Clip> out;
    const auto m = map();
    for (auto& id : r.trackIds)
        for (auto& lane : doc.getSong().findTrack (id).getClipLanes()) // take lanes too
            for (auto& c : lane.getClips())
                if (spanOf (c, m).overlaps (r.start, r.end))
                    out.push_back (c);
    return out;
}

juce::int64 TimelineEditor::songEndTick() const
{
    const auto m = map();
    juce::int64 end = m.ticksPerBar();
    for (auto& t : doc.getSong().getTracks())
        for (auto& lane : t.getClipLanes())
            for (auto& c : lane.getClips())
                end = juce::jmax (end, spanOf (c, m).end);
    return end;
}

juce::int64 TimelineEditor::startUnits (const Clip& c, juce::int64 tick) const
{
    tick = juce::jmax<juce::int64> (0, tick);
    return c.getLock() == LockMode::beat ? tick : map().ticksToSamples (tick);
}

juce::int64 TimelineEditor::audioLengthOf (const Clip& c) const
{
    auto a = doc.getSong().findAudioFile (c.getSource());
    return a.isValid() ? a.getLength() : std::numeric_limits<juce::int64>::max() / 4;
}

void TimelineEditor::insertSorted (juce::ValueTree clips, juce::ValueTree clip, juce::UndoManager* um)
{
    const auto m = map();
    const auto at = Clip (clip).getStartSamples (m);
    int index = clips.getNumChildren();
    for (int i = 0; i < clips.getNumChildren(); ++i)
        if (Clip (clips.getChild (i)).getStartSamples (m) > at) { index = i; break; }
    clips.addChild (clip, index, um);
}

juce::ValueTree TimelineEditor::insertCopy (const juce::ValueTree& clip, juce::ValueTree lane, juce::UndoManager* um)
{
    auto copy = copyWithNewIds (clip);
    auto clips = lane.getChildWithName (P::clips);
    if (! clips.isValid())
    {
        clips = juce::ValueTree (P::clips);
        lane.appendChild (clips, um);
    }
    insertSorted (clips, copy, um);
    return copy;
}

void TimelineEditor::shiftClip (juce::ValueTree clip, juce::int64 deltaTicks, juce::UndoManager* um)
{
    Clip c (clip);
    const auto m = map();
    const auto newStartTick = spanOf (c, m).start + deltaTicks;
    auto clips = clip.getParent();
    clips.removeChild (clip, um);
    clip.setProperty (P::start, startUnits (c, newStartTick), um);
    insertSorted (clips, clip, um);
}

// ---- Placing -----------------------------------------------------------------------------------

juce::String TimelineEditor::placeClip (const juce::String& laneId, const juce::String& sourceId, juce::int64 startTick)
{
    if (! canEdit()) return {};
    ScopedCommand cmd (doc, "Place clip");
    juce::String id;
    if (sourceId.startsWith (IdPrefix::pattern))
        id = editor.addPatternClip (laneId, sourceId, juce::jmax<juce::int64> (0, startTick));
    else
        id = editor.addAudioClip (laneId, sourceId, juce::jmax<juce::int64> (0, startTick), LockMode::beat);
    refreshAutoCrossfades (cmd.um());
    return id;
}

juce::StringArray TimelineEditor::paint (const juce::String& laneId, const juce::String& sourceId,
                                         juce::int64 fromTick, juce::int64 toTick)
{
    juce::StringArray made;
    auto s = doc.getSong();
    if (! canEdit() || ! isClipLane (s.findById (laneId))) return made;
    const auto m = map();

    juce::int64 length = 0;
    if (auto p = s.findPattern (sourceId); p.isValid()) length = p.getLengthTicks();
    else if (auto a = s.findAudioFile (sourceId); a.isValid()) length = m.samplesToTicks (a.getLength());
    if (length <= 0) return made;

    if (toTick < fromTick) std::swap (fromTick, toTick);
    ScopedCommand cmd (doc, "Paint clips");
    // Audio painted on a Vocal row goes on one new take lane, not one per copy.
    const auto target = sourceId.startsWith (IdPrefix::pattern) ? laneId : editor.laneForNewAudioClip (laneId);
    auto lane = s.findById (target);
    for (auto t = juce::jmax<juce::int64> (0, fromTick); t <= toTick; t += length)
    {
        bool taken = false;
        for (auto& c : Lane (lane).getClips())
            if (spanOf (c, m).overlaps (t, t + length)) { taken = true; break; }
        if (taken) continue;
        auto id = sourceId.startsWith (IdPrefix::pattern) ? editor.addPatternClip (target, sourceId, t)
                                                          : editor.addAudioClip (target, sourceId, t, LockMode::beat);
        if (id.isNotEmpty()) made.add (id);
    }
    refreshAutoCrossfades (cmd.um());
    return made;
}

// ---- Moving, copying, trimming -----------------------------------------------------------------

namespace
{
juce::String trackIdOf (const juce::ValueTree& node)
{
    auto t = node;
    while (t.isValid() && ! t.hasType (NodeType::Track)) t = t.getParent();
    return t[P::id].toString();
}

/** Spec 18: where each clip's automation goes when it moves or copies on its own track. */
struct AutoFollow { juce::String trackId; juce::int64 from, to, dest; };
}

juce::Result TimelineEditor::moveClips (const std::vector<ClipMove>& moves)
{
    if (! canEdit()) return juce::Result::fail ("This song is read-only.");
    ScopedCommand cmd (doc, moves.size() == 1 ? "Move clip" : "Move clips");
    std::vector<SongEditor::ClipPlace> places;
    std::vector<AutoFollow> follow;
    const auto m = map();
    for (auto& mv : moves)
    {
        auto clip = findClip (mv.clipId);
        if (! clip.isValid()) continue;
        places.push_back ({ mv.clipId, startUnits (Clip (clip), mv.newStartTick), mv.newLaneId });
        const auto span = spanOf (Clip (clip), m);
        const auto tid = trackIdOf (clip);
        if (mv.newLaneId.isEmpty() || trackIdOf (doc.getSong().findById (mv.newLaneId)) == tid)
            follow.push_back ({ tid, span.start, span.end, mv.newStartTick });
    }
    // One batch, so the comp follows every moved clip together.
    auto result = editor.moveClips (places);
    // Spec 18: the automation under each clip moves with it (latest first when moving later).
    std::sort (follow.begin(), follow.end(), [] (const AutoFollow& a, const AutoFollow& b)
               { return (a.dest - a.from > 0) ? a.from > b.from : a.from < b.from; });
    if (result.wasOk())
        for (auto& f : follow)
            autoedit::move (doc, f.trackId, f.from, f.to, f.dest - f.from);
    refreshAutoCrossfades (cmd.um());
    return result;
}

juce::StringArray TimelineEditor::copyClips (const std::vector<ClipMove>& moves)
{
    juce::StringArray made;
    if (! canEdit()) return made;
    ScopedCommand cmd (doc, moves.size() == 1 ? "Copy clip" : "Copy clips");
    const auto m = map();
    for (auto& mv : moves)
    {
        auto clip = findClip (mv.clipId);
        if (! clip.isValid()) continue;
        const auto span = spanOf (Clip (clip), m);
        const auto tid = trackIdOf (clip);
        if (mv.newLaneId.isEmpty() || trackIdOf (doc.getSong().findById (mv.newLaneId)) == tid)
            autoedit::copy (doc, tid, span.start, span.end, mv.newStartTick);   // Spec 18
        auto id = editor.duplicateClip (mv.clipId, startUnits (Clip (clip), mv.newStartTick));
        if (id.isEmpty()) continue;
        if (mv.newLaneId.isNotEmpty() && mv.newLaneId != laneOf (clip)[P::id].toString())
            if (editor.moveClip (id, findClip (id)[P::start], mv.newLaneId).failed())
            {
                editor.deleteClip (id); // a pattern copy cannot leave its track
                continue;
            }
        made.add (id);
    }
    refreshAutoCrossfades (cmd.um());
    return made;
}

void TimelineEditor::trimStart (const juce::String& clipId, juce::int64 tick)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid()) return;
    Clip c (clip);
    const auto m = map();
    const auto span = spanOf (c, m);
    ScopedCommand cmd (doc, "Trim clip");
    if (c.getKind() == ClipKind::pattern)
    {
        tick = juce::jlimit (span.start - c.getOffset(), span.end - 1, tick);
        const auto delta = tick - span.start;
        editor.setClipBounds (clipId, tick, c.getLength() - delta, c.getOffset() + delta);
    }
    else
    {
        const auto oldStart = c.getStartSamples (m);
        auto newStart = juce::jmax<juce::int64> (0, m.ticksToSamples (juce::jmax<juce::int64> (0, tick)));
        newStart = juce::jlimit (oldStart - c.getOffset(), oldStart + c.getLength() - 1, newStart);
        const auto delta = newStart - oldStart;
        // Beat-locked clips keep a tick start; an unclamped drag lands exactly on the snapped tick.
        const auto startProp = c.getLock() == LockMode::time ? newStart
                             : (m.ticksToSamples (tick) == newStart ? tick : m.samplesToTicks (newStart));
        editor.setClipBounds (clipId, startProp,
                              c.getLength() - delta, c.getOffset() + delta);
    }
    refreshAutoCrossfades (cmd.um());
}

void TimelineEditor::trimEnd (const juce::String& clipId, juce::int64 tick)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid()) return;
    Clip c (clip);
    const auto m = map();
    const auto span = spanOf (c, m);
    ScopedCommand cmd (doc, "Trim clip");
    if (c.getKind() == ClipKind::pattern)
    {
        const auto end = juce::jmax (span.start + 1, tick);
        editor.setClipBounds (clipId, c.getStart(), end - span.start, c.getOffset());
    }
    else
    {
        const auto startS = c.getStartSamples (m);
        auto length = m.ticksToSamples (tick) - startS;
        length = juce::jlimit<juce::int64> (1, audioLengthOf (c) - c.getOffset(), length);
        editor.setClipBounds (clipId, c.getStart(), length, c.getOffset());
    }
    refreshAutoCrossfades (cmd.um());
}

void TimelineEditor::slip (const juce::String& clipId, juce::int64 deltaTicks)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid() || deltaTicks == 0) return;
    Clip c (clip);
    ScopedCommand cmd (doc, "Slip clip");
    if (c.getKind() == ClipKind::pattern)
    {
        // Content moves right = the clip starts earlier in the pattern. Wraps around the pattern.
        const auto patternLength = juce::jmax<juce::int64> (1, doc.getSong().findPattern (c.getSource()).getLengthTicks());
        auto offset = (c.getOffset() - deltaTicks) % patternLength;
        if (offset < 0) offset += patternLength;
        editor.setClipBounds (clipId, c.getStart(), c.getLength(), offset);
    }
    else
    {
        const auto deltaSamples = map().ticksToSamples (deltaTicks);
        const auto offset = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, audioLengthOf (c) - c.getLength()),
                                                      c.getOffset() - deltaSamples);
        editor.setClipBounds (clipId, c.getStart(), c.getLength(), offset);
    }
}

void TimelineEditor::setFadeLength (const juce::String& clipId, bool fadeIn, juce::int64 lengthTicks)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid() || ! isAudio (clip)) return;
    Clip c (clip);
    const auto fade = fadeIn ? c.getFadeIn() : c.getFadeOut();
    const auto curve = fade.isValid() ? fade.getCurve() : 0.0;
    editor.setFade (clipId, fadeIn, map().ticksToSamples (juce::jmax<juce::int64> (0, lengthTicks)), curve, true);
}

void TimelineEditor::setFadeCurve (const juce::String& clipId, bool fadeIn, double curve)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid() || ! isAudio (clip)) return;
    Clip c (clip);
    const auto fade = fadeIn ? c.getFadeIn() : c.getFadeOut();
    editor.setFade (clipId, fadeIn, fade.isValid() ? fade.getLength() : 0, curve, true);
}

void TimelineEditor::resetFades (const juce::String& clipId)
{
    auto clip = findClip (clipId);
    if (! canEdit() || ! clip.isValid() || ! isAudio (clip)) return;
    ScopedCommand cmd (doc, "Reset fades");
    editor.setFade (clipId, true, 0, 0.0, false);
    editor.setFade (clipId, false, 0, 0.0, false);
    refreshAutoCrossfades (cmd.um());
}

// ---- Splitting and joining ---------------------------------------------------------------------

juce::String TimelineEditor::splitOne (juce::ValueTree clip, juce::int64 tick, juce::UndoManager* um)
{
    Clip c (clip);
    const auto m = map();
    const auto span = spanOf (c, m);
    if (! span.contains (tick)) return {};

    auto right = copyWithNewIds (clip);
    const auto length = c.getLength(), offset = c.getOffset();
    if (c.getKind() == ClipKind::pattern)
    {
        const auto leftLen = tick - span.start;
        clip.setProperty (P::length, leftLen, um);
        right.setProperty (P::start, tick, nullptr)
             .setProperty (P::length, length - leftLen, nullptr)
             .setProperty (P::offset, offset + leftLen, nullptr);
    }
    else
    {
        const auto startS = c.getStartSamples (m);
        const auto leftLen = m.ticksToSamples (tick) - startS;
        if (leftLen <= 0 || leftLen >= length) return {};
        clip.setProperty (P::length, leftLen, um);
        right.setProperty (P::start, c.getLock() == LockMode::beat ? tick : startS + leftLen, nullptr)
             .setProperty (P::length, length - leftLen, nullptr)
             .setProperty (P::offset, offset + leftLen, nullptr);
        // The cut edges play exactly as cut (no automatic edge fades, Spec 9).
        if (auto f = clip.getChildWithName (NodeType::FadeOut); f.isValid())
            f.setProperty (P::length, (juce::int64) 0, um).setProperty (P::manual, false, um);
        if (auto f = right.getChildWithName (NodeType::FadeIn); f.isValid())
            f.setProperty (P::length, (juce::int64) 0, nullptr).setProperty (P::manual, false, nullptr);
        if (auto f = right.getChildWithName (NodeType::FadeOut); f.isValid())
            f.setProperty (P::length, juce::jmin ((juce::int64) f[P::length], length - leftLen), nullptr);
        if (auto f = clip.getChildWithName (NodeType::FadeIn); f.isValid() && (juce::int64) f[P::length] > leftLen)
            f.setProperty (P::length, leftLen, um);
    }
    insertSorted (clip.getParent(), right, um);
    return right[P::id];
}

juce::StringArray TimelineEditor::splitClipsAt (const juce::StringArray& clipIds, juce::int64 tick)
{
    juce::StringArray made;
    if (! canEdit()) return made;
    ScopedCommand cmd (doc, "Split");
    for (auto& id : clipIds)
        if (auto clip = findClip (id); clip.isValid())
            if (auto r = splitOne (clip, tick, cmd.um()); r.isNotEmpty())
                made.add (r);
    refreshAutoCrossfades (cmd.um());
    return made;
}

juce::StringArray TimelineEditor::splitTracksAt (const juce::StringArray& trackIds, juce::int64 tick)
{
    juce::StringArray ids;
    for (auto& c : clipsOverlapping ({ tick, tick + 1, trackIds }))
        ids.add (c.getId());
    return splitClipsAt (ids, tick);
}

void TimelineEditor::splitRange (const TimeRange& r)
{
    if (r.isEmpty() || ! canEdit()) return;
    ScopedCommand cmd (doc, "Split");
    splitTracksAt (r.trackIds, r.start);
    splitTracksAt (r.trackIds, r.end);
}

int TimelineEditor::heal (const juce::StringArray& clipIds)
{
    if (! canEdit()) return 0;
    ScopedCommand cmd (doc, "Heal");
    const auto m = map();
    int joins = 0;
    bool again = true;
    while (again)
    {
        again = false;
        for (auto& id : clipIds)
        {
            auto a = findClip (id);
            if (! a.isValid()) continue;
            auto clips = a.getParent();
            const int i = clips.indexOf (a);
            for (int j = 0; j < clips.getNumChildren(); ++j)
            {
                auto b = clips.getChild (j);
                if (j == i || ! clipIds.contains (b[P::id].toString())) continue;
                Clip ca (a), cb (b);
                if (! sameSource (ca, cb)) continue;
                // Same piece of the source, end to end.
                const bool lined = ca.getKind() == ClipKind::pattern
                    ? (cb.getStart() == ca.getStart() + ca.getLength() && cb.getOffset() == ca.getOffset() + ca.getLength())
                    : (cb.getStartSamples (m) - ca.getStartSamples (m) == ca.getLength() || std::abs (spanOf (cb, m).start - spanOf (ca, m).end) <= 1)
                          && cb.getOffset() == ca.getOffset() + ca.getLength();
                if (! lined) continue;
                a.setProperty (P::length, ca.getLength() + cb.getLength(), cmd.um());
                if (auto fb = b.getChildWithName (NodeType::FadeOut), fa = a.getChildWithName (NodeType::FadeOut); fb.isValid() && fa.isValid())
                    fa.copyPropertiesFrom (fb, cmd.um());
                clips.removeChild (b, cmd.um());
                ++joins;
                again = true;
                break;
            }
            if (again) break;
        }
    }
    refreshAutoCrossfades (cmd.um());
    return joins;
}

void TimelineEditor::deleteClips (const juce::StringArray& clipIds)
{
    if (! canEdit() || clipIds.isEmpty()) return;
    ScopedCommand cmd (doc, clipIds.size() == 1 ? "Delete clip" : "Delete clips");
    const auto m = map();
    for (auto& id : clipIds)
    {
        if (auto clip = findClip (id); clip.isValid())
        {
            const auto span = spanOf (Clip (clip), m);
            autoedit::clear (doc, trackIdOf (clip), span.start, span.end);   // Spec 18
        }
        editor.deleteClip (id);
    }
    refreshAutoCrossfades (cmd.um());
}

void TimelineEditor::deleteRange (const TimeRange& r)
{
    if (r.isEmpty() || ! canEdit()) return;
    ScopedCommand cmd (doc, "Delete");
    splitTracksAt (r.trackIds, r.start);
    splitTracksAt (r.trackIds, r.end);
    const auto m = map();
    juce::StringArray inside;
    for (auto& c : clipsOverlapping (r))
    {
        const auto s = spanOf (c, m);
        if (s.start >= r.start - 1 && s.end <= r.end + 1)
            inside.add (c.getId());
    }
    for (auto& id : inside)
        editor.deleteClip (id);
    // Nothing is left to play in that part of a vocal comp.
    for (auto& id : r.trackIds)
        if (auto t = doc.getSong().findTrack (id); t.getType() == TrackType::vocal && ! t.getComp().empty())
            editor.swipeComp (id, m.ticksToSamples (r.start), m.ticksToSamples (r.end) - m.ticksToSamples (r.start), {});
    refreshAutoCrossfades (cmd.um());
}

juce::StringArray TimelineEditor::duplicate (const juce::StringArray& clipIds)
{
    juce::StringArray made;
    if (! canEdit() || clipIds.isEmpty()) return made;
    const auto m = map();
    juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
    for (auto& id : clipIds)
        if (auto c = findClip (id); c.isValid())
        {
            const auto s = spanOf (Clip (c), m);
            first = juce::jmin (first, s.start);
            last = juce::jmax (last, s.end);
        }
    if (last <= first) return made;
    std::vector<ClipMove> moves;
    for (auto& id : clipIds)
        if (auto c = findClip (id); c.isValid())
            moves.push_back ({ id, spanOf (Clip (c), m).start + (last - first), {} });
    ScopedCommand cmd (doc, "Duplicate");
    return copyClips (moves);
}

juce::StringArray TimelineEditor::duplicateRange (const TimeRange& r)
{
    juce::StringArray made;
    if (r.isEmpty() || ! canEdit()) return made;
    ScopedCommand cmd (doc, "Duplicate");
    splitRange (r);
    const auto m = map();
    std::vector<ClipMove> moves;
    for (auto& c : clipsOverlapping (r))
    {
        const auto s = spanOf (c, m);
        if (s.start >= r.start - 1 && s.end <= r.end + 1)
            moves.push_back ({ c.getId(), s.start + r.length(), {} });
    }
    std::map<juce::String, std::vector<CompSegment>> comps;
    for (auto& id : r.trackIds)
        if (auto t = doc.getSong().findTrack (id); t.getType() == TrackType::vocal)
            comps[id] = t.getComp();
    made = copyClips (moves);
    // The copy plays the same comp as the range it came from.
    const auto a = m.ticksToSamples (r.start), b = m.ticksToSamples (r.end);
    for (auto& [id, comp] : comps)
        editor.setComp (id, Comp::copyRange (comp, a, b, m.ticksToSamples (r.end)));
    return made;
}

void TimelineEditor::nudge (const juce::StringArray& clipIds, juce::int64 ticks)
{
    if (! canEdit() || clipIds.isEmpty() || ticks == 0) return;
    const auto m = map();
    std::vector<ClipMove> moves;
    for (auto& id : clipIds)
        if (auto c = findClip (id); c.isValid())
        {
            const auto start = spanOf (Clip (c), m).start;
            if (start + ticks < 0) return; // the whole selection moves or nothing does
            moves.push_back ({ id, start + ticks, {} });
        }
    ScopedCommand cmd (doc, "Nudge");
    moveClips (moves);
}

void TimelineEditor::setMuted (const juce::StringArray& clipIds, bool muted)
{
    if (! canEdit() || clipIds.isEmpty()) return;
    ScopedCommand cmd (doc, muted ? "Mute clips" : "Unmute clips");
    for (auto& id : clipIds)
        editor.setClipMuted (id, muted);
}

// ---- Ripple (only when asked for) --------------------------------------------------------------

void TimelineEditor::insertTime (juce::int64 at, juce::int64 length)
{
    if (! canEdit() || length <= 0) return;
    ScopedCommand cmd (doc, "Insert time");
    juce::StringArray all;
    for (auto& t : timelineTracks()) all.add (t.getId());
    splitTracksAt (all, at);
    const auto m = map();
    std::vector<juce::ValueTree> later;
    for (auto& t : timelineTracks())
        for (auto& lane : t.getClipLanes())
            for (auto& c : lane.getClips())
                if (spanOf (c, m).start >= at) later.push_back (c.state);
    for (auto& c : later) shiftClip (c, length, cmd.um());
    for (auto& t : timelineTracks())
        if (t.getType() == TrackType::vocal && ! t.getComp().empty())
            editor.setComp (t.getId(), Comp::insertTime (t.getComp(), m.ticksToSamples (at),
                                                         m.ticksToSamples (at + length) - m.ticksToSamples (at)));
    for (auto& t : timelineTracks()) // Spec 17: comp FX ranges move with the comp
        clipgain::insertTimeInFxRanges (t, m.ticksToSamples (at), m.ticksToSamples (at + length) - m.ticksToSamples (at), cmd.um());
    for (auto mk : doc.getTree().getChildWithName (P::markers))
        if ((juce::int64) mk[P::tick] >= at)
            mk.setProperty (P::tick, (juce::int64) mk[P::tick] + length, cmd.um());
    autoedit::insertTime (doc, at, length);   // Spec 18
    refreshAutoCrossfades (cmd.um());
}

void TimelineEditor::deleteTime (juce::int64 start, juce::int64 end)
{
    if (! canEdit() || end <= start) return;
    ScopedCommand cmd (doc, "Delete time");
    juce::StringArray all;
    for (auto& t : timelineTracks()) all.add (t.getId());
    deleteRange ({ start, end, all });
    const auto m = map();
    std::vector<juce::ValueTree> later;
    for (auto& t : timelineTracks())
        for (auto& lane : t.getClipLanes())
            for (auto& c : lane.getClips())
                if (spanOf (c, m).start >= end - 1) later.push_back (c.state);
    for (auto& c : later) shiftClip (c, -(end - start), cmd.um());
    for (auto& t : timelineTracks())
        if (t.getType() == TrackType::vocal && ! t.getComp().empty())
            editor.setComp (t.getId(), Comp::deleteTime (t.getComp(), m.ticksToSamples (start), m.ticksToSamples (end)));
    for (auto& t : timelineTracks())
        clipgain::deleteTimeInFxRanges (t, m.ticksToSamples (start), m.ticksToSamples (end), cmd.um());
    autoedit::deleteTime (doc, start, end);   // Spec 18

    auto markers = doc.getTree().getChildWithName (P::markers);
    for (int i = markers.getNumChildren(); --i >= 0;)
    {
        auto mk = markers.getChild (i);
        const auto t = (juce::int64) mk[P::tick];
        if (t >= start && t < end) markers.removeChild (i, cmd.um());
        else if (t >= end) mk.setProperty (P::tick, t - (end - start), cmd.um());
    }
    refreshAutoCrossfades (cmd.um());
}

// ---- Crossfades --------------------------------------------------------------------------------

int TimelineEditor::crossfadeRange (const TimeRange& r)
{
    if (r.isEmpty() || ! canEdit()) return 0;
    const auto m = map();
    ScopedCommand cmd (doc, "Crossfade");
    int made = 0;
    for (auto& id : r.trackIds)
        for (auto& lane : doc.getSong().findTrack (id).getClipLanes())
        {
            auto clips = lane.getClips();
            for (size_t i = 0; i + 1 < clips.size(); ++i)
            {
                auto a = clips[i], b = clips[i + 1];
                if (a.getKind() != ClipKind::audio || b.getKind() != ClipKind::audio) continue;
                const auto aEnd = a.getStartSamples (m) + a.getLength();
                const auto bStart = b.getStartSamples (m);
                if (std::abs (aEnd - bStart) > 1) continue; // only joints that touch
                const auto joint = m.samplesToTicks (bStart);
                if (joint <= r.start || joint >= r.end) continue;
                // Extend each clip into the other's side, as far as its hidden audio allows.
                const auto wantRight = m.ticksToSamples (r.end) - aEnd;
                const auto extendA = juce::jmin (wantRight, audioLengthOf (a) - a.getOffset() - a.getLength());
                const auto wantLeft = bStart - m.ticksToSamples (r.start);
                const auto extendB = juce::jmin (wantLeft, b.getOffset());
                if (extendA <= 0 && extendB <= 0) continue;
                if (extendA > 0)
                    editor.setClipBounds (a.getId(), a.getStart(), a.getLength() + extendA, a.getOffset());
                if (extendB > 0)
                {
                    const auto newStartS = bStart - extendB;
                    editor.setClipBounds (b.getId(), b.getLock() == LockMode::beat ? m.samplesToTicks (newStartS) : newStartS,
                                          b.getLength() + extendB, b.getOffset() - extendB);
                }
                ++made;
            }
        }
    refreshAutoCrossfades (cmd.um());
    return made;
}

void TimelineEditor::refreshAutoCrossfades (juce::UndoManager* um)
{
    const auto m = map();
    for (auto& t : doc.getSong().getTracks())
        for (auto& lane : t.getClipLanes())
        {
            auto clips = lane.getClips();
            std::vector<juce::int64> wantIn (clips.size(), 0), wantOut (clips.size(), 0);
            for (size_t i = 0; i < clips.size(); ++i)
            {
                if (clips[i].getKind() != ClipKind::audio) continue;
                const auto si = clips[i].getStartSamples (m), ei = si + clips[i].getLength();
                for (size_t j = i + 1; j < clips.size(); ++j)
                {
                    if (clips[j].getKind() != ClipKind::audio) continue;
                    const auto sj = clips[j].getStartSamples (m), ej = sj + clips[j].getLength();
                    if (sj >= ei) break; // sorted by start: nothing later overlaps i
                    // Equal-power crossfade as long as the overlap (Spec 9).
                    const auto overlap = juce::jmin (ei, ej) - sj;
                    wantOut[i] = juce::jmax (wantOut[i], overlap);
                    wantIn[j] = juce::jmax (wantIn[j], overlap);
                }
            }
            for (size_t i = 0; i < clips.size(); ++i)
            {
                if (clips[i].getKind() != ClipKind::audio) continue;
                for (int side = 0; side < 2; ++side)
                {
                    auto fade = clips[i].state.getChildWithName (side == 0 ? NodeType::FadeIn : NodeType::FadeOut);
                    if (! fade.isValid() || (bool) fade[P::manual]) continue;
                    const auto want = juce::jmin (side == 0 ? wantIn[i] : wantOut[i], clips[i].getLength());
                    if ((juce::int64) fade[P::length] != want)
                        fade.setProperty (P::length, want, um);
                }
            }
        }
}

// ---- Clipboard ---------------------------------------------------------------------------------

ClipClipboard TimelineEditor::copyToClipboard (const juce::StringArray& clipIds) const
{
    ClipClipboard cb;
    const auto m = map();
    const auto tracks = timelineTracks();
    auto indexOf = [&] (const juce::ValueTree& clip)
    {
        const auto id = trackOfNode (clip)[P::id].toString();
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].getId() == id) return (int) i;
        return 0;
    };
    int firstTrack = std::numeric_limits<int>::max();
    juce::int64 firstTick = std::numeric_limits<juce::int64>::max();
    for (auto& id : clipIds)
        if (auto c = findClip (id); c.isValid())
        {
            // Pattern clips always go back to their own track, so only audio sets the spacing.
            if (isAudio (c)) firstTrack = juce::jmin (firstTrack, indexOf (c));
            firstTick = juce::jmin (firstTick, spanOf (Clip (c), m).start);
        }
    for (auto& id : clipIds)
        if (auto c = findClip (id); c.isValid())
            cb.items.push_back ({ c.createCopy(), isAudio (c) ? indexOf (c) - firstTrack : 0, spanOf (Clip (c), m).start - firstTick });
    return cb;
}

juce::StringArray TimelineEditor::paste (const ClipClipboard& cb, const juce::String& trackId, juce::int64 tick)
{
    juce::StringArray made;
    if (! canEdit() || cb.isEmpty()) return made;
    auto s = doc.getSong();
    const auto tracks = timelineTracks();
    int base = 0;
    for (size_t i = 0; i < tracks.size(); ++i)
        if (tracks[i].getId() == trackId) base = (int) i;

    ScopedCommand cmd (doc, "Paste");
    const auto m = map();
    std::map<juce::String, juce::String> vocalPasteLanes;
    for (auto& item : cb.items)
    {
        Clip c (item.clip);
        juce::ValueTree lane;
        auto copy = item.clip.createCopy();
        if (c.getKind() == ClipKind::pattern)
        {
            auto pattern = s.findPattern (c.getSource());
            if (! pattern.isValid()) continue;
            lane = s.findById (firstLaneOf (pattern.getTrackId()));
            if (! s.isPatternLinkOn())
                copy.setProperty (P::source, editor.clonePattern (pattern.getId()), nullptr);
        }
        else
        {
            const int index = base + item.trackOffset;
            if (index < 0 || index >= (int) tracks.size()) continue;
            const auto trackLane = firstLaneOf (tracks[(size_t) index].getId());
            // On a Vocal track, one new take lane for everything pasted on it.
            if (vocalPasteLanes.count (trackLane) == 0) vocalPasteLanes[trackLane] = editor.laneForNewAudioClip (trackLane);
            lane = s.findById (vocalPasteLanes[trackLane]);
        }
        if (! lane.hasType (NodeType::Lane) && ! lane.hasType (NodeType::Take)) continue;
        copy.setProperty (P::start, startUnits (c, tick + item.tickOffset), nullptr);
        if (lane.hasType (NodeType::Take) && c.getLock() == LockMode::beat)
            copy.setProperty (P::lock, toString (LockMode::time), nullptr)
                .setProperty (P::start, m.ticksToSamples (juce::jmax<juce::int64> (0, tick + item.tickOffset)), nullptr);
        auto added = insertCopy (copy, lane, cmd.um());
        editor.compClipIn (added[P::id]);
        made.add (added[P::id]);
    }
    refreshAutoCrossfades (cmd.um());
    return made;
}
} // namespace campus
