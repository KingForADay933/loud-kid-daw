// LKA Campus timeline: clip gain edits. AGPLv3.
#include "ClipGain.h"
#include <cmath>

namespace campus::clipgain
{
double dbToFrac (double db)
{
    db = juce::jlimit (gain::minDb, gain::maxDb, db);
    if (db >= 0.0) return 0.75 + 0.25 * db / gain::maxDb;
    return 0.75 * std::pow ((db - gain::minDb) / -gain::minDb, 3.0);
}

double fracToDb (double frac)
{
    frac = juce::jlimit (0.0, 1.0, frac);
    if (frac >= 0.75) return (frac - 0.75) / 0.25 * gain::maxDb;
    return gain::minDb + -gain::minDb * std::cbrt (frac / 0.75);
}

double totalDbAt (const Clip& c, juce::int64 fileSample)
{
    double db = c.getGainDb();
    if (c.hasGainLine())
        db += gain::valueAt (gain::fromVar (c.getGainLine()), (double) fileSample);
    return db;
}

float gainAt (const Clip& c, juce::int64 fileSample)
{
    const double db = totalDbAt (c, fileSample);
    return db <= gain::minDb ? 0.0f : (float) std::pow (10.0, db / 20.0);
}

juce::String readout (double db)
{
    db = std::round (db * 10.0) / 10.0;
    if (db <= gain::minDb) return "-inf dB";
    return (db > 0.0 ? "+" : "") + juce::String (db, 1) + " dB";
}

int nudgeClips (SongDocument& doc, const juce::StringArray& clipIds, double deltaDb)
{
    if (doc.isReadOnly()) return 0;
    ScopedCommand cmd (doc, "Clip gain");
    SongEditor ed (doc);
    int n = 0;
    auto song = doc.getSong();
    for (auto& id : clipIds)
    {
        Clip c (song.findById (id));
        if (! c.isValid() || c.getKind() != ClipKind::audio) continue;
        ed.setClipGain (id, juce::jlimit (gain::minDb, gain::maxDb, c.getGainDb() + deltaDb));
        ++n;
    }
    return n;
}

std::vector<Clip> audioClipsIn (const Song& song, const TimeRange& r)
{
    std::vector<Clip> out;
    const auto map = song.getTempoMap();
    const auto a = map.ticksToSamples (r.start), b = map.ticksToSamples (r.end);
    for (auto& id : r.trackIds)
        for (auto& lane : song.findTrack (id).getClipLanes())
            for (auto& c : lane.getClips())
            {
                if (c.getKind() != ClipKind::audio) continue;
                const auto s = c.getStartSamples (map);
                if (s < b && s + c.getLength() > a) out.push_back (c);
            }
    return out;
}

int nudgeRange (SongDocument& doc, const TimeRange& r, double deltaDb, juce::int64 ramp)
{
    if (doc.isReadOnly() || r.isEmpty()) return 0;
    ScopedCommand cmd (doc, "Clip gain");
    SongEditor ed (doc);
    auto song = doc.getSong();
    const auto map = song.getTempoMap();
    const auto a = map.ticksToSamples (r.start), b = map.ticksToSamples (r.end);
    int n = 0;
    for (auto& c : audioClipsIn (song, r))
    {
        const auto s = c.getStartSamples (map);
        // The range in the clip's file samples.
        const auto from = c.getOffset() + juce::jmax<juce::int64> (0, a - s);
        const auto to = c.getOffset() + juce::jmin (c.getLength(), b - s);
        if (to <= from) continue;
        auto line = gain::fromVar (c.getGainLine());
        gain::raiseRange (line, from, to, deltaDb, ramp);
        ed.setClipGainLine (c.getId(), gain::toVar (line));
        ++n;
    }
    return n;
}

void insertTimeInFxRanges (const Track& t, juce::int64 at, juce::int64 length, juce::UndoManager* um)
{
    for (auto& r : t.getFxRanges())
    {
        if (r.getStart() >= at) r.state.setProperty (P::start, r.getStart() + length, um);
        else if (r.getEnd() > at) r.state.setProperty (P::length, r.getLength() + length, um);
    }
}

void deleteTimeInFxRanges (const Track& t, juce::int64 start, juce::int64 end, juce::UndoManager* um)
{
    const auto gap = end - start;
    for (auto& r : t.getFxRanges())
    {
        const auto a = r.getStart(), b = r.getEnd();
        if (b <= start) continue;
        if (a >= end) { r.state.setProperty (P::start, a - gap, um); continue; }
        // Overlaps the deleted time: keep what is left, closed up.
        const auto keep = juce::jmax<juce::int64> (0, start - a) + juce::jmax<juce::int64> (0, b - end);
        if (keep <= 0) { r.state.getParent().removeChild (r.state, um); continue; }
        r.state.setProperty (P::start, juce::jmin (a, start), um).setProperty (P::length, keep, um);
    }
    auto ranges = t.state.getChildWithName (P::clipFx);
    if (ranges.isValid() && ranges.getNumChildren() == 0)
        { auto tree = t.state; tree.removeChild (ranges, um); }
}
} // namespace campus::clipgain
