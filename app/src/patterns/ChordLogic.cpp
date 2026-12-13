// LKA Campus: chord stamp and chord names. AGPLv3.
#include "ChordLogic.h"
#include <algorithm>
#include <map>
#include <set>

namespace campus::patterns
{
namespace
{
int pcOf (int note) { return (note % 12 + 12) % 12; }

struct QualityInfo { Quality q; std::vector<int> intervals; const char* suffix; const char* menu; };
const std::vector<QualityInfo>& qualityInfo()
{
    static const std::vector<QualityInfo> all {
        { Quality::maj,     { 0, 4, 7 },     "",      "maj" },
        { Quality::min,     { 0, 3, 7 },     "m",     "min" },
        { Quality::dim,     { 0, 3, 6 },     "dim",   "dim" },
        { Quality::aug,     { 0, 4, 8 },     "aug",   "aug" },
        { Quality::maj7,    { 0, 4, 7, 11 }, "maj7",  "maj7" },
        { Quality::dom7,    { 0, 4, 7, 10 }, "7",     "7" },
        { Quality::min7,    { 0, 3, 7, 10 }, "m7",    "m7" },
        { Quality::min7b5,  { 0, 3, 6, 10 }, "m7b5",  "m7b5" },
        { Quality::dim7,    { 0, 3, 6, 9 },  "dim7",  "dim7" },
        { Quality::minMaj7, { 0, 3, 7, 11 }, "mMaj7", "mMaj7" },
        { Quality::augMaj7, { 0, 4, 8, 11 }, "+maj7", "+maj7" },
    };
    return all;
}
const QualityInfo& infoFor (Quality q)
{
    for (auto& i : qualityInfo()) if (i.q == q) return i;
    return qualityInfo().front();
}
std::optional<Quality> qualityFromIntervals (const std::vector<int>& iv)
{
    for (auto& i : qualityInfo()) if (i.intervals == iv) return i.q;
    return std::nullopt;
}
} // namespace

const std::vector<int>& intervalsOf (Quality q) { return infoFor (q).intervals; }
bool isSeventh (Quality q) { return intervalsOf (q).size() == 4; }
const char* suffixOf (Quality q) { return infoFor (q).suffix; }
const char* menuNameOf (Quality q) { return infoFor (q).menu; }

const std::vector<Quality>& fixedQualities (int size)
{
    static const std::vector<Quality> triads { Quality::maj, Quality::min, Quality::dim, Quality::aug };
    static const std::vector<Quality> sevenths { Quality::maj7, Quality::dom7, Quality::min7, Quality::min7b5, Quality::dim7, Quality::minMaj7 };
    return size == 4 ? sevenths : triads;
}

juce::String pitchName (int pc, bool flats)
{
    static const char* sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flatNames[] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return (flats ? flatNames : sharps)[pcOf (pc)];
}

juce::String inversionName (int inversion)
{
    switch (inversion)
    {
        case 1: return "1st inversion";
        case 2: return "2nd inversion";
        case 3: return "3rd inversion";
        default: return "root position";
    }
}

juce::String chordName (int rootPc, Quality q, int bassPc, bool flats)
{
    auto s = pitchName (rootPc, flats) + suffixOf (q);
    if (pcOf (bassPc) != pcOf (rootPc)) s << " / " << pitchName (bassPc, flats);
    return s;
}

juce::String StampedChord::name() const
{
    return notes.empty() ? juce::String() : chordName (root, quality, notes.front(), flats);
}

juce::String StampedChord::readout() const
{
    auto s = name();
    if (inversion > 0) s << " (" << inversionName (inversion) << ")";
    if (fromParent) s << ", from " << parent.name();
    if (outOfKeyRoot) s << ", out of key";
    return s;
}

StampedChord buildChord (int rootNote, const ChordSettings& settings, SongKey key)
{
    StampedChord c;
    rootNote = juce::jlimit (0, 127, rootNote);
    c.root = rootNote;
    c.flats = key.prefersFlats();
    c.parent = key.chordKey();
    const int size = settings.size == 4 ? 4 : 3;
    c.inversion = juce::jlimit (0, size - 1, settings.inversion);

    std::vector<int> iv;
    if (auto fixed = settings.quality())
    {
        iv = intervalsOf (*fixed);
    }
    else
    {
        // Auto: stack every other scale note from the root's degree. An out-of-key root borrows
        // the shape of the next in-key chord up (where Keep in key would have put the click).
        c.fromParent = ! key.isSevenNote();
        const auto& steps = c.parent.steps();
        const int rel = pcOf (rootNote - c.parent.root);
        int degree = -1, lift = 0;
        for (; lift < 12 && degree < 0; ++lift)
            for (int d = 0; d < (int) steps.size(); ++d)
                if (steps[(size_t) d] == (rel + lift) % 12) { degree = d; break; }
        c.outOfKeyRoot = lift > 1;
        const int n = (int) steps.size();
        for (int k = 0; k < size; ++k)
        {
            const int d = degree + 2 * k;
            const int semis = steps[(size_t) (d % n)] + 12 * (d / n) - steps[(size_t) degree];
            iv.push_back (semis);
        }
    }
    c.quality = qualityFromIntervals (iv).value_or (size == 4 ? Quality::dom7 : Quality::maj);

    for (int i : iv) c.notes.push_back (rootNote + i);
    for (int i = 0; i < c.inversion; ++i) c.notes[(size_t) i] += 12;
    std::sort (c.notes.begin(), c.notes.end());
    while (c.notes.back() > 127) for (auto& n : c.notes) n -= 12;
    for (auto& n : c.notes) n = juce::jlimit (0, 127, n);
    return c;
}

std::optional<FoundChord> recogniseChord (const std::vector<int>& notes, bool flats)
{
    if (notes.size() < 3) return std::nullopt;
    std::set<int> pcs;
    int lo = 127, hi = 0;
    for (int n : notes) { pcs.insert (pcOf (n)); lo = juce::jmin (lo, n); hi = juce::jmax (hi, n); }
    if (pcs.size() != 3 && pcs.size() != 4) return std::nullopt;
    // Try the bass as the root first, so a root-position chord is never named as an inversion of
    // another (dim7 and aug are symmetric).
    std::vector<int> roots { pcOf (lo) };
    for (int pc : pcs) if (pc != pcOf (lo)) roots.push_back (pc);
    for (int r : roots)
    {
        std::vector<int> iv;
        for (int pc : pcs) iv.push_back (pcOf (pc - r));
        std::sort (iv.begin(), iv.end());
        if (auto q = qualityFromIntervals (iv))
        {
            FoundChord f;
            f.root = r;
            f.bass = pcOf (lo);
            f.quality = *q;
            f.lowNote = lo;
            f.highNote = hi;
            const auto bassIv = pcOf (lo - r);
            f.inversion = (int) (std::find (iv.begin(), iv.end(), bassIv) - iv.begin());
            f.name = chordName (r, *q, f.bass, flats);
            return f;
        }
    }
    return std::nullopt;
}

std::vector<FoundChord> findChords (const Pattern& p, const juce::String& rowId, SongKey key)
{
    std::map<juce::int64, std::pair<std::vector<int>, juce::int64>> groups;   // tick -> notes, longest length
    for (auto& rn : rowNotes (p, rowId))
    {
        if (rn.data.note < 0) continue;
        auto& g = groups[rn.data.tick];
        g.first.push_back (rn.data.note);
        g.second = juce::jmax (g.second, rn.data.length);
    }
    std::vector<FoundChord> out;
    for (auto& [tick, g] : groups)
        if (auto f = recogniseChord (g.first, key.prefersFlats()))
        {
            f->tick = tick;
            f->length = g.second;
            out.push_back (*f);
        }
    return out;
}
} // namespace campus::patterns
