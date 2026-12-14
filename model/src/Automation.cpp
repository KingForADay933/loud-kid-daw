// LKA Campus session model: automation lanes (Spec 18). AGPLv3.
#include "Automation.h"
#include "GainLine.h"
#include <algorithm>
#include <cmath>

namespace campus::autom
{
namespace
{
constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr double cycleTicks = 960.0;   // pulse and sine segments: one cycle per beat

double frac (double x) { return x - std::floor (x); }

void sortPoints (Points& p)
{
    std::stable_sort (p.begin(), p.end(), [] (const Point& a, const Point& b) { return a.tick < b.tick; });
    Points out;
    for (auto& pt : p)
    {
        if (! out.empty() && std::abs (out.back().tick - pt.tick) < 0.5) out.back() = pt;
        else out.push_back (pt);
    }
    p.swap (out);
}

void eraseInside (Points& p, double from, double to, bool inclusive)
{
    p.erase (std::remove_if (p.begin(), p.end(), [&] (const Point& pt)
             { return inclusive ? (pt.tick >= from && pt.tick <= to) : (pt.tick > from && pt.tick < to); }), p.end());
}

void put (Points& p, double tick, double value, Shape shape = Shape::linear, double curve = 0)
{
    eraseInside (p, tick - 0.5, tick + 0.5, false);
    Point pt { tick, value, curve, shape };
    auto it = std::upper_bound (p.begin(), p.end(), tick, [] (double t, const Point& q) { return t < q.tick; });
    p.insert (it, pt);
}

double segmentValue (const Point& a, const Point& b, double tick)
{
    const double len = b.tick - a.tick;
    if (len <= 0) return b.value;
    const double x = juce::jlimit (0.0, 1.0, (tick - a.tick) / len);
    const double dv = b.value - a.value;
    switch (a.shape)
    {
        case Shape::linear: return a.value + dv * gain::shape (x, a.curve);
        case Shape::smooth: return a.value + dv * (x * x * (3.0 - 2.0 * x));
        case Shape::hold:   return a.value;
        case Shape::stairs: return a.value + dv * juce::jmin (3.0, std::floor (x * 4.0)) / 3.0;
        case Shape::pulse:  return frac ((tick - a.tick) / cycleTicks) < 0.5 ? b.value : a.value;
        case Shape::sine:   return a.value + dv * (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (tick - a.tick) / cycleTicks));
    }
    return a.value;
}

juce::uint32 hash (juce::int64 n)
{
    auto x = (juce::uint32) (n * 2654435761u) ^ 0x9e3779b9u;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
} // namespace

juce::String shapeName (Shape s)
{
    switch (s)
    {
        case Shape::linear: return "Linear";
        case Shape::smooth: return "Smooth";
        case Shape::hold:   return "Hold";
        case Shape::stairs: return "Stairs";
        case Shape::pulse:  return "Pulse";
        case Shape::sine:   return "Sine";
    }
    return {};
}

juce::String toString (Mode m)
{
    switch (m)
    {
        case Mode::off: return "off";
        case Mode::read: return "read";
        case Mode::touch: return "touch";
        case Mode::latch: return "latch";
        case Mode::write: return "write";
    }
    return "read";
}

Mode modeFrom (const juce::String& s)
{
    if (s == "off") return Mode::off;
    if (s == "touch") return Mode::touch;
    if (s == "latch") return Mode::latch;
    if (s == "write") return Mode::write;
    return Mode::read;
}

juce::String modeName (Mode m)
{
    auto s = toString (m);
    return s.substring (0, 1).toUpperCase() + s.substring (1);
}

juce::String waveName (Wave w)
{
    switch (w)
    {
        case Wave::sine: return "Sine";
        case Wave::triangle: return "Triangle";
        case Wave::square: return "Square";
        case Wave::saw: return "Saw";
        case Wave::random: return "Random steps";
    }
    return {};
}

Lfo lfoFrom (const juce::var& v)
{
    Lfo l;
    if (v.getDynamicObject() == nullptr) return l;
    l.on = (bool) v.getProperty ("on", false);
    l.rateTicks = juce::jmax (15.0, (double) v.getProperty ("rate", 960.0));
    const auto w = v.getProperty ("wave", "sine").toString();
    l.wave = w == "triangle" ? Wave::triangle : w == "square" ? Wave::square : w == "saw" ? Wave::saw
           : w == "random" ? Wave::random : Wave::sine;
    l.depth = juce::jlimit (0.0, 1.0, (double) v.getProperty ("depth", 1.0));
    l.phase = juce::jlimit (0.0, 1.0, (double) v.getProperty ("phase", 0.0));
    return l;
}

juce::var toVar (const Lfo& l)
{
    if (l == Lfo {}) return {};
    auto* o = new juce::DynamicObject();
    const char* waves[] { "sine", "triangle", "square", "saw", "random" };
    o->setProperty ("on", l.on);
    o->setProperty ("rate", std::round (l.rateTicks * 100.0) / 100.0);
    o->setProperty ("wave", waves[(int) l.wave]);
    o->setProperty ("depth", std::round (l.depth * 1000.0) / 1000.0);
    o->setProperty ("phase", std::round (l.phase * 1000.0) / 1000.0);
    return juce::var (o);
}

std::vector<std::pair<juce::String, double>> lfoRates()
{
    std::vector<std::pair<juce::String, double>> r;
    const std::pair<const char*, double> base[] { { "1/1", 3840 }, { "1/2", 1920 }, { "1/4", 960 }, { "1/8", 480 }, { "1/16", 240 }, { "1/32", 120 } };
    for (auto& b : base) r.push_back ({ b.first, b.second });
    for (auto& b : base) r.push_back ({ juce::String (b.first) + " T", b.second * 2.0 / 3.0 });
    for (auto& b : base) r.push_back ({ juce::String (b.first) + " .", b.second * 1.5 });
    return r;
}

// ---- Range ----------------------------------------------------------------------------------

double faderDbToPos (double db)
{
    if (! std::isfinite (db) || db <= silenceDb + 0.01) return 0.0;
    if (db <= -60.0) return 0.0013;
    if (db >= 0.0) return 0.8 + juce::jmin (db, 6.0) / 6.0 * 0.2;
    return 0.8 + db / 60.0 * 0.8;
}

double faderPosToDb (double pos)
{
    if (pos <= 0.001) return silenceDb;
    if (pos >= 0.8) return juce::jmin (6.0, (pos - 0.8) / 0.2 * 6.0);
    return -60.0 * (0.8 - pos) / 0.8;
}

double Range::toNorm (double v) const
{
    switch (scale)
    {
        case Scale::fader: return faderDbToPos (v);
        case Scale::toggle: return v >= 0.5 ? 1.0 : 0.0;
        case Scale::linear: return max > min ? juce::jlimit (0.0, 1.0, (v - min) / (max - min)) : 0.0;
        case Scale::skewed:
        {
            const double p = max > min ? juce::jlimit (0.0, 1.0, (v - min) / (max - min)) : 0.0;
            return std::pow (p, skew);
        }
    }
    return 0.0;
}

double Range::fromNorm (double n) const
{
    n = juce::jlimit (0.0, 1.0, n);
    double v = 0;
    switch (scale)
    {
        case Scale::fader: v = faderPosToDb (n); break;
        case Scale::toggle: v = n >= 0.5 ? 1.0 : 0.0; break;
        case Scale::linear: v = min + (max - min) * n; break;
        case Scale::skewed: v = min + (max - min) * (skew > 0 ? std::pow (n, 1.0 / skew) : n); break;
    }
    return round (v);
}

double Range::clamp (double v) const
{
    if (std::isnan (v)) return def;
    if (scale == Scale::fader) return juce::jlimit (silenceDb, max, v);
    if (scale == Scale::toggle) return v >= 0.5 ? 1.0 : 0.0;
    return juce::jlimit (juce::jmin (min, max), juce::jmax (min, max), v);
}

double Range::round (double v) const
{
    v = clamp (v);
    if (scale == Scale::toggle) return v;
    if (interval > 0) return clamp (min + std::round ((v - min) / interval) * interval);
    if (scale == Scale::fader || unit == "dB") return std::round (v * 100.0) / 100.0;
    return std::round (v * 10000.0) / 10000.0;
}

double Range::tolerance() const
{
    if (scale == Scale::toggle) return 0.5;
    if (scale == Scale::fader || unit == "dB") return 0.5;
    return 0.01 * std::abs (max - min);
}

juce::String Range::format (double v) const
{
    if (std::isnan (v)) return "-";
    if (scale == Scale::fader)
    {
        if (v <= silenceDb + 0.01) return "-inf dB";
        const double r = std::round (v * 10.0) / 10.0;
        return (r > 0.04 ? "+" : "") + juce::String (std::abs (r) < 0.05 ? 0.0 : r, 1) + " dB";
    }
    if (unit == "pan")
    {
        const int n = (int) std::round (std::abs (v) * 50.0);
        return n == 0 ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (n);
    }
    if (unit == "mute") return v >= 0.5 ? "Muted" : "On";
    if (unit == "bypass") return v >= 0.5 ? "Bypassed" : "On";
    if (scale == Scale::toggle) return v >= 0.5 ? "On" : "Off";
    const int decimals = interval >= 1.0 ? 0 : std::abs (max - min) >= 100.0 ? 0 : std::abs (max - min) >= 10.0 ? 1 : 2;
    return juce::String (v, decimals) + (unit.isNotEmpty() ? " " + unit : juce::String());
}

Range stripRange (const juce::String& id)
{
    Range r;
    if (id == ParamId::fader || id.startsWith (ParamId::sendPrefix))
    {
        r.min = silenceDb; r.max = 6.0; r.def = 0.0; r.scale = Range::Scale::fader; r.unit = "dB";
        if (id.startsWith (ParamId::sendPrefix)) r.def = silenceDb;
    }
    else if (id == ParamId::pan) { r.min = -1; r.max = 1; r.def = 0; r.unit = "pan"; }
    else if (id == ParamId::mute) { r.scale = Range::Scale::toggle; r.unit = "mute"; }
    else if (id == ParamId::bypass) { r.scale = Range::Scale::toggle; r.unit = "bypass"; }
    return r;
}

// ---- Reading --------------------------------------------------------------------------------

Points pointsFrom (const juce::var& v)
{
    Points out;
    if (auto* arr = v.getArray())
        for (auto& item : *arr)
        {
            auto* a = item.getArray();
            if (a == nullptr || a->size() < 2) continue;
            const double t = (*a)[0], val = (*a)[1];
            if (! std::isfinite (t) || std::isnan (val)) continue;
            Point p { t, std::isfinite (val) ? val : silenceDb };
            if (a->size() > 2) p.curve = juce::jlimit (-1.0, 1.0, (double) (*a)[2]);
            if (a->size() > 3) p.shape = (Shape) juce::jlimit (0, numShapes - 1, (int) (*a)[3]);
            out.push_back (p);
        }
    sortPoints (out);
    return out;
}

juce::var toVar (const Points& points, const Range& range)
{
    if (points.empty()) return {};
    juce::Array<juce::var> arr;
    for (auto& p : points)
    {
        juce::Array<juce::var> a;
        a.add ((juce::int64) std::llround (p.tick));
        a.add (range.round (p.value));
        const double c = std::round (p.curve * 100.0) / 100.0;
        if (std::abs (c) > 0 || p.shape != Shape::linear) a.add (c);
        if (p.shape != Shape::linear) a.add ((int) p.shape);
        arr.add (juce::var (a));
    }
    return juce::var (arr);
}

double valueAt (const Points& p, double tick, bool toggle)
{
    if (p.empty()) return nan;
    if (tick <= p.front().tick) return p.front().value;
    if (tick >= p.back().tick) return p.back().value;
    auto it = std::upper_bound (p.begin(), p.end(), tick, [] (double t, const Point& q) { return t < q.tick; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    if (toggle) return a.value;
    return segmentValue (a, b, tick);
}

const ClipData* clipAt (const Lane& lane, double tick)
{
    for (auto& c : lane.clips)
    {
        if (tick < c.start) break;
        if (tick < c.end()) return &c;
    }
    return nullptr;
}

double lfoNorm (const Lfo& l, double t, double centre)
{
    const double cycles = t / juce::jmax (1.0, l.rateTicks) + l.phase;
    const double ph = frac (cycles);
    double w = 0;
    switch (l.wave)
    {
        case Wave::sine:     w = std::sin (juce::MathConstants<double>::twoPi * ph); break;
        case Wave::triangle: w = ph < 0.25 ? 4.0 * ph : ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0; break;
        case Wave::square:   w = ph < 0.5 ? 1.0 : -1.0; break;
        case Wave::saw:      w = 2.0 * ph - 1.0; break;
        case Wave::random:   w = (double) (hash ((juce::int64) std::floor (cycles)) & 0xffff) / 32767.5 - 1.0; break;
    }
    return juce::jlimit (0.0, 1.0, centre + 0.5 * l.depth * w);
}

void prepareClip (ClipData& c, const Range& r)
{
    if (c.points.empty()) { c.centre = 0.5; return; }
    double sum = 0;
    for (auto& p : c.points) sum += r.toNorm (p.value);
    c.centre = sum / (double) c.points.size();
}

double valueAt (const Lane& lane, double tick)
{
    if (auto* c = clipAt (lane, tick))
    {
        if (c->lfo.on)
        {
            const double v = lane.range.fromNorm (lfoNorm (c->lfo, tick - c->start, c->centre));
            return lane.range.isToggle() ? (v >= 0.5 ? 1.0 : 0.0) : v;
        }
        if (! c->points.empty())
            return valueAt (c->points, tick - c->start, lane.range.isToggle());
    }
    return valueAt (lane.points, tick, lane.range.isToggle());
}

// ---- Editing --------------------------------------------------------------------------------

int addPoint (Points& p, double tick, double value, bool toggle)
{
    if (std::isnan (value)) value = valueAt (p, tick, toggle);
    if (std::isnan (value)) value = 0;
    put (p, tick, value);
    for (int i = 0; i < (int) p.size(); ++i)
        if (std::abs (p[(size_t) i].tick - tick) < 0.5) return i;
    return -1;
}

int pointNear (const Points& p, double tick, double maxTicks)
{
    int best = -1;
    double bestD = maxTicks;
    for (int i = 0; i < (int) p.size(); ++i)
    {
        const double d = std::abs (p[(size_t) i].tick - tick);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

int segmentAt (const Points& p, double tick)
{
    for (int i = 0; i + 1 < (int) p.size(); ++i)
        if (tick >= p[(size_t) i].tick && tick < p[(size_t) i + 1].tick) return i;
    return -1;
}

void pinRange (Points& p, double from, double to, bool toggle, double ramp)
{
    if (p.empty()) return;
    if (toggle)
    {
        const double a = valueAt (p, from, true), b = valueAt (p, to, true);
        put (p, from, a, Shape::hold);
        put (p, to, b, Shape::hold);
        return;
    }
    ramp = juce::jmax (1.0, ramp);
    const double a0 = valueAt (p, from - ramp), a = valueAt (p, from);
    const double b = valueAt (p, to), b1 = valueAt (p, to + ramp);
    if (from - ramp >= 0) put (p, from - ramp, a0);
    put (p, from, a);
    put (p, to, b);
    put (p, to + ramp, b1);
}

void raiseRange (Points& p, double from, double to, double deltaNorm, const Range& r, double ramp)
{
    if (p.empty() || to <= from) return;
    pinRange (p, from, to, r.isToggle(), ramp);
    for (auto& pt : p)
        if (pt.tick >= from - 0.5 && pt.tick <= to + 0.5)
            pt.value = r.fromNorm (r.toNorm (pt.value) + deltaNorm);
}

void clearRange (Points& p, double from, double to, bool toggle)
{
    if (p.empty() || to <= from) return;
    const double a = valueAt (p, from, toggle), b = valueAt (p, to, toggle);
    eraseInside (p, from, to, true);
    put (p, from, a, toggle ? Shape::hold : Shape::linear);
    put (p, to, b, toggle ? Shape::hold : Shape::linear);
}

juce::String rangeShapeName (RangeShape s)
{
    switch (s)
    {
        case RangeShape::rampUp: return "Ramp up";
        case RangeShape::rampDown: return "Ramp down";
        case RangeShape::hold: return "Hold";
        case RangeShape::stairs: return "Stairs";
        case RangeShape::pulse: return "Pulse";
        case RangeShape::sine: return "Sine";
        case RangeShape::square: return "Square";
    }
    return {};
}

void drawRangeShape (Points& p, double from, double to, RangeShape shape, double grid, double lowN, double highN, const Range& r)
{
    if (to <= from) return;
    grid = juce::jmax (1.0, grid);
    const bool hadBefore = ! p.empty() && p.front().tick < from;
    const bool hadAfter = ! p.empty() && p.back().tick > to;
    const double before = valueAt (p, from, r.isToggle());
    const double after = valueAt (p, to, r.isToggle());
    eraseInside (p, from - 1, to, true);
    const double lo = r.fromNorm (lowN), hi = r.fromNorm (highN);

    Points s;
    auto add = [&] (double t, double v, Shape sh = Shape::linear) { if (t < to) s.push_back ({ t, v, 0.0, sh }); };
    const int cells = juce::jmax (1, (int) std::ceil ((to - from) / grid - 1.0e-9));
    switch (shape)
    {
        case RangeShape::rampUp: add (from, lo); break;
        case RangeShape::rampDown: add (from, hi); break;
        case RangeShape::hold: add (from, std::isnan (before) ? hi : before, Shape::hold); break;
        case RangeShape::stairs:
            for (int k = 0; k < cells; ++k)
                add (from + k * grid, cells == 1 ? hi : r.fromNorm (lowN + (highN - lowN) * k / (cells - 1)), Shape::hold);
            break;
        case RangeShape::pulse:
            for (int k = 0; k < cells; ++k) { add (from + k * grid, hi, Shape::hold); add (from + k * grid + grid / 4, lo, Shape::hold); }
            break;
        case RangeShape::square:
            for (int k = 0; k < cells; ++k) { add (from + k * grid, hi, Shape::hold); add (from + k * grid + grid / 2, lo, Shape::hold); }
            break;
        case RangeShape::sine:
            for (int k = 0; k < cells; ++k) { add (from + k * grid, lo, Shape::smooth); add (from + k * grid + grid / 2, hi, Shape::smooth); }
            break;
    }
    // The shape's last value runs to the range end, then the line goes back to what it was.
    double last = s.empty() ? lo : s.back().value;
    if (shape == RangeShape::rampUp) last = hi;
    if (shape == RangeShape::rampDown) last = lo;
    if (shape == RangeShape::rampUp || shape == RangeShape::rampDown || s.empty() || s.back().tick < to - 1)
        s.push_back ({ to - 1, last, 0.0, Shape::linear });
    if (hadBefore && from >= 1) put (p, from - 1, before);
    for (auto& pt : s) put (p, pt.tick, r.round (pt.value), pt.shape, pt.curve);
    if (hadAfter || hadBefore) put (p, to, std::isnan (after) ? last : after);
}

Points thin (const std::vector<std::pair<double, double>>& pass, double tol, bool toggle)
{
    Points out;
    if (pass.empty()) return out;
    if (toggle)
    {
        double last = nan;
        for (auto& [t, v] : pass)
        {
            const double b = v >= 0.5 ? 1.0 : 0.0;
            if (std::isnan (last) || b != last) { out.push_back ({ t, b, 0.0, Shape::hold }); last = b; }
        }
        if (out.back().tick < pass.back().first) out.push_back ({ pass.back().first, last, 0.0, Shape::hold });
        return out;
    }
    // Ramer-Douglas-Peucker on the value axis, iterative.
    const int n = (int) pass.size();
    std::vector<bool> keep ((size_t) n, false);
    keep[0] = keep[(size_t) n - 1] = true;
    std::vector<std::pair<int, int>> stack { { 0, n - 1 } };
    while (! stack.empty())
    {
        auto [a, b] = stack.back();
        stack.pop_back();
        if (b - a < 2) continue;
        const auto& pa = pass[(size_t) a];
        const auto& pb = pass[(size_t) b];
        double worst = -1; int at = -1;
        for (int i = a + 1; i < b; ++i)
        {
            const auto& q = pass[(size_t) i];
            const double x = pb.first > pa.first ? (q.first - pa.first) / (pb.first - pa.first) : 0.0;
            const double d = std::abs (q.second - (pa.second + (pb.second - pa.second) * x));
            if (d > worst) { worst = d; at = i; }
        }
        if (worst > tol && at > 0)
        {
            keep[(size_t) at] = true;
            stack.push_back ({ a, at });
            stack.push_back ({ at, b });
        }
    }
    for (int i = 0; i < n; ++i)
        if (keep[(size_t) i]) out.push_back ({ pass[(size_t) i].first, pass[(size_t) i].second });
    sortPoints (out);
    return out;
}

void writePass (Points& p, double from, double to, const std::vector<std::pair<double, double>>& pass, const Range& r)
{
    if (pass.empty() || to < from) return;
    // Punch in and out of what was there (Spec 18): the old line runs up to the pass and carries
    // on after it, with a one-tick step at each end.
    const bool toggle = r.isToggle();
    const bool had = ! p.empty();
    const double before = had ? valueAt (p, from, toggle) : 0.0;
    const double after = had ? valueAt (p, to, toggle) : 0.0;
    const Shape edge = toggle ? Shape::hold : Shape::linear;
    eraseInside (p, from - 1.0, to + 1.0, true);
    if (had && from >= 1.0) put (p, from - 1.0, r.round (before), edge);
    for (auto& pt : thin (pass, r.tolerance(), toggle))
        put (p, pt.tick, r.round (pt.value), pt.shape);
    if (had) put (p, to + 1.0, r.round (after), edge);
}

Points extract (const Points& p, double from, double to, bool toggle)
{
    Points out;
    if (p.empty() || to <= from) return out;
    const Shape edge = toggle ? Shape::hold : Shape::linear;
    out.push_back ({ 0.0, valueAt (p, from, toggle), 0.0, edge });
    for (auto& pt : p)
        if (pt.tick > from && pt.tick < to)
            out.push_back ({ pt.tick - from, pt.value, pt.curve, pt.shape });
    // Keep the shape of the segment that runs into the range.
    if (auto i = segmentAt (p, from); i >= 0 && ! toggle) { out.front().shape = p[(size_t) i].shape; }
    out.push_back ({ to - from, valueAt (p, to, toggle), 0.0, edge });
    sortPoints (out);
    return out;
}

namespace
{
void paste (Points& p, const Points& seg, double dest, bool toggle)
{
    if (seg.empty()) return;
    const double len = seg.back().tick;
    if (! p.empty()) clearRange (p, dest, dest + len, toggle);
    eraseInside (p, dest, dest + len, true);
    for (auto& pt : seg) put (p, dest + pt.tick, pt.value, pt.shape, pt.curve);
}
}

void moveRange (Points& p, double from, double to, double delta, bool toggle)
{
    if (p.empty() || to <= from || std::abs (delta) < 0.5) return;
    auto seg = extract (p, from, to, toggle);
    clearRange (p, from, to, toggle);
    paste (p, seg, from + delta, toggle);
}

void copyRange (Points& p, double from, double to, double dest, bool toggle)
{
    if (p.empty() || to <= from) return;
    auto seg = extract (p, from, to, toggle);
    paste (p, seg, dest, toggle);
}

void insertTime (Points& p, double at, double length)
{
    if (p.empty() || length <= 0) return;
    const double v = valueAt (p, at);
    const bool after = p.back().tick >= at;
    for (auto& pt : p)
        if (pt.tick >= at) pt.tick += length;
    if (after)
    {
        put (p, at, v);
        put (p, at + length, v);
    }
}

void deleteTime (Points& p, double from, double to, bool toggle)
{
    if (p.empty() || to <= from) return;
    const double a = valueAt (p, from, toggle), b = valueAt (p, to, toggle);
    const bool before = p.front().tick < from, after = p.back().tick > to;
    eraseInside (p, from, to, true);
    for (auto& pt : p)
        if (pt.tick > to) pt.tick -= (to - from);
    if (before && from >= 1) put (p, from - 1, a);
    if (after || before) put (p, from, b);
}
} // namespace campus::autom
