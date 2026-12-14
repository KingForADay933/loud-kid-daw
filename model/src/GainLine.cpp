// LKA Campus session model: clip gain line. AGPLv3.
#include "GainLine.h"
#include <cmath>

namespace campus::gain
{
double clampDb (double db)
{
    if (std::isnan (db)) return 0.0;
    db = juce::jlimit (minDb, maxDb, db);
    return std::round (db * 10.0) / 10.0;
}

double shape (double x, double curve)
{
    x = juce::jlimit (0.0, 1.0, x);
    curve = juce::jlimit (-1.0, 1.0, curve);
    if (std::abs (curve) < 1.0e-6) return x;
    // curve +1: x^(1/4) (most of the change early); -1: x^4.
    return std::pow (x, std::pow (4.0, -curve));
}

void normalise (Line& line)
{
    std::stable_sort (line.begin(), line.end(), [] (const Point& a, const Point& b) { return a.pos < b.pos; });
    Line out;
    for (auto& p : line)
    {
        if (! out.empty() && out.back().pos == p.pos) out.back() = p;
        else out.push_back (p);
    }
    line = std::move (out);
}

Line fromVar (const juce::var& v)
{
    Line line;
    if (auto* arr = v.getArray())
        for (auto& pt : *arr)
            if (auto* a = pt.getArray(); a != nullptr && a->size() >= 2)
            {
                Point p;
                p.pos = juce::jmax<juce::int64> (0, (juce::int64) (*a)[0]);
                p.db = clampDb ((double) (*a)[1]);
                p.curve = a->size() > 2 ? juce::jlimit (-1.0, 1.0, (double) (*a)[2]) : 0.0;
                line.push_back (p);
            }
    normalise (line);
    return line;
}

juce::var toVar (const Line& line)
{
    if (line.empty()) return {};
    juce::Array<juce::var> arr;
    for (auto& p : line)
    {
        juce::Array<juce::var> pt { juce::var (p.pos), juce::var (clampDb (p.db)) };
        const double c = std::round (juce::jlimit (-1.0, 1.0, p.curve) * 100.0) / 100.0;
        if (std::abs (c) >= 0.005) pt.add (c);
        arr.add (juce::var (pt));
    }
    return juce::var (arr);
}

double valueAt (const Line& line, double pos)
{
    if (line.empty()) return 0.0;
    if (pos <= (double) line.front().pos) return line.front().db;
    if (pos >= (double) line.back().pos) return line.back().db;
    auto it = std::upper_bound (line.begin(), line.end(), pos, [] (double p, const Point& pt) { return p < (double) pt.pos; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const double span = (double) (b.pos - a.pos);
    if (span <= 0) return b.db;
    return a.db + (b.db - a.db) * shape ((pos - (double) a.pos) / span, a.curve);
}

int addPoint (Line& line, juce::int64 pos, double db)
{
    Point p;
    p.pos = juce::jmax<juce::int64> (0, pos);
    p.db = clampDb (std::isnan (db) ? valueAt (line, (double) p.pos) : db);
    // A point inside a bent segment splits it; both halves keep the bend.
    line.push_back (p);
    normalise (line);
    for (int i = 0; i < (int) line.size(); ++i)
        if (line[(size_t) i].pos == p.pos)
        {
            if (i > 0) line[(size_t) i].curve = line[(size_t) i - 1].curve;
            return i;
        }
    return -1;
}

void raiseRange (Line& line, juce::int64 from, juce::int64 to, double deltaDb, juce::int64 ramp)
{
    if (to <= from) return;
    ramp = juce::jmax<juce::int64> (1, ramp);
    const double before = valueAt (line, (double) (from - ramp));
    const double atFrom = valueAt (line, (double) from);
    const double atEnd = valueAt (line, (double) (to - 1));
    const double after = valueAt (line, (double) (to - 1 + ramp));
    for (auto& p : line)
        if (p.pos >= from && p.pos < to)
            p.db = clampDb (p.db + deltaDb);
    auto put = [&] (juce::int64 pos, double db)
    {
        for (auto& p : line) if (p.pos == pos) { p.db = clampDb (db); return; }
        line.push_back ({ juce::jmax<juce::int64> (0, pos), clampDb (db), 0.0 });
    };
    put (from, atFrom + deltaDb);
    put (to - 1, atEnd + deltaDb);
    if (from > 0) put (juce::jmax<juce::int64> (0, from - ramp), before);
    put (to - 1 + ramp, after);
    normalise (line);
}

void raiseAll (Line& line, double deltaDb)
{
    for (auto& p : line) p.db = clampDb (p.db + deltaDb);
}

int pointNear (const Line& line, double pos, double maxDistance)
{
    int best = -1;
    double bestD = maxDistance;
    for (int i = 0; i < (int) line.size(); ++i)
    {
        const double d = std::abs ((double) line[(size_t) i].pos - pos);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}
} // namespace campus::gain
