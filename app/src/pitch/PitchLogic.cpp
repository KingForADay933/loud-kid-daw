// LKA Campus: inline VPitch edits (Spec 14). AGPLv3.
#include "PitchLogic.h"
#include <algorithm>
#include <voice_range.h>
#include <cmath>

namespace campus::pitch
{
namespace
{
constexpr juce::int64 minPartSamples = 960;   // a note part left shorter than ~20 ms is dropped

/** The median pitch of a stretch's body, the way the analysis rates its notes: the first and last
    30 ms are left out when the stretch is long enough (onset scoops and fades read a few cents off).
    Found and edited notes both use this, so editing a note never changes its "sung" pitch. */
float medianSung (const tuner::PitchAnalysis& a, juce::int64 start, juce::int64 end)
{
    const auto edge = (juce::int64) std::lround (0.03 * a.sampleRate);
    const bool trim = end - start > 4 * edge;
    if (trim) { start += edge; end -= edge; }
    std::vector<float> m;
    for (int pass = 0; pass < (trim ? 2 : 1) && m.empty(); ++pass)
    {
        if (pass == 1) { start -= edge; end += edge; }
        for (size_t i = 0; i < a.f0Hz.size(); ++i)
        {
            const auto t = a.frameTime (i);
            if (t < start || t >= end || a.f0Hz[i] <= 0.0f) continue;
            m.push_back (tuner::hzToMidi (a.f0Hz[i]));
        }
    }
    if (m.empty()) return 0.0f;
    std::nth_element (m.begin(), m.begin() + (long) (m.size() / 2), m.end());
    return m[m.size() / 2];
}

double clamp01 (double v) { return juce::jlimit (0.0, 1.0, v); }

/** Puts an edit in (replacing every edit it overlaps) and keeps the list sorted. */
void putEdit (std::vector<NoteEdit>& list, const NoteEdit& e)
{
    list.erase (std::remove_if (list.begin(), list.end(),
                                [&] (const NoteEdit& o) { return o.start < e.end() && e.start < o.end(); }),
                list.end());
    list.push_back (e);
    std::sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.start < b.start; });
}

NoteEdit editOf (const Note& n)
{
    auto e = n.edit;
    e.start = n.start;
    e.length = n.length;
    return e;
}

int stepFrom (double target, int steps, bool keepInKey, patterns::SongKey key)
{
    const int base = (int) std::lround (target);
    if (! keepInKey) return juce::jlimit (0, 127, base + steps);
    return patterns::stepInKey (base, steps, key);
}
} // namespace

juce::String toString (VoiceRange r)
{
    return r == VoiceRange::low ? "low" : r == VoiceRange::high ? "high" : "mid";
}

VoiceRange voiceRangeFrom (const juce::String& s)
{
    return s == "low" ? VoiceRange::low : s == "high" ? VoiceRange::high : VoiceRange::mid;
}

tuner::YinConfig yinFor (VoiceRange r)
{
    tuner::YinConfig y;
    const auto& hz = tuner::kVoiceRangeHz[(size_t) r];
    y.minHz = hz.minHz;
    y.maxHz = hz.maxHz;
    return y;
}

// ---- Saved shape ------------------------------------------------------------------------------

PitchEdits PitchEdits::fromVar (const juce::var& v)
{
    PitchEdits p;
    p.range = voiceRangeFrom (v["voiceRange"].toString());
    if (auto* arr = v["notes"].getArray())
        for (auto& n : *arr)
        {
            NoteEdit e;
            e.start = (juce::int64) n["start"];
            e.length = (juce::int64) n["length"];
            if (e.length <= 0) continue;
            e.target = n.hasProperty ("targetNote") ? (double) n["targetNote"] : -1.0;
            e.correct = clamp01 ((double) n["correct"]);
            e.drift = clamp01 ((double) n["drift"]);
            e.formant = juce::jlimit (-maxFormant, maxFormant, (double) n["formant"]);
            e.transitionMs = n.hasProperty ("transition") ? juce::jlimit (0.0, maxTransitionMs, (double) n["transition"]) : -1.0;
            e.split = (bool) n["split"];
            putEdit (p.notes, e);
        }
    return p;
}

juce::var PitchEdits::toVar() const
{
    // Nothing to keep: no note edits and the default voice range.
    if (notes.empty() && range == VoiceRange::mid) return {};
    auto* o = new juce::DynamicObject();
    o->setProperty ("voiceRange", toString (range));
    juce::Array<juce::var> list;
    auto num = [] (double d) -> juce::var
    {
        // Whole numbers stay whole ("67"); others keep 4 decimals at most.
        const double r = std::round (d * 10000.0) / 10000.0;
        if (juce::exactlyEqual (r, std::floor (r))) return (juce::int64) r;
        return r;
    };
    for (auto& e : notes)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("start", e.start);
        n->setProperty ("length", e.length);
        if (e.target >= 0.0) n->setProperty ("targetNote", num (e.target));
        n->setProperty ("correct", num (e.correct));
        n->setProperty ("drift", num (e.drift));
        n->setProperty ("formant", num (e.formant));
        if (e.transitionMs >= 0.0) n->setProperty ("transition", num (e.transitionMs));
        if (e.split) n->setProperty ("split", true);
        list.add (juce::var (n));
    }
    o->setProperty ("notes", list);
    return juce::var (o);
}

// ---- Notes ------------------------------------------------------------------------------------

std::vector<Note> notesFor (const tuner::PitchAnalysis& a, const std::vector<tuner::DetectedNote>& found, const PitchEdits& edits)
{
    // Found notes, minus every stretch an edit owns.
    struct Span { juce::int64 s, e; };
    std::vector<Span> spans;
    for (auto& d : found)
        spans.push_back ({ d.start, d.start + d.length });
    for (auto& e : edits.notes)
    {
        std::vector<Span> next;
        for (auto& s : spans)
        {
            if (s.e <= e.start || s.s >= e.end()) { next.push_back (s); continue; }
            if (s.s < e.start && e.start - s.s >= minPartSamples) next.push_back ({ s.s, e.start });
            if (s.e > e.end() && s.e - e.end() >= minPartSamples) next.push_back ({ e.end(), s.e });
        }
        spans = std::move (next);
    }
    std::vector<Note> notes;
    for (auto& s : spans)
    {
        Note n;
        n.start = s.s;
        n.length = s.e - s.s;
        n.sung = medianSung (a, s.s, s.e);
        if (n.sung <= 0.0f) continue;
        n.edit.start = n.start;
        n.edit.length = n.length;
        notes.push_back (n);
    }
    for (auto& e : edits.notes)
    {
        Note n;
        n.start = e.start;
        n.length = e.length;
        n.sung = medianSung (a, e.start, e.end());
        if (n.sung <= 0.0f) continue; // nothing sung there any more (another voice range, say)
        n.edited = true;
        n.edit = e;
        notes.push_back (n);
    }
    std::sort (notes.begin(), notes.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    return notes;
}

// ---- Plan -------------------------------------------------------------------------------------

float Plan::centsAt (double sample) const
{
    if (cents.empty()) return 0.0f;
    const double u = (sample - (double) frameStart) / hop;
    if (u <= 0.0) return cents.front();
    const auto i = (size_t) u;
    if (i + 1 >= cents.size()) return cents.back();
    const float f = (float) (u - (double) i);
    return cents[i] + (cents[i + 1] - cents[i]) * f;
}

float Plan::formantAt (double sample) const
{
    if (formant.empty()) return 0.0f;
    const double u = (sample - (double) frameStart) / hop;
    const auto i = (size_t) juce::jlimit (0.0, (double) formant.size() - 1.0, std::round (u));
    return formant[i];
}

Plan buildPlan (const tuner::PitchAnalysis& a, const std::vector<Note>& notes)
{
    Plan p;
    p.frameStart = a.frameStart;
    p.hop = a.hop;
    const size_t F = a.f0Hz.size();
    p.cents.assign (F, 0.0f);
    p.formant.assign (F, 0.0f);
    if (F == 0) return p;
    auto frameOf = [&] (juce::int64 t)
    {
        return (size_t) juce::jlimit<juce::int64> (0, (juce::int64) F, (t - a.frameStart + a.hop - 1) / a.hop);
    };
    const double msPerFrame = 1000.0 * a.hop / a.sampleRate;
    const int slowHalf = juce::jmax (1, (int) std::lround (60.0 / msPerFrame));

    std::vector<std::pair<size_t, size_t>> ranges;   // frames of each note
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const auto& n = notes[k];
        const size_t f0 = frameOf (n.start), f1 = frameOf (n.end());
        ranges.push_back ({ f0, f1 });
        const double centre = n.sung;
        const double base = n.centreShift();           // semitones
        // Slow (wandering) pitch: a running mean over ~120 ms of this note's voiced frames.
        std::vector<double> midi (f1 - f0, centre);
        std::vector<int> voiced (f1 - f0, 0);
        for (size_t i = f0; i < f1; ++i)
            if (a.f0Hz[i] > 0.0f) { midi[i - f0] = tuner::hzToMidi (a.f0Hz[i]); voiced[i - f0] = 1; }
        std::vector<double> sum (midi.size() + 1, 0.0);
        std::vector<int> cnt (midi.size() + 1, 0);
        for (size_t i = 0; i < midi.size(); ++i)
        {
            sum[i + 1] = sum[i] + (voiced[i] ? midi[i] : 0.0);
            cnt[i + 1] = cnt[i] + voiced[i];
        }
        for (size_t i = f0; i < f1; ++i)
        {
            double shift = base;
            if (n.edit.drift > 0.0)
            {
                const size_t j = i - f0;
                const size_t lo = j >= (size_t) slowHalf ? j - (size_t) slowHalf : 0;
                const size_t hi = juce::jmin (midi.size(), j + (size_t) slowHalf + 1);
                const int c = cnt[hi] - cnt[lo];
                if (c > 0)
                    shift -= n.edit.drift * ((sum[hi] - sum[lo]) / c - centre);
            }
            p.cents[i] = (float) (100.0 * shift);
            p.formant[i] = (float) n.edit.formant;
        }
    }

    // Between notes: a short gap glides from one note's shift to the next; a long one goes to 0.
    const size_t longGap = (size_t) std::lround (100.0 / msPerFrame);
    for (size_t k = 0; k + 1 < notes.size(); ++k)
    {
        const size_t g0 = ranges[k].second, g1 = ranges[k + 1].first;
        if (g1 <= g0 || g1 - g0 > longGap) continue;
        const float a0 = g0 > 0 ? p.cents[g0 - 1] : 0.0f, a1 = g1 < F ? p.cents[g1] : 0.0f;
        for (size_t i = g0; i < g1; ++i)
            p.cents[i] = a0 + (a1 - a0) * (float) (i - g0 + 1) / (float) (g1 - g0 + 1);
    }
    // Transitions: each note's shift eases in from whatever came before it.
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const auto [f0, f1] = ranges[k];
        if (f1 <= f0) continue;
        const double ms = notes[k].edit.transitionMs >= 0.0 ? notes[k].edit.transitionMs : defaultTransitionMs;
        const size_t len = juce::jmin (f1 - f0, (size_t) std::lround (ms / msPerFrame));
        if (len == 0) continue;
        const float from = f0 > 0 ? p.cents[f0 - 1] : 0.0f;
        for (size_t i = 0; i < len; ++i)
        {
            const float w = (float) (i + 1) / (float) (len + 1);
            const float x = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * w);   // smooth start and end
            p.cents[f0 + i] = from + (p.cents[f0 + i] - from) * x;
        }
    }
    // After the last note of a run (a long gap or the end), ease back to 0 over the default time.
    const size_t outLen = (size_t) std::lround (defaultTransitionMs / msPerFrame);
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const size_t g0 = ranges[k].second;
        const bool joined = k + 1 < notes.size() && ranges[k + 1].first >= g0 && ranges[k + 1].first - g0 <= longGap;
        if (joined || g0 == 0 || g0 >= F) continue;
        const float from = p.cents[g0 - 1];
        for (size_t i = 0; i < outLen && g0 + i < F; ++i)
        {
            if (k + 1 < notes.size() && g0 + i >= ranges[k + 1].first) break;
            p.cents[g0 + i] = from * (1.0f - (float) (i + 1) / (float) (outLen + 1));
        }
    }
    for (size_t i = 0; i < F && ! p.any; ++i)
        p.any = std::abs (p.cents[i]) > 0.5f || std::abs (p.formant[i]) > 0.01f;
    return p;
}

// ---- Edits ------------------------------------------------------------------------------------

PitchEdits change (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices,
                   const std::function<void (NoteEdit&, const Note&)>& fn)
{
    auto out = in;
    for (int i : indices)
    {
        if (i < 0 || i >= (int) notes.size()) continue;
        auto e = editOf (notes[(size_t) i]);
        fn (e, notes[(size_t) i]);
        e.correct = clamp01 (e.correct);
        e.drift = clamp01 (e.drift);
        e.formant = juce::jlimit (-maxFormant, maxFormant, e.formant);
        if (e.transitionMs >= 0.0) e.transitionMs = juce::jlimit (0.0, maxTransitionMs, e.transitionMs);
        if (e.target >= 0.0) e.target = juce::jlimit (0.0, 127.0, e.target);
        putEdit (out.notes, e);
    }
    return out;
}

PitchEdits moveBySteps (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices, int steps,
                        bool keepInKey, patterns::SongKey key)
{
    return change (in, notes, indices, [&] (NoteEdit& e, const Note& n)
    {
        e.target = stepFrom (n.target(), steps, keepInKey, key);
    });
}

PitchEdits dragTo (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices, double dSemis,
                   bool keepInKey, bool free, patterns::SongKey key)
{
    return change (in, notes, indices, [&] (NoteEdit& e, const Note& n)
    {
        const double t = n.target() + dSemis;
        if (free) { e.target = std::round (t * 100.0) / 100.0; return; }
        int whole = (int) std::lround (t);
        if (keepInKey && ! patterns::inKey (whole, key))
            whole = patterns::stepInKey (whole, dSemis >= 0.0 ? 1 : -1, key);
        e.target = whole;
    });
}

PitchEdits moveCents (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices, double cents)
{
    return change (in, notes, indices, [&] (NoteEdit& e, const Note& n)
    {
        e.target = std::round ((n.target() + cents / 100.0) * 100.0) / 100.0;
    });
}

PitchEdits tune (const PitchEdits& in, const std::vector<Note>& notes, std::vector<int> indices, double correct, double drift)
{
    if (indices.empty())
        for (int i = 0; i < (int) notes.size(); ++i) indices.push_back (i);
    return change (in, notes, indices, [&] (NoteEdit& e, const Note&)
    {
        e.correct = correct;
        e.drift = drift;
    });
}

PitchEdits reset (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices)
{
    auto out = in;
    if (indices.empty()) { out.notes.clear(); return out; }
    for (int i : indices)
    {
        if (i < 0 || i >= (int) notes.size() || ! notes[(size_t) i].edited) continue;
        const auto& n = notes[(size_t) i];
        out.notes.erase (std::remove_if (out.notes.begin(), out.notes.end(),
                                         [&] (const NoteEdit& e) { return e.start == n.start && e.length == n.length; }),
                         out.notes.end());
    }
    return out;
}

PitchEdits split (const PitchEdits& in, const std::vector<Note>& notes, int index, juce::int64 at)
{
    if (index < 0 || index >= (int) notes.size()) return in;
    const auto& n = notes[(size_t) index];
    if (at - n.start < minPartSamples || n.end() - at < minPartSamples) return in;
    auto a = editOf (n), b = editOf (n);
    a.length = at - n.start;
    b.start = at;
    b.length = n.end() - at;
    b.split = true;
    auto out = in;
    putEdit (out.notes, a);
    putEdit (out.notes, b);
    return out;
}

PitchEdits join (const PitchEdits& in, const std::vector<Note>& notes, int first, int second)
{
    if (first > second) std::swap (first, second);
    if (first < 0 || second >= (int) notes.size() || first == second) return in;
    const auto& a = notes[(size_t) first];
    const auto& b = notes[(size_t) second];
    if (b.start - a.end() > minPartSamples * 5) return in;   // more than ~100 ms apart: not touching
    auto e = editOf (a);
    e.length = b.end() - a.start;
    auto out = in;
    putEdit (out.notes, e);
    return out;
}

PitchEdits setParam (const PitchEdits& in, const std::vector<Note>& notes, const std::vector<int>& indices, Param which, double value)
{
    return change (in, notes, indices, [&] (NoteEdit& e, const Note&)
    {
        switch (which)
        {
            case Param::correct:    e.correct = value; break;
            case Param::drift:      e.drift = value; break;
            case Param::formant:    e.formant = value; break;
            case Param::transition: e.transitionMs = value; break;
        }
    });
}

juce::String noteName (double midi)
{
    return patterns::noteName ((int) std::lround (midi));
}

juce::String centsText (double cents)
{
    const int c = (int) std::lround (cents);
    return (c > 0 ? "+" : "") + juce::String (c) + " c";
}
} // namespace campus::pitch
