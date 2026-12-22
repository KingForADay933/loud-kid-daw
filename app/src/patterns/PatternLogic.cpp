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

const std::vector<ScaleInfo>& scales()
{
    static const std::vector<ScaleInfo> all {
        { Scale::major,           "major",            { 0, 2, 4, 5, 7, 9, 11 } },
        { Scale::minor,           "minor",            { 0, 2, 3, 5, 7, 8, 10 } },
        { Scale::harmonicMinor,   "harmonic minor",   { 0, 2, 3, 5, 7, 8, 11 } },
        { Scale::dorian,          "dorian",           { 0, 2, 3, 5, 7, 9, 10 } },
        { Scale::phrygian,        "phrygian",         { 0, 1, 3, 5, 7, 8, 10 } },
        { Scale::mixolydian,      "mixolydian",       { 0, 2, 4, 5, 7, 9, 10 } },
        { Scale::majorPentatonic, "major pentatonic", { 0, 2, 4, 7, 9 } },
        { Scale::minorPentatonic, "minor pentatonic", { 0, 3, 5, 7, 10 } },
        { Scale::blues,           "blues",            { 0, 3, 5, 6, 7, 10 } },
    };
    return all;
}

const ScaleInfo& infoOf (Scale s)
{
    for (auto& i : scales())
        if (i.scale == s) return i;
    return scales().front();
}

Scale scaleFromId (const juce::String& id)
{
    const auto t = id.trim();
    for (auto& i : scales())
        if (t.equalsIgnoreCase (i.id)) return i.scale;
    if (t.equalsIgnoreCase ("natural minor") || t.equalsIgnoreCase ("aeolian")) return Scale::minor;
    if (t.equalsIgnoreCase ("ionian")) return Scale::major;
    return Scale::major;
}

SongKey SongKey::of (const Song& s)
{
    SongKey k;
    k.root = pitchClassOf (s.getKeyRoot());
    k.scale = scaleFromId (s.getKeyScale());
    return k;
}

juce::String SongKey::name() const { return juce::String (sharpNames[root]) + " " + infoOf (scale).id; }

SongKey SongKey::chordKey() const
{
    if (scale == Scale::majorPentatonic) return { root, Scale::major };
    if (scale == Scale::minorPentatonic || scale == Scale::blues) return { root, Scale::minor };
    return *this;
}

bool SongKey::prefersFlats() const
{
    // Semitones from the key's root to its relative major's root.
    const auto s = chordKey().scale;
    const int toMajor = (s == Scale::minor || s == Scale::harmonicMinor) ? 3
                      : s == Scale::dorian ? -2
                      : s == Scale::phrygian ? -4
                      : s == Scale::mixolydian ? 5 : 0;
    const int major = ((root + toMajor) % 12 + 12) % 12;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}

bool inKey (int note, SongKey k)
{
    const int pc = ((note - k.root) % 12 + 12) % 12;
    for (int s : k.steps())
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
            c.rollTicks = rollTicksAllowed (n.getRollTicks());
            c.rollHits = rollHits (n.getLengthTicks(), c.rollTicks);
            c.rollVelocity = n.getRollVelocity();
            c.rollPitch = n.getRollPitch();
            c.muted = n.isMuted();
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
                c.rollTicks = rollTicksAllowed (n.getRollTicks());
                c.rollHits = rollHits (n.getLengthTicks(), c.rollTicks);
                c.rollVelocity = n.getRollVelocity();
                c.rollPitch = n.getRollPitch();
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

// ---- Rolls ---------------------------------------------------------------------------------

const std::vector<StepChoice>& rollChoices()
{
    static const std::vector<StepChoice> c { { 240, "1/16" }, { 160, "1/16 T" }, { 120, "1/32" },
                                             { 80, "1/32 T" }, { 60, "1/64" }, { 40, "1/64 T" } };
    return c;
}

juce::String rollLabel (int ticks)
{
    for (auto& c : rollChoices()) if (c.ticks == ticks) return c.label;
    return "off";
}

int rollHits (juce::int64 length, int ticks)
{
    const auto r = (juce::int64) rollTicksAllowed (ticks);
    if (r <= 0 || r >= length) return 1;
    return (int) ((length + r - 1) / r);
}

int nextRollTicks (juce::int64 length, int current)
{
    std::vector<int> even;
    for (auto& c : rollChoices())
        if (c.ticks < length && length % c.ticks == 0) even.push_back ((int) c.ticks);
    if (even.empty()) return 0;
    for (size_t i = 0; i < even.size(); ++i)
        if (even[i] == current) return i + 1 < even.size() ? even[i + 1] : 0;
    // From off (or a rate that does not split this note evenly): the slowest even split.
    return current == 0 ? even.front() : 0;
}

void setRoll (SongEditor& ed, const Pattern& p, const std::vector<int>& indices, RollSettings r)
{
    const auto notes = p.getNotes();
    std::vector<int> idx;
    std::vector<NoteData> data;
    for (int i : indices)
    {
        if (! juce::isPositiveAndBelow (i, (int) notes.size())) continue;
        auto d = NoteData::from (notes[(size_t) i]);
        d.rollTicks = rollTicksAllowed (r.ticks);
        d.rollVelocity = d.rollTicks > 0 ? r.velocity : 0;
        d.rollPitch = d.rollTicks > 0 ? r.pitch : 0;
        idx.push_back (i);
        data.push_back (d);
    }
    if (! idx.empty()) ed.updateNotes (p.getId(), idx, data);
}

void setStepRoll (SongDocument& doc, const juce::String& patternId, const juce::String& rowId, int step, RollSettings r)
{
    SongEditor ed (doc);
    auto p = doc.getSong().findPattern (patternId);
    if (! p.isValid() || step < 0) return;
    ScopedCommand cmd (doc, r.ticks > 0 ? "Roll" : "Roll off");
    const auto stepTicks = juce::jmax<juce::int64> (1, p.getStepTicks());
    auto inStep = [&]
    {
        std::vector<int> idx;
        for (auto& rn : rowNotes (doc.getSong().findPattern (patternId), rowId))
            if (rn.data.tick / stepTicks == step) idx.push_back (rn.index);
        return idx;
    };
    auto idx = inStep();
    if (idx.empty())
    {
        if (r.ticks <= 0) return;
        ed.setStep (patternId, rowId, step, true);
        idx = inStep();
    }
    setRoll (ed, doc.getSong().findPattern (patternId), idx, r);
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

std::vector<RowNote> notesAt (const Pattern& p, const juce::String& rowId, juce::int64 tick)
{
    std::vector<RowNote> out;
    if (! p.isValid() || tick < 0 || tick >= p.getLengthTicks()) return out;
    for (auto& rn : rowNotes (p, rowId))
    {
        const auto& d = rn.data;
        if (d.muted || tick < d.tick || tick >= d.tick + d.length) continue;
        auto twin = std::find_if (out.begin(), out.end(), [&] (const RowNote& o) { return o.data.note == d.note; });
        if (twin == out.end()) out.push_back (rn);
        else if (d.tick >= twin->data.tick) *twin = rn;
    }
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
// ---- Ghosts and fold (Spec 15) -------------------------------------------------------------

std::vector<RowRef> otherNoteRows (const Song& s, const Pattern& p, const juce::String& rowId)
{
    std::vector<RowRef> out;
    auto t = s.findTrack (p.getTrackId());
    for (auto& r : t.getRows())
        if (r.getKind() == RowKind::note && r.getId() != rowId)
            out.push_back ({ p.getId(), r.getId() });
    return out;
}

std::vector<RowRef> allNoteRows (const Song& s)
{
    std::vector<RowRef> out;
    for (auto& p : s.getPatterns())
        for (auto& r : s.findTrack (p.getTrackId()).getRows())
            if (r.getKind() == RowKind::note)
                out.push_back ({ p.getId(), r.getId() });
    return out;
}

std::vector<Ghost> rowGhosts (const Song& s, const std::vector<RowRef>& rows, juce::int64 lengthTicks)
{
    std::vector<Ghost> out;
    for (auto& ref : rows)
    {
        auto p = s.findPattern (ref.patternId);
        if (! p.isValid()) continue;
        const auto colour = s.findTrack (p.getTrackId()).getColour();
        for (auto& rn : rowNotes (p, ref.rowId))
        {
            if (rn.data.note < 0 || rn.data.tick >= juce::jmin (lengthTicks, p.getLengthTicks())) continue;
            out.push_back ({ rn.data.tick, rn.data.length, rn.data.note, ref.patternId, ref.rowId, colour });
        }
    }
    return out;
}

std::vector<int> foldedRows (Fold fold, SongKey key, const std::vector<int>& used, const std::vector<int>& ghosts)
{
    std::set<int> rows;
    if (fold == Fold::used)
    {
        for (int n : used) rows.insert (juce::jlimit (0, 127, n));
        for (int n : ghosts) rows.insert (juce::jlimit (0, 127, n));
    }
    else if (fold == Fold::scale)
    {
        for (int n = 0; n < 128; ++n) if (inKey (n, key)) rows.insert (n);
        for (int n : used) rows.insert (juce::jlimit (0, 127, n));
    }
    if (rows.empty())
        for (int n = 0; n < 128; ++n) rows.insert (n);
    return { rows.begin(), rows.end() };
}

bool edgeStretches (Tool tool, bool ctrlDown, bool shiftDown, bool rightButton)
{
    if (ctrlDown || rightButton) return false;   // Ctrl-drag selects, right-click deletes
    switch (tool)
    {
        case Tool::draw:
        case Tool::paint:
        case Tool::smart:    return true;
        case Tool::select:   return ! shiftDown;   // Shift-click adds to the selection
        case Tool::slice:
        case Tool::slip:
        case Tool::mute:
        case Tool::erase:
        case Tool::playback: break;
    }
    return false;
}

// ---- The playhead inside a pattern ----------------------------------------------------------

namespace
{
std::vector<Clip> clipsOf (const Song& song, const Pattern& p)
{
    std::vector<Clip> out;
    for (auto& lane : song.findTrack (p.getTrackId()).getLanes())
        for (auto& c : lane.getClips())
            if (c.getSource() == p.getId() && c.getLength() > 0) out.push_back (c);
    return out;
}

/** The nearest tick to `tick` that one of the clips covers. */
juce::int64 nearestOnClips (const std::vector<Clip>& clips, juce::int64 tick)
{
    juce::int64 best = -1;
    for (auto& c : clips)
    {
        const auto t = juce::jlimit (c.getStart(), c.getStart() + c.getLength() - 1, tick);
        if (best < 0 || std::abs (t - tick) < std::abs (best - tick)) best = t;
    }
    return best;
}
} // namespace

juce::int64 playheadInPattern (const Song& song, const Pattern& p, juce::int64 songTick)
{
    if (! p.isValid() || p.getLengthTicks() <= 0) return -1;
    if (song.getPlayMode() == PlayMode::pattern) return songTick % p.getLengthTicks();
    for (auto& c : clipsOf (song, p))
        if (songTick >= c.getStart() && songTick < c.getStart() + c.getLength())
            return (songTick - c.getStart() + c.getOffset()) % p.getLengthTicks();
    return -1;
}

RestingPlayhead restingPlayhead (const Song& song, const Pattern& p, juce::int64 songTick)
{
    if (! p.isValid() || p.getLengthTicks() <= 0) return {};
    if (const auto t = playheadInPattern (song, p, songTick); t >= 0) return { t, true };
    const auto clips = clipsOf (song, p);
    if (clips.empty()) return { songTick % p.getLengthTicks(), false };
    return { playheadInPattern (song, p, nearestOnClips (clips, songTick)), false };
}

juce::int64 songTickForPattern (const Song& song, const Pattern& p, juce::int64 patternTick, juce::int64 songTick)
{
    if (! p.isValid() || p.getLengthTicks() <= 0) return songTick;
    const auto len = p.getLengthTicks();
    patternTick = juce::jlimit<juce::int64> (0, len - 1, patternTick);
    if (song.getPlayMode() == PlayMode::pattern) return patternTick;
    const auto clips = clipsOf (song, p);
    if (clips.empty()) return patternTick;

    // The same repeat first, so a drag along the ruler never hops to the next one.
    if (const auto now = playheadInPattern (song, p, songTick); now >= 0)
        if (const auto t = songTick - now + patternTick; t >= 0 && playheadInPattern (song, p, t) == patternTick)
            return t;

    juce::int64 best = -1;
    for (auto& c : clips)
    {
        const auto end = c.getStart() + c.getLength();
        auto t = c.getStart() + (((patternTick - c.getOffset()) % len) + len) % len;   // first time this clip plays it
        if (t >= end) continue;
        if (songTick > t) t += juce::jmin ((songTick - t + len / 2) / len, (end - 1 - t) / len) * len;
        if (best < 0 || std::abs (t - songTick) < std::abs (best - songTick)) best = t;
    }
    return best >= 0 ? best : nearestOnClips (clips, songTick);
}
} // namespace campus::patterns
