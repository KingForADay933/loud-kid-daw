// LKA Campus: take lanes, swipe comping, booth and record-range logic. AGPLv3.
#include "VocalLogic.h"
#include "../timeline/TimelineView.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace campus::vocal
{
int minRating (RatingFilter f)
{
    switch (f)
    {
        case RatingFilter::threeUp:  return 3;
        case RatingFilter::fourUp:   return 4;
        case RatingFilter::fiveOnly: return 5;
        case RatingFilter::all:      break;
    }
    return 0;
}

juce::String filterLabel (RatingFilter f)
{
    switch (f)
    {
        case RatingFilter::threeUp:  return "3 and up";
        case RatingFilter::fourUp:   return "4 and up";
        case RatingFilter::fiveOnly: return "5 only";
        case RatingFilter::all:      break;
    }
    return "All";
}

RatingFilter nextFilter (RatingFilter f)
{
    switch (f)
    {
        case RatingFilter::all:      return RatingFilter::threeUp;
        case RatingFilter::threeUp:  return RatingFilter::fourUp;
        case RatingFilter::fourUp:   return RatingFilter::fiveOnly;
        case RatingFilter::fiveOnly: break;
    }
    return RatingFilter::all;
}

int takeNumber (const Track& track, const juce::String& takeId)
{
    const auto takes = track.getTakes();
    for (size_t i = 0; i < takes.size(); ++i)
        if (takes[i].getId() == takeId) return (int) i + 1;
    return 0;
}

juce::String passLabel (const Take& take)
{
    const auto p = take.getPass();
    return p.isValid() && p.getNumber() > 0 ? "P" + juce::String (p.getNumber()) : juce::String();
}

juce::String takeName (const Track& track, const Take& take)
{
    const auto own = take.getName();
    return own.isNotEmpty() ? own : "T" + juce::String (takeNumber (track, take.getId()));
}

std::vector<Take> laneTakes (const Track& track, RatingFilter filter)
{
    std::set<juce::String> inComp;
    for (auto& s : track.getComp())
        if (s.take.isNotEmpty()) inComp.insert (s.take);
    const int min = minRating (filter);
    auto takes = track.getTakes();
    std::vector<Take> out;
    for (auto it = takes.rbegin(); it != takes.rend(); ++it)
        if (min == 0 || it->getRating() >= min || inComp.count (it->getId()) > 0)
            out.push_back (*it);
    return out;
}

Range swipeRange (const Take& take, juce::int64 a, juce::int64 b)
{
    if (b < a) std::swap (a, b);
    const auto s = juce::jmax (a, take.getStart());
    const auto e = juce::jmin (b, take.getStart() + take.getLength());
    return e > s ? Range { s, e } : Range {};
}

Range clickRange (const Track& track, const Take& take, juce::int64 position)
{
    // Take lanes hold clips (format 3): the click must land on one, and a gap fill stops at its edges.
    const auto under = take.clipAt (position);
    if (! under.isValid()) return {};
    const auto tStart = under.getStart(), tEnd = under.getStart() + under.getLength();
    const auto comp = track.getComp();
    const int i = Comp::segmentAt (comp, position);
    if (i >= 0 && comp[(size_t) i].take.isNotEmpty())
        return swipeRange (take, comp[(size_t) i].start, comp[(size_t) i].end());

    // A gap (silence or outside the comp): fill it, up to the take's own edges.
    juce::int64 lo = tStart, hi = tEnd;
    for (auto& s : comp)
    {
        if (s.take.isEmpty()) continue;
        if (s.end() <= position) lo = juce::jmax (lo, s.end());
        if (s.start > position) hi = juce::jmin (hi, s.start);
    }
    return hi > lo ? Range { lo, hi } : Range {};
}

juce::String neighbourTake (const Track& track, int segmentIndex, int dir, RatingFilter filter)
{
    const auto comp = track.getComp();
    if (segmentIndex < 0 || segmentIndex >= (int) comp.size() || dir == 0) return {};
    const auto& seg = comp[(size_t) segmentIndex];
    const auto lanes = laneTakes (track, filter);
    int at = -1;
    for (size_t i = 0; i < lanes.size(); ++i)
        if (lanes[i].getId() == seg.take) at = (int) i;
    // On silence, Down starts from the top lane and Up from the bottom one.
    if (at < 0) at = dir > 0 ? -1 : (int) lanes.size();
    for (int i = at + dir; i >= 0 && i < (int) lanes.size(); i += dir)
    {
        const auto& t = lanes[(size_t) i];
        if (t.covers (seg.start, seg.end()))
            return t.getId();
    }
    return {};
}

int boundaryNear (const std::vector<CompSegment>& comp, juce::int64 position, juce::int64 tolerance)
{
    int best = -1;
    juce::int64 bestDist = tolerance + 1;
    for (size_t i = 1; i < comp.size(); ++i)
    {
        if (comp[i - 1].end() != comp[i].start) continue;
        const auto d = std::abs (comp[i].start - position);
        if (d <= tolerance && d < bestDist) { best = (int) i; bestDist = d; }
    }
    return best;
}

juce::int64 boundaryFade (const CompSegment& s, int sampleRate)
{
    return s.fade >= 0 ? s.fade : (juce::int64) std::llround (0.010 * sampleRate);
}

juce::String inputName (int firstInput, bool stereo)
{
    return "in" + juce::String (firstInput + 1) + (stereo ? "+" + juce::String (firstInput + 2) : juce::String());
}

juce::StringArray inputChoices (const juce::StringArray& names, juce::StringArray* labels)
{
    juce::StringArray ids, text;
    for (int i = 0; i < names.size(); ++i)
    {
        ids.add (inputName (i, false));
        text.add ("In " + juce::String (i + 1) + (names[i].isNotEmpty() ? " (" + names[i] + ")" : juce::String()) + ", mono");
    }
    for (int i = 0; i + 1 < names.size(); i += 2)
    {
        ids.add (inputName (i, true));
        text.add ("In " + juce::String (i + 1) + "+" + juce::String (i + 2) + ", stereo");
    }
    if (ids.isEmpty()) { ids.add ("in1"); text.add ("In 1, mono"); }
    if (labels != nullptr) *labels = text;
    return ids;
}

juce::String nextVocalName (const Song& song)
{
    std::set<juce::String> used;
    for (auto& t : song.getTracks()) used.insert (t.getName());
    for (int n = 1;; ++n)
        if (used.count ("Vocal " + juce::String (n)) == 0) return "Vocal " + juce::String (n);
}

Track existingBooth (const Song& song)
{
    for (auto& t : song.getTracks())
        if (t.getType() == TrackType::vocal && t.state[P::input].toString().isNotEmpty())
            return t;
    return {};
}

double estimatedRoundTripMs (int bufferSize, double sampleRate)
{
    if (sampleRate <= 0) sampleRate = 48000.0;
    return 2.0 * bufferSize * 1000.0 / sampleRate + 2.0;
}

RollPlan rollPlan (const std::optional<Range>& range, juce::int64 playhead, const RollSettings& roll, juce::int64 bar)
{
    return range ? planRoll (range->start, range->end, roll.pre(), roll.post(), bar, ticksPerQuarter)
                 : planRoll (playhead, -1, roll.pre(), 0.0, bar, ticksPerQuarter);
}

juce::String describeRoll (const RollPlan& p, const TempoMap& map)
{
    if (! p.hasPreroll() && ! p.hasPostroll()) return {};
    auto bars = [&] (juce::int64 ticks)
    {
        const double b = (double) ticks / (double) map.ticksPerBar();
        const bool whole = std::abs (b - std::round (b)) < 0.005;
        return juce::String (b, whole ? 0 : 2) + (whole && std::llround (b) == 1 ? " bar" : " bars");
    };
    juce::String s;
    if (p.countIn > 0) s << bars (p.countIn) << " of clicks, ";
    if (p.start < p.in) s << bars (p.in - p.start) << " of pre-roll, ";
    s << "recording from " << formatBarsBeats (p.in, map);
    if (p.out >= 0) s << " to " << formatBarsBeats (p.out, map);
    if (p.hasPostroll()) s << ", then " << bars (p.stop - p.out) << " of post-roll";
    return s.substring (0, 1).toUpperCase() + s.substring (1) + ".";
}

std::optional<Range> recordRange (const Song& song, const Range& selection)
{
    auto punch = song.state.getChildWithName (NodeType::Punch);
    if (punch.isValid() && (bool) punch[P::enabled] && (juce::int64) punch[P::end] > (juce::int64) punch[P::start])
        return Range { (juce::int64) punch[P::start], (juce::int64) punch[P::end] };
    if (! selection.isEmpty()) return selection;
    return std::nullopt;
}

bool anyArmed (const Song& song)
{
    for (auto& t : song.getTracks())
        if (t.isArmed()) return true;
    return false;
}

juce::String trackToArm (const Song& song, const juce::String& focused)
{
    auto f = song.findTrack (focused);
    if (f.isValid() && (f.getType() == TrackType::vocal || f.getType() == TrackType::audio)) return f.getId();
    for (auto& t : song.getTracks())
        if (t.getType() == TrackType::vocal) return t.getId();
    return {};
}
} // namespace campus::vocal
