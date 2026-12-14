// LKA Campus: render in place and consolidate (Spec 21). AGPLv3.
#include "RenderLogic.h"
#include "TimelineEdits.h"
#include "VocalLogic.h"
#include <algorithm>
#include <limits>
#include <set>

namespace campus::render
{
namespace
{
juce::ValueTree trackOfNode (juce::ValueTree n)
{
    while (n.isValid() && ! n.hasType (NodeType::Track)) n = n.getParent();
    return n;
}

bool onTakeLane (const Clip& c) { return c.state.getParent().getParent().hasType (NodeType::Take); }

juce::String plural (int n, const juce::String& one) { return juce::String (n) + " " + one + (n == 1 ? "" : "s"); }

/** Every clip on the track's own lanes (not take lanes), in time order. */
std::vector<Clip> laneClips (const Track& t, const TempoMap& map)
{
    std::vector<Clip> out;
    for (auto& lane : t.getLanes())
        for (auto& c : lane.getClips()) out.push_back (c);
    std::sort (out.begin(), out.end(), [&] (const Clip& a, const Clip& b) { return sampleSpan (a, map).first < sampleSpan (b, map).first; });
    return out;
}

/** Where the comp has audio: its first to its last segment that plays a take. */
std::pair<juce::int64, juce::int64> compSpan (const Track& t)
{
    juce::int64 a = std::numeric_limits<juce::int64>::max(), b = 0;
    for (auto& s : t.getComp())
        if (s.take.isNotEmpty()) { a = juce::jmin (a, s.start); b = juce::jmax (b, s.end()); }
    return a < b ? std::pair { a, b } : std::pair<juce::int64, juce::int64> { 0, 0 };
}

void removeLanesWhere (juce::ValueTree track, const std::function<bool (const AutoLane&)>& drop)
{
    auto lanes = track.getChildWithName (P::automation);
    for (int i = lanes.getNumChildren(); --i >= 0;)
        if (drop (AutoLane (lanes.getChild (i)))) lanes.removeChild (i, nullptr);
}
} // namespace

std::pair<juce::int64, juce::int64> sampleSpan (const Clip& c, const TempoMap& map)
{
    if (c.getKind() == ClipKind::pattern)
    {
        const auto s = spanOf (c, map);
        return { map.ticksToSamples (s.start), map.ticksToSamples (s.end) };
    }
    const auto start = c.getStartSamples (map);
    return { start, start + c.getLength() };
}

Scope defaultScope (const Song& song, const Request& r)
{
    auto t = song.findTrack (r.trackId);
    if (t.getType() == TrackType::instrument) return Scope::withInserts;
    for (auto& id : r.clipIds)
        if (Clip c (song.findById (id)); c.isValid() && c.getKind() == ClipKind::pattern) return Scope::withInserts;
    return Scope::clipOnly;
}

bool canConsolidate (const Song& song, const Request& r)
{
    auto t = song.findTrack (r.trackId);
    if (! (t.getType() == TrackType::audio || t.getType() == TrackType::vocal)) return false;
    if (r.clipIds.isEmpty() && ! r.hasRange()) return false;
    for (auto& id : r.clipIds)
        if (Clip c (song.findById (id)); c.isValid() && c.getKind() != ClipKind::audio) return false;
    return true;
}

bool canRender (const Song& song, const Request& r)
{
    std::vector<Plan> p;
    return plan (song, r, defaultScope (song, r), p).wasOk() && ! p.empty();
}

juce::Result plan (const Song& song, const Request& req, Scope scope, std::vector<Plan>& out)
{
    out.clear();
    auto track = song.findTrack (req.trackId);
    if (! track.isValid() || track.isBus())
        return juce::Result::fail ("Pick clips, a range or a track to render.");
    const auto type = track.getType();
    const auto map = song.getTempoMap();

    std::vector<Clip> clips;
    for (auto& id : req.clipIds)
        if (Clip c (song.findById (id)); c.isValid() && trackOfNode (c.state) == track.state)
            clips.push_back (c);
    std::sort (clips.begin(), clips.end(), [&] (const Clip& a, const Clip& b) { return sampleSpan (a, map).first < sampleSpan (b, map).first; });

    Plan base;
    base.trackId = track.getId();
    base.trackName = track.getName();
    base.trackType = type;
    base.consolidate = req.consolidate;
    base.scope = req.consolidate ? Scope::clipOnly : scope;

    const bool anyPattern = std::any_of (clips.begin(), clips.end(), [] (const Clip& c) { return c.getKind() == ClipKind::pattern; });
    if (req.consolidate && (type == TrackType::instrument || anyPattern))
        return juce::Result::fail ("Consolidate joins audio clips. To turn a pattern into audio, use Render in place (Ctrl+Alt+B).");

    // The span the request covers, in samples.
    juce::int64 start = 0, end = 0;
    if (! clips.empty())
    {
        start = std::numeric_limits<juce::int64>::max();
        for (auto& c : clips)
        {
            auto [a, b] = sampleSpan (c, map);
            start = juce::jmin (start, a);
            end = juce::jmax (end, b);
        }
    }
    else if (req.hasRange())
    {
        start = map.ticksToSamples (req.startTick);
        end = map.ticksToSamples (req.endTick);
    }
    else if (type == TrackType::vocal)
    {
        std::tie (start, end) = compSpan (track);
    }
    else
    {
        bool any = false;
        start = std::numeric_limits<juce::int64>::max();
        for (auto& c : laneClips (track, map))
            if (! c.isMuted())
            {
                auto [a, b] = sampleSpan (c, map);
                start = juce::jmin (start, a);
                end = juce::jmax (end, b);
                any = true;
            }
        if (! any) start = end = 0;
    }
    if (end <= start)
        return juce::Result::fail ("There is nothing to " + juce::String (req.consolidate ? "consolidate" : "render") + " on " + track.getName() + ".");

    const juce::String what = ! clips.empty() ? plural ((int) clips.size(), anyPattern ? "pattern clip" : "clip")
                            : req.hasRange()  ? juce::String ("the selected range")
                                              : (type == TrackType::vocal ? juce::String ("the whole comp") : juce::String ("the whole track"));
    base.describe = what + " on " + track.getName();

    // ---- Vocal tracks: the comp, as it plays ----------------------------------------------------
    if (type == TrackType::vocal)
    {
        Plan p = base;
        p.start = start;
        p.end = end;
        p.startTick = map.samplesToTicks (start);
        p.endTick = map.samplesToTicks (end);
        if (base.scope == Scope::clipOnly)
        {
            // A new take swiped in over the range: it holds exactly the range (no tail), and the
            // comp FX ranges stay live on the timeline (Spec 17: effects follow the timeline).
            p.outcome = Outcome::newTake;
            p.tail = false;
        }
        else
        {
            p.outcome = Outcome::newTrack;
            p.tail = true;
            p.wholeTrack = clips.empty() && ! req.hasRange();
            p.cutToRange = ! p.wholeTrack;
            p.pieces.push_back ({ start, end, LockMode::time, p.startTick });
        }
        out.push_back (p);
        return juce::Result::ok();
    }

    // ---- Consolidate on an Audio track ---------------------------------------------------------
    if (req.consolidate)
    {
        Plan p = base;
        p.outcome = Outcome::consolidate;
        p.start = start;
        p.end = end;
        p.tail = false;
        if (! clips.empty())
        {
            for (auto& c : clips)
            {
                if (c.state.getParent() != clips.front().state.getParent())
                    return juce::Result::fail ("Consolidate joins clips on one lane. Select clips on one lane only.");
                p.clips.add (c.getId());
            }
            p.laneId = clips.front().state.getParent().getParent()[P::id].toString();
            p.lock = clips.front().getLock();
            p.startUnits = clips.front().getStart();
            p.startTick = spanOf (clips.front(), map).start;
        }
        else
        {
            p.startTick = req.startTick;
            p.endTick = req.endTick;
            p.cutToRange = true;
            p.laneId = track.getLanes().empty() ? juce::String() : track.getLanes().front().getId();
            p.lock = LockMode::time;
            p.startUnits = start;
            bool any = false;
            for (auto& c : laneClips (track, map))
                if (spanOf (c, map).overlaps (req.startTick, req.endTick)) any = true;
            if (! any) return juce::Result::fail ("There is nothing to consolidate in that range.");
        }
        out.push_back (p);
        return juce::Result::ok();
    }

    // ---- Audio clips, Clip only: each clip replaced on its own --------------------------------
    if (type == TrackType::audio && base.scope == Scope::clipOnly)
    {
        std::vector<Clip> targets = clips;
        if (targets.empty())
            for (auto& c : laneClips (track, map))
                if (! req.hasRange() || spanOf (c, map).overlaps (req.startTick, req.endTick))
                    targets.push_back (c);
        for (auto& c : targets)
        {
            if (c.getKind() != ClipKind::audio || c.isMuted()) continue;
            Plan p = base;
            p.outcome = Outcome::replaceClip;
            std::tie (p.start, p.end) = sampleSpan (c, map);
            p.clipId = c.getId();
            p.clips.add (c.getId());
            p.laneId = c.state.getParent().getParent()[P::id].toString();
            p.lock = c.getLock();
            p.tail = c.hasClipFx() && ! c.cutsTail();
            // Its tail may ring up to the next clip on the lane, never over it (that would
            // crossfade the two).
            for (auto& other : Lane (c.state.getParent().getParent()).getClips())
                if (other.getId() != c.getId())
                    if (auto s = sampleSpan (other, map).first; s >= p.end) p.maxEnd = juce::jmin (p.maxEnd, s);
            p.describe = "a clip on " + track.getName();
            out.push_back (p);
        }
        if (out.empty()) return juce::Result::fail ("There is nothing to render on " + track.getName() + ".");
        return juce::Result::ok();
    }

    // ---- Pattern clips, or anything With inserts: a new track ---------------------------------
    Plan p = base;
    p.outcome = Outcome::newTrack;
    p.start = start;
    p.end = end;
    p.tail = true;
    p.startTick = map.samplesToTicks (start);
    p.endTick = map.samplesToTicks (end);
    const auto lockFor = [&] (const Clip* c)
    {
        // Spec 21: renders of pattern clips are beat-locked; audio keeps the source's lock mode.
        if (c == nullptr) return type == TrackType::instrument ? LockMode::beat : LockMode::time;
        return c->getKind() == ClipKind::pattern ? LockMode::beat : c->getLock();
    };
    if (! clips.empty())
    {
        for (auto& c : clips)
        {
            p.clips.add (c.getId());
            auto [a, b] = sampleSpan (c, map);
            p.pieces.push_back ({ a, b, lockFor (&c), spanOf (c, map).start });
        }
    }
    else
    {
        if (req.hasRange())
        {
            p.cutToRange = true;
            p.startTick = req.startTick;
            p.endTick = req.endTick;
        }
        else
        {
            p.wholeTrack = true;
        }
        p.pieces.push_back ({ start, end, lockFor (nullptr), p.startTick });
    }
    out.push_back (p);
    return juce::Result::ok();
}

juce::ValueTree makeRenderSong (const Song& song, const Plan& plan)
{
    auto tree = song.state.createCopy();
    tree.setProperty (P::playMode, toString (PlayMode::song), nullptr);
    tree.setProperty (P::automationFollowsEdits, false, nullptr);
    SongDocument d (tree);
    auto s = d.getSong();
    auto source = s.findTrack (plan.trackId);
    auto master = s.getMaster();
    if (! source.isValid() || ! master.isValid()) return tree;
    const bool withInserts = plan.scope == Scope::withInserts && ! plan.consolidate;

    // Tracks that key the source's inserts (a Duck's sidechain) still feed it, silently.
    std::set<juce::String> keep { source.getId(), master.getId() };
    if (withInserts)
        for (auto& t : s.getTracks())
            for (auto& snd : t.getStrip().getSends())
                if (snd.isSidechainOnly() && snd.getTarget() == source.getId()) keep.insert (t.getId());
    auto tracks = tree.getChildWithName (P::tracks);
    for (int i = tracks.getNumChildren(); --i >= 0;)
        if (keep.count (tracks.getChild (i)[P::id].toString()) == 0) tracks.removeChild (i, nullptr);

    const auto plainStrip = [&] (juce::ValueTree t)
    {
        t.setProperty (P::output, master.getId(), nullptr)
         .setProperty (P::group, juce::var(), nullptr)
         .setProperty (P::mute, false, nullptr)
         .setProperty (P::solo, false, nullptr)
         .setProperty (P::armed, false, nullptr);
        auto strip = t.getChildWithName (NodeType::Strip);
        strip.setProperty (P::fader, 0.0, nullptr).setProperty (P::pan, 0.0, nullptr);
        return strip;
    };

    // The source: everything up to its fader (Spec 21 Q57: fader, pan, sends never included).
    {
        auto strip = plainStrip (source.state);
        if (auto sends = strip.getChildWithName (P::sends); sends.isValid()) sends.removeAllChildren (nullptr);
        const auto instrumentId = source.getInstrument().getId();
        removeLanesWhere (source.state, [&] (const AutoLane& l)
        {
            if (l.getInsertId().isEmpty()) return true;                                // fader, pan, mute, sends
            return ! withInserts && l.getInsertId() != instrumentId;                    // the inserts' lanes
        });
        if (! withInserts)
            if (auto ins = strip.getChildWithName (P::inserts); ins.isValid()) ins.removeAllChildren (nullptr);
    }
    for (auto& id : keep)
    {
        if (id == source.getId() || id == master.getId()) continue;
        auto key = s.findTrack (id);
        auto strip = plainStrip (key.state);
        strip.setProperty (P::fader, -std::numeric_limits<double>::infinity(), nullptr);
        auto sends = strip.getChildWithName (P::sends);
        for (int i = sends.getNumChildren(); --i >= 0;)
        {
            Send snd (sends.getChild (i));
            if (snd.isSidechainOnly() && snd.getTarget() == source.getId()) sends.getChild (i).setProperty (P::preFader, true, nullptr);
            else sends.removeChild (i, nullptr);
        }
        removeLanesWhere (key.state, [] (const AutoLane& l) { return l.getInsertId().isEmpty(); });
    }
    {
        auto strip = plainStrip (master.state);
        for (auto* list : { &P::inserts, &P::sends })
            if (auto c = strip.getChildWithName (*list); c.isValid()) c.removeAllChildren (nullptr);
        removeLanesWhere (master.state, [] (const AutoLane&) { return true; });
    }

    // Only the clips in the plan.
    if (! plan.clips.isEmpty())
    {
        for (auto& lane : source.getClipLanes())
        {
            auto list = lane.state.getChildWithName (P::clips);
            for (int i = list.getNumChildren(); --i >= 0;)
            {
                auto c = list.getChild (i);
                if (plan.clips.contains (c[P::id].toString())) c.setProperty (P::muted, false, nullptr);
                else list.removeChild (i, nullptr);
            }
        }
    }
    // Consolidate leaves clip FX off; Vocal comp renders leave the comp FX ranges live.
    if (plan.consolidate)
        for (auto& lane : source.getClipLanes())
            for (auto& c : lane.getClips())
            {
                if (auto fx = c.state.getChildWithName (P::clipFx); fx.isValid()) c.state.removeChild (fx, nullptr);
                c.state.removeProperty (P::cutTail, nullptr);
            }
    if (source.getType() == TrackType::vocal && (plan.consolidate || plan.scope == Scope::clipOnly))
        if (auto fx = source.state.getChildWithName (P::clipFx); fx.isValid()) source.state.removeChild (fx, nullptr);

    // A range with a tail: nothing after the range may play into the tail.
    if (plan.cutToRange && plan.endTick > plan.startTick)
    {
        TimelineEditor te (d);
        const auto far = juce::jmax (te.songEndTick(), plan.endTick) + s.getTempoMap().ticksPerBar() * 4;
        te.deleteRange ({ plan.endTick, far, { source.getId() } });
        if (plan.startTick > 0) te.deleteRange ({ 0, plan.startTick, { source.getId() } });
    }
    return tree;
}

juce::Result apply (SongDocument& doc, const Plan& plan, const Rendered& r, juce::String* newTrackId, juce::String* newTakeId)
{
    if (doc.isReadOnly()) return juce::Result::fail ("This song is read-only.");
    auto s = doc.getSong();
    auto track = s.findTrack (plan.trackId);
    if (! track.isValid()) return juce::Result::fail (plan.trackName + " was deleted while it rendered.");
    if (plan.outcome == Outcome::replaceClip && ! s.findById (plan.clipId).isValid())
        return juce::Result::fail ("The clip was deleted while it rendered.");
    if (r.file.length <= 0) return juce::Result::fail ("The render is empty.");
    const auto map = s.getTempoMap();

    ScopedCommand cmd (doc, plan.consolidate ? "Consolidate" : "Render in place");
    SongEditor ed (doc);
    TimelineEditor te (doc);
    const auto audioId = ed.addAudioFile (r.file);
    if (audioId.isEmpty()) return juce::Result::fail ("Could not add the rendered file to the song.");

    switch (plan.outcome)
    {
        case Outcome::replaceClip:
            return ed.replaceClipAudio (plan.clipId, audioId, r.file.length);

        case Outcome::consolidate:
        {
            if (! plan.clips.isEmpty())
                for (auto& id : plan.clips) ed.deleteClip (id);
            else
                te.deleteRange ({ plan.startTick, plan.endTick, { plan.trackId } });
            const auto laneId = s.findById (plan.laneId).isValid() ? plan.laneId : te.firstLaneOf (plan.trackId);
            const auto id = ed.addAudioClip (laneId, audioId, plan.startUnits, plan.lock);
            if (id.isEmpty()) return juce::Result::fail ("Could not place the consolidated clip.");
            te.refreshAutoCrossfades (cmd.um());
            return juce::Result::ok();
        }

        case Outcome::newTake:
        {
            const auto take = ed.addTake (plan.trackId);
            const auto clip = ed.addAudioClip (take, audioId, plan.start, LockMode::time);   // wins its range in the comp
            if (clip.isEmpty()) return juce::Result::fail ("Could not add the take.");
            auto t = doc.getSong().findTrack (plan.trackId);
            ed.renameTake (take, "T" + juce::String (vocal::takeNumber (t, take)) + (plan.consolidate ? " cons" : " render"));
            if (newTakeId != nullptr) *newTakeId = take;
            return juce::Result::ok();
        }

        case Outcome::newTrack:
        {
            RenderTrackOptions o;
            o.sourceTrackId = plan.trackId;
            o.copyInserts = plan.scope == Scope::clipOnly && plan.trackType != TrackType::vocal;
            if (plan.wholeTrack)
            {
                o.muteTrack = true;
            }
            else if (plan.trackType == TrackType::vocal)
            {
                o.compFrom = plan.start;
                o.compTo = plan.end;
            }
            else if (! plan.clips.isEmpty())
            {
                o.muteClips = plan.clips;
            }
            else
            {
                // A range: the clips across its edges are split there, and the parts inside muted.
                te.splitRange ({ plan.startTick, plan.endTick, { plan.trackId } });
                for (auto& c : laneClips (doc.getSong().findTrack (plan.trackId), map))
                {
                    const auto sp = spanOf (c, map);
                    if (sp.start >= plan.startTick - 1 && sp.end <= plan.endTick + 1 && ! c.isMuted()) o.muteClips.add (c.getId());
                }
            }
            const auto newId = ed.addRenderTrack (o);
            if (newId.isEmpty()) return juce::Result::fail ("Could not add the render's track.");
            const auto lanes = doc.getSong().findTrack (newId).getLanes();
            if (lanes.empty()) return juce::Result::fail ("Could not add the render's track.");
            const auto laneId = lanes.front().getId();
            for (size_t i = 0; i < plan.pieces.size(); ++i)
            {
                const auto& piece = plan.pieces[i];
                const auto offset = piece.start - plan.start;
                if (offset < 0 || offset >= r.file.length) continue;
                const bool last = i + 1 == plan.pieces.size();
                const auto length = juce::jmin (r.file.length - offset, last ? r.file.length - offset : piece.end - piece.start);
                if (length <= 0) continue;
                const auto units = piece.lock == LockMode::beat ? piece.startTick : piece.start;
                const auto id = ed.addAudioClip (laneId, audioId, units, piece.lock);
                if (id.isNotEmpty()) ed.setClipBounds (id, units, length, offset);
            }
            if (newTrackId != nullptr) *newTrackId = newId;
            return juce::Result::ok();
        }
    }
    return juce::Result::ok();
}
} // namespace campus::render
