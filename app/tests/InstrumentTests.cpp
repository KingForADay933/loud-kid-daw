// LKA Campus tests: 808 (the gliding sub-bass generator) and step-grid rolls. AGPLv3.
// Run from CampusTimelineTests' main().
#include "Bass808.h"
#include "NewSong.h"
#include "PatternLogic.h"
#include <cmath>
#include <cstdio>

using namespace campus;
using namespace campus::patterns;

namespace
{
int* ichecks = nullptr;
int* ifailures = nullptr;

void check (bool ok, const juce::String& what)
{
    ++*ichecks;
    if (! ok)
    {
        ++*ifailures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

constexpr double rate = 48000.0;
constexpr int block = 480;   // 10 ms

struct Run
{
    Bass808 bass;
    std::vector<float> left, right;
    juce::MidiBuffer pending;
    int at = 0;   // samples rendered

    explicit Run (const juce::var& params = {}) : bass (params) { bass.prepare (rate, block); }

    void on (int sample, int note, int vel = 127) { pending.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), sample); }
    void off (int sample, int note) { pending.addEvent (juce::MidiMessage::noteOff (1, note), sample); }

    /** Renders until `until` samples, feeding the pending events on their samples. */
    void to (int until)
    {
        while (at < until)
        {
            const int n = juce::jmin (block, until - at);
            juce::MidiBuffer midi;
            for (const auto m : pending)
                if (m.samplePosition >= at && m.samplePosition < at + n)
                    midi.addEvent (m.getMessage(), m.samplePosition - at);
            std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
            float* ch[2] { l.data(), r.data() };
            engine::ProcessContext ctx;
            ctx.midi = &midi;
            bass.process (ch, 2, n, ctx);
            left.insert (left.end(), l.begin(), l.end());
            right.insert (right.end(), r.begin(), r.end());
            at += n;
        }
    }

    /** Frequency from zero crossings between two times (seconds). */
    double hzBetween (double from, double to) const
    {
        const int a = (int) (from * rate), b = juce::jmin ((int) left.size() - 1, (int) (to * rate));
        int ups = 0, first = -1, last = -1;
        for (int i = a + 1; i <= b; ++i)
            if (left[(size_t) i - 1] < 0.0f && left[(size_t) i] >= 0.0f) { ++ups; if (first < 0) first = i; last = i; }
        return ups > 1 ? (double) (ups - 1) * rate / (double) (last - first) : 0.0;
    }

    float peakBetween (double from, double to) const
    {
        float p = 0.0f;
        for (int i = (int) (from * rate); i < juce::jmin ((int) left.size(), (int) (to * rate)); ++i) p = juce::jmax (p, std::abs (left[(size_t) i]));
        return p;
    }

    bool allFinite() const
    {
        for (auto v : left) if (! std::isfinite (v)) return false;
        return true;
    }
};

double hzOf (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

void test808()
{
    std::printf ("808: pitch, punch, glide, length, cut, params\n");
    {
        Run r;
        r.on (0, 36);
        r.off (2400, 36);   // 50 ms note: the 808 still rings
        r.to ((int) (2.0 * rate));
        check (r.allFinite(), "no NaN or inf");
        const double settled = r.hzBetween (0.3, 0.6);
        check (std::abs (settled - hzOf (36)) < 1.0, "settles on the note: C2 = 65.4 Hz (got " + juce::String (settled, 2) + ")");
        juce::DynamicObject::Ptr slow = new juce::DynamicObject();
        slow->setProperty ("punchTime", 150.0);
        Run pr (juce::var (slow.get()));
        pr.on (0, 36);
        pr.to ((int) (0.6 * rate));
        const double early = pr.hzBetween (0.0, 0.05), late = pr.hzBetween (0.3, 0.6);
        check (early > hzOf (36) * 1.3 && std::abs (late - hzOf (36)) < 1.0,
               "punch starts the note higher and falls to it (" + juce::String (early, 1) + " Hz, then " + juce::String (late, 1) + ")");
        check (r.peakBetween (0.2, 0.3) > 0.2f, "rings on after a short note (one-shot by default)");
        check (r.peakBetween (1.9, 2.0) < r.peakBetween (0.2, 0.3) * 0.1f, "decays over its Length");
        check (r.peakBetween (0.0, 2.0) <= 1.2f, "level stays sane");
    }
    {
        // A slide: 43 starts while 36 is still held -> no retrigger, the pitch bends up over Glide.
        juce::DynamicObject::Ptr p = new juce::DynamicObject();
        p->setProperty ("glide", 100.0);
        p->setProperty ("punch", 0.0);
        Run r (juce::var (p.get()));
        r.on (0, 36);
        r.on (24000, 43);   // at 0.5 s, 36 still held
        r.off (24001, 36);
        r.to ((int) (1.0 * rate));
        const double before = r.hzBetween (0.3, 0.49);
        const double mid = r.hzBetween (0.54, 0.56);
        const double after = r.hzBetween (0.7, 0.9);
        check (std::abs (before - hzOf (36)) < 1.0, "plays the first note");
        check (mid > hzOf (36) + 2.0 && mid < hzOf (43) - 2.0, "half way through the glide, between the notes (" + juce::String (mid, 1) + " Hz)");
        check (std::abs (after - hzOf (43)) < 1.0, "lands on the new note");
        // No retrigger: the level keeps decaying through the slide instead of jumping back up.
        check (r.peakBetween (0.5, 0.6) <= r.peakBetween (0.4, 0.5) * 1.01f, "a slide does not restart the envelope");
    }
    {
        // A new hit after release restarts the envelope (and the punch) without a click.
        juce::DynamicObject::Ptr p = new juce::DynamicObject();
        p->setProperty ("length", 400.0);
        Run r (juce::var (p.get()));
        r.on (0, 36);
        r.off (100, 36);
        r.on (24000, 38);
        r.off (24100, 38);
        r.to ((int) (0.8 * rate));
        check (r.peakBetween (0.5, 0.55) > r.peakBetween (0.45, 0.5) * 3.0f, "a separate note hits again");
        float biggestJump = 0.0f;
        for (size_t i = 1; i < r.left.size(); ++i) biggestJump = juce::jmax (biggestJump, std::abs (r.left[i] - r.left[i - 1]));
        check (biggestJump < 0.05f, "no clicks (largest sample step " + juce::String (biggestJump, 4) + ")");
    }
    {
        // Releasing the newer key while an older one is held glides back to it.
        juce::DynamicObject::Ptr p = new juce::DynamicObject();
        p->setProperty ("punch", 0.0);
        p->setProperty ("glide", 20.0);
        Run r (juce::var (p.get()));
        r.on (0, 36);
        r.on (9600, 48);
        r.off (19200, 48);
        r.to ((int) (0.7 * rate));
        check (std::abs (r.hzBetween (0.25, 0.39) - hzOf (48)) < 1.5, "the held top note plays");
        check (std::abs (r.hzBetween (0.5, 0.69) - hzOf (36)) < 1.0, "releasing it glides back to the key still held");
    }
    {
        juce::DynamicObject::Ptr p = new juce::DynamicObject();
        p->setProperty ("cut", 1.0);
        Run r (juce::var (p.get()));
        r.on (0, 36);
        r.off (9600, 36);
        r.to ((int) (0.5 * rate));
        check (r.peakBetween (0.3, 0.5) < 1.0e-3f, "Cut at note end: silent soon after the note ends");
    }
    {
        Run soft, loud;
        soft.on (0, 36, 40);
        loud.on (0, 36, 127);
        soft.to (9600);
        loud.to (9600);
        check (soft.peakBetween (0.05, 0.2) < loud.peakBetween (0.05, 0.2) * 0.85f, "velocity changes the level (50 % by default)");
    }
    Bass808 b;
    check (juce::approximatelyEqual (b.getParameter ("glide"), 60.0), "glide defaults to Spec 7's 60 ms slide time");
    b.setParameter ("tone", 99999.0);
    check (juce::approximatelyEqual (b.getParameter ("tone"), 12000.0), "params are clamped");
    check (b.automatableParameters().size() == (size_t) Bass808::numParams && b.automatesInSubBlocks(), "every knob can be automated");
    check (b.automationRange (Bass808::cut).isToggle(), "Cut automates as a switch");
}

void testRollLogic()
{
    std::printf ("Rolls: rates, hits, R cycling, step rolls, saving\n");
    check (rollHits (240, 60) == 4 && rollHits (240, 80) == 3 && rollHits (240, 240) == 1 && rollHits (240, 0) == 1
               && rollHits (480, 160) == 3 && rollHits (240, 77) == 1, "hits per note length");
    check (rollLabel (80) == "1/32 T" && rollLabel (0) == "off", "labels");
    int t = 0;
    std::vector<int> seen;
    do { t = nextRollTicks (240, t); seen.push_back (t); } while (t != 0 && seen.size() < 10);
    check (seen == std::vector<int> { 120, 80, 60, 40, 0 }, "R on a 1/16 step: 1/32, 1/32 T, 1/64, 1/64 T, off");
    check (nextRollTicks (120, 0) == 60, "a 1/32 step starts at 1/64");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = s.getTracks().front();
    const auto beat = s.getPatterns().front().getId();
    const auto hat = kit.getRows()[3].getId();   // Closed hat
    const int before = (int) s.findPattern (beat).getNotes().size();
    setStepRoll (*doc, beat, hat, 5, { 60, -40, 7 });
    auto cells = rowCells (s.findPattern (beat), hat);
    check (cells[5].on && cells[5].rollTicks == 60 && cells[5].rollHits == 4 && cells[5].rollVelocity == -40,
           "rolling an empty step turns it on with the roll");
    check (cells[5].rollPitch == 0, "a hit row keeps no pitch ramp");
    doc->getUndoManager().undo();
    check ((int) s.findPattern (beat).getNotes().size() == before, "one undo takes the step and its roll off together");

    ed.setStep (beat, hat, 6, true);
    setStepRoll (*doc, beat, hat, 6, { 80, 0, 0 });
    setStepRoll (*doc, beat, hat, 6, { 0, 0, 0 });
    cells = rowCells (s.findPattern (beat), hat);
    check (cells[6].on && cells[6].rollTicks == 0 && cells[6].rollHits == 1, "Roll off keeps the step");
    auto n = s.findPattern (beat).getNotes()[(size_t) cells[6].topIndex];
    check (! n.state.hasProperty (P::rollTicks) && ! n.state.hasProperty (P::rollVelocity), "a plain note saves no roll keys");

    // Bad rates are dropped; note rows keep a pitch ramp; Make hit row drops it.
    const auto keys = kit.getRows()[7].getId();
    ed.addNote (beat, keys, 0, 240, 100, 60);
    auto rn = rowNotes (s.findPattern (beat), keys);
    setRoll (ed, s.findPattern (beat), { rn[0].index }, { 77, 0, 5 });
    check (s.findPattern (beat).getNotes()[(size_t) rn[0].index].getRollTicks() == 0, "a rate that is not on the menu means no roll");
    setRoll (ed, s.findPattern (beat), { rn[0].index }, { 60, 50, 5 });
    rn = rowNotes (s.findPattern (beat), keys);
    check (rn[0].data.rollTicks == 60 && rn[0].data.rollPitch == 5 && rn[0].data.rollVelocity == 50, "a note row keeps its pitch ramp");
    ed.setRowKind (kit.getId(), keys, RowKind::hit);
    rn = rowNotes (s.findPattern (beat), keys);
    check (rn[0].data.rollTicks == 60 && rn[0].data.rollPitch == 0, "Make hit row keeps the roll, drops its pitch ramp");
    // Clone copies rolls.
    const auto copy = ed.clonePattern (beat);
    check (rowNotes (s.findPattern (copy), keys)[0].data.rollTicks == 60, "a cloned pattern keeps its rolls");
}

void test808Track()
{
    std::printf ("808 track: add, instrument swap, params\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    const int tracksBefore = (int) doc->getSong().getTracks().size();
    const auto id = ed.add808Track ("808");
    auto t = doc->getSong().findTrack (id);
    check (t.getType() == TrackType::instrument && t.getInstrument().getType() == InsertType::bass808, "an Instrument track playing 808");
    check (t.getRows().size() == 1 && t.getRows()[0].getKind() == RowKind::note && t.getRows()[0].getRoot() == 36, "one 808 note row at C2");
    doc->getUndoManager().undo();
    check ((int) doc->getSong().getTracks().size() == tracksBefore, "one undo step");
    doc->getUndoManager().redo();
    ed.setInstrumentParam (id, "glide", 120.0);
    check ((double) doc->getSong().findTrack (id).getInstrument().getParams()["glide"] == 120.0, "knob values save in the instrument's params");
    Bass808 fromSong (doc->getSong().findTrack (id).getInstrument().getParams());
    check (juce::approximatelyEqual (fromSong.getParameter ("glide"), 120.0), "and load back into the 808");
    ed.setBuiltinInstrument (id, InsertType::talentShow);
    check (doc->getSong().findTrack (id).getInstrument().getType() == InsertType::talentShow, "swap back to Talent Show");
    check (ed.setBuiltinInstrument (id, "lka.vstrip").isEmpty(), "only instruments can be instruments");
}
} // namespace

void runInstrumentTests (int& checks, int& failures)
{
    ichecks = &checks;
    ifailures = &failures;
    test808();
    testRollLogic();
    test808Track();
}
