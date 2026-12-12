// LKA Campus: step grid and piano roll logic. AGPLv3.
#include "PatternLogic.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>

namespace campus::patterns
{
namespace
{
constexpr int majorSteps[] { 0, 2, 4, 5, 7, 9, 11 };
constexpr int minorSteps[] { 0, 2, 3, 5, 7, 8, 10 };
const char* const sharpNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

int pitchClassOf (const juce::String& root)
{
    const auto r = root.trim().toUpperCase();
    if (r.isEmpty()) return 0;
    static const int naturals[] { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
    const int letter = r[0] - 'A';
    if (letter < 0 || letter > 6) return 0;
    int pc = naturals[letter];
    for (int i = 1; i < r.length(); ++i)
    {
        if (r[i] == '#') ++pc;
        else if (r[i] == 'B') --pc;   // "Bb" upper-cased
    }
    return (pc % 12 + 12) % 12;
}
} // namespace

SongKey SongKey::of (const Song& s)
{
    SongKey k;
    k.root = pitchClassOf (s.getKeyRoot());
    k.minor = s.getKeyScale().trim().equalsIgnoreCase ("minor");
    return k;
}

juce::String SongKey::name() const { return juce::String (sharpNames[root]) + (minor ? " minor" : " major"); }

bool inKey (int note, SongKey k)
{
    const int pc = ((note - k.root) % 12 + 12) % 12;
    for (int s : (k.minor ? minorSteps : majorSteps))
        if (s == pc) return true;
    return false;
}

int snapUpInKey (int note, SongKey k)
{
    note = juce::jlimit (0, 127, note);
    for (int n = note; n <= 127; ++n)
        if (inKey (n, k)) return n;
    for (int n = note; n >= 0; --n)
        if (inKey (n, k)) return n;
    return note;
}

int stepInKey (int note, int steps, SongKey k)
{
    int n = juce::jlimit (0, 127, note);
    const int dir = steps >= 0 ? 1 : -1;
    int remaining = std::abs (steps);
    if (! inKey (n, k) && remaining > 0)
    {
        // Land on the scale note in the direction of travel; that counts as the first step.
        while (n + dir >= 0 && n + dir <= 127 && ! inKey (n, k)) n += dir;
        --remaining;
    }
    while (remaining > 0)
    {
        int m = n + dir;
        while (m >= 0 && m <= 127 && ! inKey (m, k)) m += dir;
        if (m < 0 || m > 127) break;
        n = m;
        --remaining;
    }
    return n;
}

juce::String noteName (int note)
{
    note = juce::jlimit (0, 127, note);
    return juce::String (sharpNames[note % 12]) + juce::String (note / 12 - 1);
}

std::vector<int> pickerNotes (int around, SongKey k)
{
    std::vector<int> scale, other;
    for (int n = juce::jmax (0, around - 12); n <= juce::jmin (127, around + 12); ++n)
        (inKey (n, k) ? scale : other).push_back (n);
    scale.insert (scale.end(), other.begin(), other.end());
    return scale;
}

// ---- Grid ----------------------------------------------------------------------------------

int stepCount (const Pattern& p)
{
    const auto step = juce::jmax<juce::int64> (1, p.getStepTicks());
    return (int) ((p.getLengthTicks() + step - 1) / step);
}

std::vector<StepCell> rowCells (const Pattern& p, const juce::String& rowId)
{
    const auto step = juce::jmax<juce::int64> (1, p.getStepTicks());
    std::vector<StepCell> cells ((size_t) stepCount (p));
    const auto notes = p.getNotes();
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        if (n.getRow() != rowId) continue;
        const auto s = n.getTick() / step;
        if (! juce::isPositiveAndBelow (s, (juce::int64) cells.size())) continue; // hidden past the end
        auto& c = cells[(size_t) s];
        const int pitch = n.hasNote() ? n.getNote() : -1;
        if (! c.on)
        {
            c.on = true;
            c.velocity = n.getVelocity();
            c.note = pitch;
            c.slide = n.getSlide();
            c.topIndex = i;
        }
        else
        {
            ++c.extra;
            if (pitch > c.note)
            {
                c.note = pitch;
                c.velocity = n.getVelocity();
                c.slide = n.getSlide();
                c.topIndex = i;
            }
        }
        if (n.getTick() % step != 0) c.offStep = true;
        // A long note (an 808 held over several steps) shows as held on the steps it covers.
        const auto end = n.getTick() + n.getLengthTicks();
        for (auto k = s + 1; k < (juce::int64) cells.size() && k * step < end; ++k)
            cells[(size_t) k].held = true;
    }
    return cells;
}

bool rowIsEmpty (const Pattern& p, const juce::String& rowId)
{
    for (auto& n : p.getNotes())
        if (n.getRow() == rowId && n.getTick() < p.getLengthTicks()) return false;
    return true;
}

const std::vector<StepChoice>& stepChoices()
{
    static const std::vector<StepChoice> c { { 480, "1/8" }, { 240, "1/16" }, { 160, "1/16 T" }, { 120, "1/32" } };
    return c;
}

// ---- Piano roll ----------------------------------------------------------------------------

const std::vector<SnapChoice>& snapChoices()
{
    static const std::vector<SnapChoice> c { { 120, "1/32" }, { 240, "1/16" }, { 160, "1/16 T" }, { 480, "1/8" },
                                             { 960, "1/4" }, { 3840, "1 bar" } };
    return c;
}

const std::vector<SnapChoice>& lengthChoices()
{
    static const std::vector<SnapChoice> c { { 120, "1/32" }, { 240, "1/16" }, { 480, "1/8" }, { 960, "1/4" },
                                             { 1920, "1/2" }, { 3840, "1 bar" } };
    return c;
}

juce::int64 roundToGrid (juce::int64 tick, juce::int64 grid)
{
    if (grid <= 1) return tick;
    const auto f = floorToGrid (tick, grid);
    return tick - f >= grid - (tick - f) ? f + grid : f;
}

juce::int64 floorToGrid (juce::int64 tick, juce::int64 grid)
{
    if (grid <= 1) return tick;
    auto q = tick / grid;
    if (tick < 0 && tick % grid != 0) --q;
    return q * grid;
}

std::vector<RowNote> rowNotes (const Pattern& p, const juce::String& rowId)
{
    std::vector<RowNote> out;
    const auto notes = p.getNotes();
    for (int i = 0; i < (int) notes.size(); ++i)
        if (notes[(size_t) i].getRow() == rowId)
            out.push_back ({ i, NoteData::from (notes[(size_t) i]) });
    return out;
}

namespace
{
std::vector<NoteData> dataOf (const Pattern& p, const std::vector<int>& indices)
{
    std::vector<NoteData> d;
    const auto notes = p.getNotes();
    for (int i : indices)
        d.push_back (juce::isPositiveAndBelow (i, (int) notes.size()) ? NoteData::from (notes[(size_t) i]) : NoteData());
    return d;
}

std::vector<int> valid (const Pattern& p, const std::vector<int>& indices)
{
    std::vector<int> v;
    const int n = (int) p.getNotes().size();
    for (int i : indices)
        if (juce::isPositiveAndBelow (i, n) && std::find (v.begin(), v.end(), i) == v.end()) v.push_back (i);
    return v;
}
} // namespace

std::vector<int> transpose (SongEditor& ed, const Pattern& p, const std::vector<int>& in, int steps, bool keepInKey, SongKey key)
{
    const auto indices = valid (p, in);
    if (indices.empty() || steps == 0) return indices;
    auto d = dataOf (p, indices);
    for (auto& n : d)
        if (n.note >= 0)
            n.note = keepInKey ? stepInKey (n.note, steps, key) : juce::jlimit (0, 127, n.note + steps);
    return ed.updateNotes (p.getId(), indices, d);
}

std::vector<int> shiftOctave (SongEditor& ed, const Pattern& p, const std::vector<int>& in, int octaves)
{
    const auto indices = valid (p, in);
    if (indices.empty() || octaves == 0) return indices;
    auto d = dataOf (p, indices);
    for (auto& n : d)
        if (n.note >= 0 && n.note + 12 * octaves >= 0 && n.note + 12 * octaves <= 127) n.note += 12 * octaves;
    return ed.updateNotes (p.getId(), indices, d);
}

std::vector<int> nudge (SongEditor& ed, const Pattern& p, const std::vector<int>& in, juce::int64 ticks)
{
    const auto indices = valid (p, in);
    if (indices.empty() || ticks == 0) return indices;
    auto d = dataOf (p, indices);
    // The whole selection moves together; it stops at the pattern's edges.
    juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
    for (auto& n : d) { first = juce::jmin (first, n.tick); last = juce::jmax (last, n.tick + n.length); }
    ticks = juce::jlimit (-first, juce::jmax<juce::int64> (0, p.getLengthTicks() - last), ticks);
    if (ticks == 0) return indices;
    for (auto& n : d) n.tick += ticks;
    return ed.updateNotes (p.getId(), indices, d);
}

std::vector<int> quantize (SongEditor& ed, const Pattern& p, const juce::String& rowId, std::vector<int> indices, juce::int64 grid)
{
    if (indices.empty())
        for (auto& rn : rowNotes (p, rowId)) indices.push_back (rn.index);
    indices = valid (p, indices);
    if (indices.empty()) return indices;
    auto d = dataOf (p, indices);
    bool changed = false;
    for (auto& n : d)
    {
        auto t = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, p.getLengthTicks() - grid), roundToGrid (n.tick, grid));
        changed = changed || t != n.tick;
        n.tick = t;
    }
    return changed ? ed.updateNotes (p.getId(), indices, d) : indices;
}

std::vector<int> duplicateAfter (SongEditor& ed, const Pattern& p, const std::vector<int>& in)
{
    const auto indices = valid (p, in);
    if (indices.empty()) return {};
    auto d = dataOf (p, indices);
    juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
    for (auto& n : d) { first = juce::jmin (first, n.tick); last = juce::jmax (last, n.tick + n.length); }
    std::vector<NoteData> copies;
    for (auto n : d)
    {
        n.tick += last - first;
        if (n.tick < p.getLengthTicks()) copies.push_back (n);
    }
    return copies.empty() ? std::vector<int>() : ed.addNotes (p.getId(), copies);
}

std::vector<int> moveBy (SongEditor& ed, const Pattern& p, const std::vector<int>& in, juce::int64 dTicks, int dSemis,
                         bool keepInKey, SongKey key, bool copy)
{
    const auto indices = valid (p, in);
    if (indices.empty() || (dTicks == 0 && dSemis == 0 && ! copy)) return indices;
    auto d = dataOf (p, indices);
    juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
    for (auto& n : d) { first = juce::jmin (first, n.tick); last = juce::jmax (last, n.tick + n.length); }
    dTicks = juce::jlimit (-first, juce::jmax<juce::int64> (0, p.getLengthTicks() - last), dTicks);
    for (auto& n : d)
    {
        n.tick += dTicks;
        if (n.note >= 0 && dSemis != 0)
        {
            n.note = juce::jlimit (0, 127, n.note + dSemis);
            if (keepInKey && ! inKey (n.note, key)) n.note = snapUpInKey (n.note, key);
        }
    }
    return copy ? ed.addNotes (p.getId(), d) : ed.updateNotes (p.getId(), indices, d);
}
} // namespace campus::patterns
