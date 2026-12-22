// LKA Campus basic piano roll. AGPLv3.
#include "PianoRollPanel.h"
#include "PitchAnalyses.h"
#include <array>
#include <cmath>
#include <optional>
#include <limits>

namespace campus
{
using namespace patterns;

namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }
const juce::String arrow (juce::CharPointer_UTF8 (" \xe2\x96\xbe"));
bool isBlackKey (int note) { const int pc = note % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

juce::String barsBeatsStep (juce::int64 tick)
{
    const auto bar = tick / 3840, beat = (tick % 3840) / 960, step = (tick % 960) / 240;
    return juce::String (bar + 1) + "." + juce::String (beat + 1) + "." + juce::String (step + 1);
}

juce::String lengthText (juce::int64 ticks)
{
    if (ticks % 240 == 0) return juce::String (ticks / 240) + (ticks == 240 ? " step" : " steps");
    return juce::String (ticks) + " ticks";
}
} // namespace

// ---- Canvas: ruler, keys, notes, velocity lane -------------------------------------------------

class PianoRollPanel::Canvas final : public juce::Component, public juce::TooltipClient
{
public:
    Canvas (PianoRollPanel& p, PatternUi& u) : panel (p), ui (u)
    {
        setWantsKeyboardFocus (false);
        setRows ({});
        help (*this, "Click to draw a note, drag right for its length. Drag a note to move it, its right edge to stretch it; "
                     "right-click deletes. Ctrl-drag selects, Shift-drag copies, Alt+click plays every note in line with the mouse (drag to scrub); "
                     "pressing Alt during a drag turns snap off. Double-click toggles slide.");
    }

    /** Hover tips for the edges (keys, chord strip, ruler, velocity); the notes area stays quiet. */
    juce::String getTooltip() override
    {
        const auto pos = getMouseXYRelative();
        if (pos.y < chordStripHeight) return "Chords: the names of the chords in this row";
        if (pos.y < rulerHeight) return "Click or drag to move the playhead";
        if (velocityArea().contains (pos)) return "Velocity: drag a bar up or down to set how hard that note plays";
        if (pos.x < keysWidth) return "Click a key to hear it";
        return {};
    }

    // The top 14 px of the ruler is the chord strip (Spec 15): names of the chords in the row.
    static constexpr int keysWidth = 54, chordStripHeight = 14, rulerHeight = 36, velocityHeight = 64;
    double pixelsPerTick = 0.25, scrollTick = 0;
    float rowHeight = 13.0f;
    double topNote = 84;          // row position at the top edge (fractional while scrolling); = note with Fold off
    juce::int64 playTick = -1;
    bool playFaint = false;   // stopped, and the song's playhead is not on a clip of this pattern

    // Fold (Spec 15): the rows shown, low to high, and each note's position among them. A note
    // on a folded-away row sits at the position of the shown row below it.
    std::vector<int> rows;
    std::array<int, 128> posOf {};
    std::array<bool, 128> shown {};

    // Chord tool hover (Spec 15): the chord that a click would draw.
    std::optional<StampedChord> hoverChord;
    juce::int64 hoverTick = 0;

    void setRows (std::vector<int> r)
    {
        if (r.empty()) for (int n = 0; n < 128; ++n) r.push_back (n);
        // Keep the note in the middle of the view in the middle.
        const bool had = ! rows.empty();
        const int centreNote = had ? noteAt ((float) noteArea().getCentreY()) : 60;
        const bool same = r == rows;
        rows = std::move (r);
        shown.fill (false);
        int pos = 0;
        for (int n = 0; n < 128; ++n)
        {
            while (pos + 1 < (int) rows.size() && rows[(size_t) pos + 1] <= n) ++pos;
            posOf[(size_t) n] = pos;
        }
        for (int n : rows) shown[(size_t) n] = true;
        if (had && ! same)
        {
            const double visible = (double) noteArea().getHeight() / rowHeight;
            topNote = (double) posOf[(size_t) juce::jlimit (0, 127, centreNote)] + visible * 0.5;
        }
        clampTop();
    }
    void clampTop()
    {
        const double visible = (double) noteArea().getHeight() / rowHeight;
        topNote = juce::jlimit (juce::jmin (visible - 1.0, (double) rows.size() - 1.0), juce::jmax (0.0, (double) rows.size() - 1.0), topNote);
    }

    Pattern pattern() const { return ui.pattern(); }
    Row row() const { return ui.row(); }

    juce::Rectangle<int> noteArea() const { return { keysWidth, rulerHeight, getWidth() - keysWidth, getHeight() - rulerHeight - velocityHeight }; }
    juce::Rectangle<int> velocityArea() const { return { keysWidth, getHeight() - velocityHeight, getWidth() - keysWidth, velocityHeight }; }

    float xOf (juce::int64 tick) const { return (float) keysWidth + (float) (((double) tick - scrollTick) * pixelsPerTick); }
    juce::int64 tickAt (float x) const { return (juce::int64) std::floor (scrollTick + (double) (x - (float) keysWidth) / pixelsPerTick); }
    float yOf (int note) const { return (float) rulerHeight + (float) (topNote - (double) posOf[(size_t) juce::jlimit (0, 127, note)]) * rowHeight; }
    int noteAt (float y) const
    {
        if (rows.empty()) return juce::jlimit (0, 127, (int) std::ceil (topNote - (double) (y - (float) rulerHeight) / rowHeight));
        const int pos = juce::jlimit (0, (int) rows.size() - 1, (int) std::ceil (topNote - (double) (y - (float) rulerHeight) / rowHeight));
        return rows[(size_t) pos];
    }
    /** The shown rows between two notes (inclusive), for painting. */
    std::vector<int> rowsBetween (int lo, int hi) const
    {
        std::vector<int> out;
        for (int n : rows) if (n >= lo && n <= hi) out.push_back (n);
        return out;
    }

    juce::Rectangle<float> rectOf (const NoteData& n) const
    {
        const float x = xOf (n.tick), r = xOf (n.tick + n.length);
        return { x, yOf (n.note), juce::jmax (3.0f, r - x), rowHeight };
    }

    void fit()
    {
        auto p = pattern();
        if (! p.isValid() || getWidth() <= keysWidth) return;
        const auto len = juce::jmax<juce::int64> (3840, p.getLengthTicks());
        pixelsPerTick = (double) (getWidth() - keysWidth - 12) / (double) len;
        scrollTick = 0;
        // Centre the row's notes, or its root when it is empty (Spec 13).
        int lo = 127, hi = 0;
        for (auto& rn : rowNotes (p, row().getId())) { lo = juce::jmin (lo, rn.data.note); hi = juce::jmax (hi, rn.data.note); }
        const double centre = lo <= hi ? (posOf[(size_t) lo] + posOf[(size_t) hi]) * 0.5 : (double) posOf[(size_t) juce::jlimit (0, 127, row().getRoot())];
        const double visible = (double) noteArea().getHeight() / rowHeight;
        topNote = centre + visible * 0.5;
        clampTop();
        repaint();
    }

    // ---- painting ----

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg());
        auto p = pattern();
        auto rw = row();
        if (! p.isValid() || ! rw.isValid())
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (13.0f));
            g.drawFittedText (! p.isValid() ? "No pattern open. Make a beat in the step grid first."
                                            : "This track has no note rows. In the step grid, right-click a row and pick \"Make this a note row\".",
                              getLocalBounds().reduced (20), juce::Justification::centred, 2);
            return;
        }
        const auto key = SongKey::of (ui.song());
        const auto area = noteArea();
        const auto len = p.getLengthTicks();
        const auto colour = colourFromHex (ui.track().getColour());

        // Rows: in-key lighter, C rows tinted, out-of-key darker (Spec 13).
        g.saveState();
        g.reduceClipRegion (area);
        const int first = noteAt ((float) area.getBottom()), last = noteAt ((float) area.getY());
        for (int n : rowsBetween (first, last))
        {
            const float y = yOf (n);
            auto c = inKey (n, key) ? juce::Colour (0xff202020) : juce::Colour (0xff141414);
            if (n % 12 == key.root) c = c.interpolatedWith (Pal::yellow(), 0.06f);
            g.setColour (c);
            g.fillRect ((float) area.getX(), y, (float) area.getWidth(), rowHeight);
            g.setColour (juce::Colour (0xff0c0c0c));
            g.fillRect ((float) area.getX(), y + rowHeight - 1.0f, (float) area.getWidth(), 1.0f);
        }
        // Grid lines: snap (faint), beats, bars.
        const auto snap = juce::jmax<juce::int64> (1, ui.snapTicks);
        for (auto t = floorToGrid ((juce::int64) scrollTick, snap); xOf (t) < (float) area.getRight(); t += snap)
        {
            if (t < 0) continue;
            const float x = xOf (t);
            const bool bar = t % 3840 == 0, beat = t % 960 == 0;
            g.setColour (bar ? juce::Colour (0xff4a4a4a) : beat ? juce::Colour (0xff2e2e2e) : juce::Colour (0xff1c1c1c));
            g.fillRect (x, (float) area.getY(), bar ? 1.5f : 1.0f, (float) area.getHeight());
        }
        // Past the pattern's end: not editable.
        if (xOf (len) < (float) area.getRight())
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRect (juce::Rectangle<float> (xOf (len), (float) area.getY(), (float) area.getRight() - xOf (len), (float) area.getHeight()));
        }

        // Ghost notes (Spec 15): other rows' notes, faint, behind; never selectable, never played.
        for (auto& gh : panel.ghosts)
        {
            if (! shown[(size_t) juce::jlimit (0, 127, gh.note)] || gh.tick >= len) continue;
            auto r = rectOf ({ {}, gh.tick, gh.length, 0, gh.note, false }).reduced (0.5f, 2.0f);
            const auto gc = colourFromHex (gh.colour);
            g.setColour (gc.withAlpha (0.22f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (gc.withAlpha (0.45f));
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
        }

        // Notes.
        const auto notes = rowNotes (p, rw.getId());
        const auto chords = findChords (p, rw.getId(), key);
        for (auto& rn : notes)
        {
            if (rn.data.tick >= len) continue;   // hidden past the end until the pattern grows again
            auto r = rectOf (rn.data).reduced (0.5f, 1.0f);
            const bool sel = panel.selection.count (rn.index) > 0;
            // A muted note (format 10) is drawn hollow and grey: still there, not played.
            const auto body = rn.data.muted ? Pal::muted().withAlpha (0.35f)
                                            : colour.withMultipliedBrightness (0.55f + 0.45f * (float) rn.data.velocity / 127.0f);
            const bool heard = listening.count (rn.index) > 0;
            g.setColour (sel || heard ? body.brighter (0.35f) : body);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (heard ? Pal::yellow() : sel ? Pal::text() : colour.darker (0.5f));
            g.drawRoundedRectangle (r, 3.0f, sel || heard ? 1.5f : 1.0f);
            if (r.getWidth() > 34.0f && rowHeight >= 11.0f)
            {
                // The top note of a recognised chord carries the chord's name when there is room (Spec 15).
                juce::String text = noteName (rn.data.note);
                for (auto& ch : chords)
                    if (ch.tick == rn.data.tick && ch.highNote == rn.data.note && r.getWidth() > 70.0f)
                        text << "  " << ch.name;
                g.setColour (Pal::ink());
                g.setFont (lkc::Fonts::body (juce::jmin (10.5f, rowHeight - 2.0f), true));
                g.drawText (text, r.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);
            }
            if (rn.data.slide)
            {
                g.setColour (Pal::ink());
                g.drawLine (r.getRight() - 9.0f, r.getBottom() - 2.0f, r.getRight() - 2.0f, r.getY() + 2.0f, 1.5f);
            }
            if (const int hits = rollHits (rn.data.length, rn.data.rollTicks); hits > 1)
            {
                // A roll (set in the step grid): a notch where each repeat starts.
                g.setColour (Pal::ink().withAlpha (0.8f));
                for (int k = 1; k < hits; ++k)
                {
                    const float x = r.getX() + r.getWidth() * (float) (k * rn.data.rollTicks) / (float) juce::jmax<juce::int64> (1, rn.data.length);
                    g.drawLine (x, r.getY() + 1.0f, x, r.getBottom() - 1.0f, 1.0f);
                }
            }
            if (! inKey (rn.data.note, key))
            {
                g.setColour (Pal::tangerine());
                g.fillEllipse (r.getX() - 3.0f, r.getCentreY() - 2.5f, 5.0f, 5.0f);
            }
        }
        if (hoverChord.has_value())
        {
            for (int n : hoverChord->notes)
            {
                auto r = rectOf ({ {}, hoverTick, juce::jmin (ui.newNoteTicks, len - hoverTick), 0, n, false }).reduced (0.5f, 1.0f);
                g.setColour (colour.withAlpha (0.25f));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (Pal::text().withAlpha (0.8f));
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
            }
        }
        if (! box.isEmpty())
        {
            g.setColour (Pal::yellow().withAlpha (0.12f));
            g.fillRect (box);
            g.setColour (Pal::yellow());
            g.drawRect (box, 1.0f);
        }
        if (listenTick >= 0)
        {
            g.setColour (Pal::yellow());
            g.fillRect (xOf (listenTick), (float) area.getY(), 1.5f, (float) area.getHeight());
        }
        if (playTick >= 0)
        {
            g.setColour (Pal::text().withAlpha (playFaint ? 0.5f : 1.0f));
            g.fillRect (xOf (playTick), (float) area.getY(), 1.5f, (float) area.getHeight());
        }
        g.restoreState();

        paintKeys (g, key);
        paintRuler (g, len, chords);
        paintVelocity (g, notes, colour, len);
    }

    void paintKeys (juce::Graphics& g, SongKey key)
    {
        auto area = juce::Rectangle<int> (0, rulerHeight, keysWidth, noteArea().getHeight());
        g.saveState();
        g.reduceClipRegion (area);
        g.setColour (Pal::surface());
        g.fillRect (area);
        const int first = noteAt ((float) area.getBottom()), last = noteAt ((float) area.getY());
        for (int n : rowsBetween (first, last))
        {
            const float y = yOf (n);
            const bool black = isBlackKey (n);
            g.setColour (black ? juce::Colour (0xff111111) : juce::Colour (0xffd9d4c8));
            g.fillRect (black ? 0.0f : 0.0f, y, black ? (float) keysWidth * 0.62f : (float) keysWidth - 1.0f, rowHeight - 1.0f);
            if ((n % 12 == 0 || (int) rows.size() < 128) && rowHeight >= 9.0f)
            {
                g.setColour (juce::Colour (0xff222222));
                g.setFont (lkc::Fonts::body (juce::jmin (10.0f, rowHeight - 1.0f), true));
                g.drawText (noteName (n), juce::Rectangle<float> (0, y, (float) keysWidth - 5.0f, rowHeight).toNearestInt(), juce::Justification::centredRight);
            }
            if (inKey (n, key))
            {
                g.setColour (Pal::yellow().withAlpha (0.8f));
                g.fillRect ((float) keysWidth - 3.0f, y + 1.0f, 2.0f, rowHeight - 3.0f);
            }
        }
        g.restoreState();
        g.setColour (Pal::outline());
        g.fillRect (keysWidth - 1, rulerHeight, 1, area.getHeight());
    }

    void paintRuler (juce::Graphics& g, juce::int64 len, const std::vector<FoundChord>& chords)
    {
        // Chord strip (Spec 15): any group of notes that starts together and forms a known chord.
        auto strip = juce::Rectangle<int> (0, 0, getWidth(), chordStripHeight);
        g.setColour (Pal::bg());
        g.fillRect (strip);
        g.saveState();
        g.reduceClipRegion (strip.withTrimmedLeft (keysWidth));
        for (size_t i = 0; i < chords.size(); ++i)
        {
            const auto& ch = chords[i];
            if (ch.tick >= len) continue;
            const float x = xOf (ch.tick);
            const float end = i + 1 < chords.size() ? xOf (chords[i + 1].tick) : xOf (ch.tick + ch.length) + 60.0f;
            g.setColour (Pal::yellow().withAlpha (0.7f));
            g.fillRect (x, 2.0f, 1.0f, (float) chordStripHeight - 3.0f);
            g.setColour (Pal::text());
            g.setFont (lkc::Fonts::body (10.0f, true));
            g.drawText (ch.name, juce::Rectangle<float> (x + 3.0f, 0.0f, juce::jmax (8.0f, end - x - 5.0f), (float) chordStripHeight).toNearestInt(),
                        juce::Justification::centredLeft, true);
        }
        g.restoreState();
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (9.5f, true));
        g.drawText ("chords", juce::Rectangle<int> (0, 0, keysWidth, chordStripHeight), juce::Justification::centred);

        g.saveState();
        g.setOrigin (0, chordStripHeight);
        constexpr int barHeight = rulerHeight - chordStripHeight;
        auto r = juce::Rectangle<int> (0, 0, getWidth(), barHeight);
        g.setColour (Pal::surface());
        g.fillRect (r);
        g.setColour (Pal::outline());
        g.fillRect (0, barHeight - 1, getWidth(), 1);
        g.fillRect (0, -1, getWidth(), 1);
        g.saveState();
        g.reduceClipRegion (r.withTrimmedLeft (keysWidth));
        for (juce::int64 t = juce::jmax<juce::int64> (0, floorToGrid ((juce::int64) scrollTick, 960)); xOf (t) < (float) getWidth(); t += 960)
        {
            const float x = xOf (t);
            const bool bar = t % 3840 == 0;
            g.setColour (t >= len ? Pal::outline() : (bar ? Pal::text() : Pal::muted()));
            g.fillRect (x, bar ? 6.0f : 13.0f, 1.0f, bar ? 16.0f : 9.0f);
            if (bar)
            {
                g.setFont (lkc::Fonts::body (11.0f, true));
                g.drawText (juce::String (t / 3840 + 1), juce::Rectangle<float> (x + 4.0f, 2.0f, 40.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft);
            }
        }
        if (playTick >= 0)
        {
            g.setColour (Pal::yellow().withAlpha (playFaint ? 0.5f : 1.0f));
            juce::Path tri;
            const float x = xOf (playTick);
            tri.addTriangle (x - 5.0f, 12.0f, x + 5.0f, 12.0f, x, 21.0f);
            g.fillPath (tri);
        }
        g.restoreState();
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (10.0f, true));
        g.drawText ("keys", juce::Rectangle<int> (0, 0, keysWidth, barHeight), juce::Justification::centred);
        g.restoreState();
    }

    void paintVelocity (juce::Graphics& g, const std::vector<RowNote>& notes, juce::Colour colour, juce::int64 len)
    {
        auto area = velocityArea();
        g.setColour (Pal::surface());
        g.fillRect (area.withX (0).withWidth (getWidth()));
        g.setColour (Pal::outline());
        g.fillRect (0, area.getY(), getWidth(), 1);
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (10.0f, true));
        g.drawText ("Vel", juce::Rectangle<int> (0, area.getY(), keysWidth, area.getHeight()), juce::Justification::centred);
        g.saveState();
        g.reduceClipRegion (area);
        const float bottom = (float) area.getBottom() - 4.0f, top = (float) area.getY() + 6.0f;
        for (auto& rn : notes)
        {
            if (rn.data.tick >= len) continue;
            const float x = xOf (rn.data.tick);
            const float y = bottom - (bottom - top) * (float) rn.data.velocity / 127.0f;
            const bool sel = panel.selection.count (rn.index) > 0;
            g.setColour (sel ? Pal::yellow() : colour);
            g.fillRect (x, y, 2.0f, bottom - y);
            g.fillEllipse (x - 3.0f, y - 3.0f, 8.0f, 8.0f);
        }
        g.restoreState();
    }

    // ---- hit testing ----

    struct Hit { int index = -1; bool edge = false; };
    Hit hitAt (juce::Point<float> pos) const
    {
        auto p = pattern();
        Hit h;
        for (auto& rn : rowNotes (p, row().getId()))
        {
            if (rn.data.tick >= p.getLengthTicks()) continue;
            auto r = rectOf (rn.data);
            if (r.contains (pos))
            {
                h.index = rn.index;
                h.edge = pos.x >= r.getRight() - juce::jmin (6.0f, r.getWidth() * 0.35f);
            }
        }
        return h;
    }

    int stemAt (float x) const
    {
        auto p = pattern();
        int best = -1;
        float bestD = 6.0f;
        for (auto& rn : rowNotes (p, row().getId()))
        {
            const float d = std::abs (xOf (rn.data.tick) - x);
            if (d < bestD || (juce::approximatelyEqual (d, bestD) && panel.selection.count (rn.index) > 0)) { bestD = d; best = rn.index; }
        }
        return best;
    }

    /** Left-right arrows wherever a press would stretch a note, the plain pointer elsewhere. Left
        alone during a drag, so a stretch keeps its arrows when the mouse runs ahead of the edge. */
    void updateCursor (juce::Point<float> pos, const juce::ModifierKeys& mods)
    {
        if (drag != Drag::none) return;
        const bool stretches = noteArea().toFloat().contains (pos) && ! isListenClick (mods)
                            && edgeStretches (ui.state.tools.getActive(), mods.isCommandDown(), mods.isShiftDown(), mods.isPopupMenu())
                            && hitAt (pos).edge;
        setMouseCursor (stretches ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    /** The same, for changes under a still mouse: a tool key, Ctrl, Alt, scrolling, undo. */
    void updateCursor()
    {
        if (isMouseOver()) updateCursor (getMouseXYRelative().toFloat(), juce::ModifierKeys::currentModifiers);
    }

    // ---- gestures ----

    enum class Drag { none, draw, move, stretch, box, paint, erase, velocity, audition, slip, ruler, mute, listen } drag = Drag::none;
    std::vector<int> dragIdx;
    std::vector<NoteData> orig;
    juce::int64 anchorTick = 0, lastPaintTick = -1;
    int anchorNote = 0, lastPreviewNote = -1;
    bool copied = false, gestureOpen = false, boxAdds = false;
    int muteTo = -1, mutedInDrag = 0;   // Mute tool drag: -1 = not decided yet, else 0 / 1
    juce::Rectangle<float> box;
    std::set<int> boxStart;
    juce::int64 listenTick = -1;        // Alt+click: where in time the notes are being heard
    std::set<int> listening;            // and which notes those are

    /** Alt+click (as FL's Alt+right-click): not with Ctrl, which selects (and is AltGr on Windows). */
    static bool isListenClick (const juce::ModifierKeys& m) { return m.isAltDown() && ! m.isCommandDown() && ! m.isMiddleButtonDown(); }

    /** Sounds every note of the row that crosses x, and stops the ones that no longer do. */
    void listenAt (float x)
    {
        listenTick = tickAt (x);
        listening.clear();
        std::vector<Transport::HeldNote> sound;
        for (auto& rn : notesAt (pattern(), row().getId(), listenTick))
        {
            listening.insert (rn.index);
            sound.push_back ({ rn.data.note, rn.data.velocity, rn.data.tick });
        }
        ui.state.getTransport().holdNotes (ui.track().getId(), row().getId(), sound);
        repaint();
    }

    void stopListening()
    {
        ui.state.getTransport().holdNotes ({}, {}, {});
        listening.clear();
        listenTick = -1;
        repaint();
    }

    juce::int64 snapOf (const juce::MouseEvent& e) const { return e.mods.isAltDown() ? 1 : juce::jmax<juce::int64> (1, ui.snapTicks); }
    SongEditor editor() const { return SongEditor (ui.state.getDocument()); }

    void begin (const juce::String& name) { if (! gestureOpen) { ui.state.getDocument().beginGesture (name); gestureOpen = true; } }

    int pitchFor (int note) const { return ui.keepInKey ? snapUpInKey (note, SongKey::of (ui.song())) : note; }

    void capture (const std::vector<int>& idx)
    {
        dragIdx = idx;
        orig.clear();
        auto notes = pattern().getNotes();
        for (int i : idx) orig.push_back (NoteData::from (notes[(size_t) i]));
    }

    std::vector<int> selectionVector() const { return { panel.selection.begin(), panel.selection.end() }; }
    void select (const std::vector<int>& idx) { panel.selection = { idx.begin(), idx.end() }; }

    /** A ruler click: the song goes to where this pattern plays that tick. */
    void movePlayheadTo (const Pattern& p, juce::int64 patternTick)
    {
        ui.state.setPlayheadTick (patterns::songTickForPattern (ui.song(), p, patternTick, ui.state.playheadTick()));
        panel.playheadMoved();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        panel.grabKeyboardFocus();
        drag = Drag::none;
        copied = false;
        auto p = pattern();
        auto rw = row();
        if (! p.isValid() || ! rw.isValid()) return;
        const auto pos = e.position;
        const auto trackId = ui.track().getId();

        if (pos.x < (float) keysWidth && pos.y > (float) rulerHeight && pos.y < (float) velocityArea().getY())
        {
            ui.state.getTransport().previewNote (trackId, rw.getId(), noteAt (pos.y), 100);   // keys always sound
            return;
        }
        if (pos.y < (float) rulerHeight)
        {
            drag = Drag::ruler;
            movePlayheadTo (p, floorToGrid (tickAt (pos.x), snapOf (e)));
            return;
        }
        if (velocityArea().toFloat().contains (pos))
        {
            const int stem = stemAt (pos.x);
            if (stem < 0) return;
            if (panel.selection.count (stem) == 0) select ({ stem });
            capture (selectionVector());
            anchorNote = (int) pos.y;
            begin ("Velocity");
            drag = Drag::velocity;
            mouseDrag (e);
            return;
        }

        if (isListenClick (e.mods))
        {
            // Hear the notes in line with the mouse, in every tool; nothing is edited.
            ui.state.tools.noteMouseUsed();
            hoverChord.reset();
            drag = Drag::listen;
            listenAt (pos.x);
            return;
        }

        const auto tool = ui.state.tools.getActive();
        ui.state.tools.noteMouseUsed();
        const auto hit = hitAt (pos);
        anchorTick = tickAt (pos.x);
        anchorNote = noteAt (pos.y);

        if (e.mods.isCommandDown() || (tool == Tool::select && hit.index < 0))
        {
            drag = Drag::box;
            boxAdds = e.mods.isShiftDown();
            boxStart = boxAdds ? panel.selection : std::set<int>();
            box = juce::Rectangle<float> (pos, pos);
            return;
        }
        if (e.mods.isPopupMenu() || tool == Tool::erase)
        {
            if (hit.index >= 0)
            {
                begin ("Delete notes");
                const bool inSel = panel.selection.count (hit.index) > 0 && e.mods.isPopupMenu();
                editor().removeNotes (p.getId(), inSel ? selectionVector() : std::vector<int> { hit.index });
                panel.selection.clear();
            }
            drag = Drag::erase;
            return;
        }
        if (tool == Tool::mute)
        {
            // Click a note to mute it (it stays, greyed, and doesn't play); click again to bring it
            // back. A click on a selected note does the whole selection, all one way. Dragging
            // across notes does each one it touches the same way as the first, as one undo step.
            drag = Drag::mute;
            muteTo = -1;
            mutedInDrag = 0;
            if (hit.index < 0) return;
            const bool inSel = panel.selection.count (hit.index) > 0;
            const auto idx = inSel ? selectionVector() : std::vector<int> { hit.index };
            const bool on = ! p.getNotes()[(size_t) hit.index].isMuted();
            muteTo = on ? 1 : 0;
            std::vector<NoteData> d;
            for (int i : idx) { auto n = NoteData::from (p.getNotes()[(size_t) i]); n.muted = on; d.push_back (n); }
            begin (on ? "Mute notes" : "Unmute notes");
            editor().updateNotes (p.getId(), idx, d);
            mutedInDrag = (int) idx.size();
            ui.say (juce::String (mutedInDrag) + (mutedInDrag == 1 ? " note " : " notes ") + (on ? "muted: kept, but silent." : "back on."));
            ui.state.changed();
            return;
        }
        if (tool == Tool::playback)
        {
            drag = Drag::audition;
            ui.state.getTransport().startAudition (ui.state.map().ticksToSamples (juce::jmax<juce::int64> (0, anchorTick)));
            return;
        }
        if (tool == Tool::slice)
        {
            if (hit.index < 0) return;
            auto d = NoteData::from (p.getNotes()[(size_t) hit.index]);
            const auto cut = roundToGrid (anchorTick, snapOf (e));
            if (cut <= d.tick || cut >= d.tick + d.length) return;
            ScopedCommand cmd (ui.state.getDocument(), "Slice note");
            auto second = d;
            second.tick = cut;
            second.length = d.tick + d.length - cut;
            d.length = cut - d.tick;
            editor().updateNotes (p.getId(), { hit.index }, { d });
            auto made = editor().addNotes (p.getId(), { second });
            select (made);
            return;
        }
        if (hit.index >= 0)
        {
            if (e.mods.isShiftDown() && tool != Tool::draw && tool != Tool::smart && tool != Tool::paint && tool != Tool::slip)
            {
                // Select tool: Shift-click adds to the selection.
                if (panel.selection.count (hit.index) > 0) panel.selection.erase (hit.index); else panel.selection.insert (hit.index);
                repaint();
                return;
            }
            if (panel.selection.count (hit.index) == 0) select ({ hit.index });
            if (hit.edge && edgeStretches (tool, e.mods.isCommandDown(), e.mods.isShiftDown(), e.mods.isPopupMenu()))
            {
                capture (selectionVector());
                begin ("Stretch notes");
                drag = Drag::stretch;
            }
            else
            {
                capture (selectionVector());
                begin (e.mods.isShiftDown() ? "Copy notes" : (tool == Tool::slip ? "Slip notes" : "Move notes"));
                drag = tool == Tool::slip ? Drag::slip : Drag::move;
                lastPreviewNote = NoteData::from (p.getNotes()[(size_t) hit.index]).note;
                ui.preview (trackId, rw.getId(), lastPreviewNote);
            }
            panel.repaint();
            return;
        }

        // Empty spot with the Chord tool (Spec 15): the clicked row is the root; drag right for the length.
        if (ui.chordTool)
        {
            const auto snap = snapOf (e);
            const auto start = juce::jlimit<juce::int64> (0, p.getLengthTicks() - 1, floorToGrid (anchorTick, snap));
            const auto chord = buildChord (pitchFor (anchorNote), ui.chord, SongKey::of (ui.song()));
            std::vector<NoteData> data;
            for (int n : chord.notes) data.push_back ({ rw.getId(), start, juce::jmin (ui.newNoteTicks, p.getLengthTicks() - start), 100, n, false });
            begin ("Stamp chord " + chord.name());
            auto made = editor().addNotes (p.getId(), data);
            select (made);
            capture (made);
            for (int n : chord.notes) ui.preview (trackId, rw.getId(), n);
            ui.say ("Chord: " + chord.readout());
            hoverChord.reset();
            drag = Drag::draw;
            panel.selectionEdited (made);
            return;
        }

        // Empty spot: Draw (and Smart) add a note; Paint lays a run of them.
        const auto snap = snapOf (e);
        const auto start = juce::jlimit<juce::int64> (0, p.getLengthTicks() - 1, floorToGrid (anchorTick, snap));
        const int note = pitchFor (anchorNote);
        begin (tool == Tool::paint ? "Paint notes" : "Draw note");
        auto made = editor().addNotes (p.getId(), { { rw.getId(), start, ui.newNoteTicks, 100, note, false } });
        select (made);
        capture (made);
        ui.preview (trackId, rw.getId(), note);
        drag = tool == Tool::paint ? Drag::paint : Drag::draw;
        lastPaintTick = start;
        panel.selectionEdited (made);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto p = pattern();
        if (! p.isValid() || drag == Drag::none) return;
        const auto pos = e.position;
        if (drag == Drag::listen) { listenAt (pos.x); return; }
        const auto snap = snapOf (e);
        const auto key = SongKey::of (ui.song());
        auto ed = editor();

        switch (drag)
        {
            case Drag::ruler:
                movePlayheadTo (p, floorToGrid (tickAt (pos.x), snap));
                break;
            case Drag::velocity:
            {
                auto area = velocityArea().toFloat();
                const float bottom = area.getBottom() - 4.0f, top = area.getY() + 6.0f;
                const int v = juce::jlimit (1, 127, juce::roundToInt ((bottom - pos.y) / (bottom - top) * 127.0f));
                auto data = orig;
                for (auto& d : data) d.velocity = v;
                dragIdx = ed.updateNotes (p.getId(), dragIdx, data);
                select (dragIdx);
                ui.say ("Velocity " + juce::String (v));
                break;
            }
            case Drag::box:
            {
                box = juce::Rectangle<float> (e.mouseDownPosition, pos);
                auto sel = boxStart;
                for (auto& rn : rowNotes (p, row().getId()))
                    if (rectOf (rn.data).intersects (box)) sel.insert (rn.index);
                panel.selection = sel;
                break;
            }
            case Drag::mute:
            {
                const auto hit = hitAt (pos);
                if (hit.index < 0) break;
                auto d = NoteData::from (p.getNotes()[(size_t) hit.index]);
                if (muteTo < 0) muteTo = d.muted ? 0 : 1;   // started on empty space: the first note decides
                if (d.muted == (muteTo == 1)) break;
                d.muted = muteTo == 1;
                begin (muteTo == 1 ? "Mute notes" : "Unmute notes");
                ed.updateNotes (p.getId(), { hit.index }, { d });
                ++mutedInDrag;
                ui.say (juce::String (mutedInDrag) + (mutedInDrag == 1 ? " note " : " notes ") + (muteTo == 1 ? "muted: kept, but silent." : "back on."));
                break;
            }
            case Drag::erase:
            {
                const auto hit = hitAt (pos);
                if (hit.index >= 0) { begin ("Delete notes"); ed.removeNotes (p.getId(), { hit.index }); panel.selection.clear(); }
                break;
            }
            case Drag::draw:
            case Drag::stretch:
            {
                // Length follows the mouse, snapped; a stretch stops at the pattern's end.
                auto data = orig;
                const auto delta = tickAt (pos.x) - anchorTick;
                for (auto& d : data)
                {
                    const auto base = drag == Drag::draw ? d.tick : d.tick + d.length;
                    const auto end = juce::jmax (d.tick + snap, roundToGrid (base + delta, snap));
                    d.length = juce::jmin (end, p.getLengthTicks()) - d.tick;
                    if (drag == Drag::draw) d.length = juce::jmax (d.length, juce::jmin (ui.newNoteTicks, p.getLengthTicks() - d.tick));
                }
                if (drag == Drag::draw && tickAt (pos.x) > anchorTick + snap / 2)
                    for (auto& d : data) d.length = juce::jmax (snap, juce::jmin (roundToGrid (tickAt (pos.x), snap), p.getLengthTicks()) - d.tick);
                dragIdx = ed.updateNotes (p.getId(), dragIdx, data);
                select (dragIdx);
                break;
            }
            case Drag::move:
            case Drag::slip:
            {
                if (orig.empty()) break;
                // The clicked note's start snaps; the rest of the selection keeps its spacing.
                const auto rawDelta = tickAt (pos.x) - anchorTick;
                auto dT = roundToGrid (orig.front().tick + rawDelta, snap) - orig.front().tick;
                const int dN = noteAt (pos.y) - anchorNote;
                if (! copied && e.mods.isShiftDown() && drag == Drag::move && (dT != 0 || dN != 0))
                {
                    dragIdx = ed.addNotes (p.getId(), orig);   // Shift-drag copies (Spec 9)
                    copied = true;
                }
                auto data = orig;
                juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
                for (auto& d : data) { first = juce::jmin (first, d.tick); last = juce::jmax (last, d.tick + d.length); }
                const auto len = p.getLengthTicks();
                if (drag == Drag::move) dT = juce::jlimit (-first, juce::jmax<juce::int64> (0, len - last), dT);
                for (auto& d : data)
                {
                    if (drag == Drag::slip)
                        d.tick = ((d.tick + dT) % len + len) % len;   // Slip: slides inside the pattern, wrapping round
                    else
                        d.tick += dT;
                    if (dN != 0 && d.note >= 0)
                    {
                        d.note = juce::jlimit (0, 127, d.note + dN);
                        if (ui.keepInKey && ! inKey (d.note, key)) d.note = snapUpInKey (d.note, key);
                    }
                }
                dragIdx = ed.updateNotes (p.getId(), dragIdx, data);
                select (dragIdx);
                if (! data.empty() && data.front().note != lastPreviewNote)
                {
                    lastPreviewNote = data.front().note;
                    ui.preview (ui.track().getId(), row().getId(), lastPreviewNote);
                }
                break;
            }
            case Drag::paint:
            {
                // Paint: a run of New-note-length notes along the drag, on the row first pressed.
                const auto len = juce::jmax<juce::int64> (1, ui.newNoteTicks);
                const auto t = floorToGrid (tickAt (pos.x), len);
                const auto start = orig.empty() ? 0 : orig.front().tick;
                for (auto k = lastPaintTick + len; k <= t && k < p.getLengthTicks(); k += len)
                {
                    if (k < start) continue;
                    auto d = orig.front();
                    d.tick = k;
                    auto made = ed.addNotes (p.getId(), { d });
                    lastPaintTick = k;
                    juce::ignoreUnused (made);
                }
                break;
            }
            case Drag::audition:
            case Drag::listen:
            case Drag::none: break;
        }
        panel.selectionEdited ({ panel.selection.begin(), panel.selection.end() });
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag == Drag::listen) stopListening();
        if (drag == Drag::audition) ui.state.getTransport().stopAudition();
        if ((drag == Drag::draw || drag == Drag::stretch) && ! dragIdx.empty())
        {
            // New note length remembers the last length drawn or stretched (Spec 13).
            auto notes = pattern().getNotes();
            if (juce::isPositiveAndBelow (dragIdx.front(), (int) notes.size()))
                ui.newNoteTicks = notes[(size_t) dragIdx.front()].getLengthTicks();
        }
        if (gestureOpen) { ui.state.getDocument().endGesture(); gestureOpen = false; }
        drag = Drag::none;
        box = {};
        panel.refresh();
    }

    void modifierKeysChanged (const juce::ModifierKeys& mods) override
    {
        updateCursor();
        juce::Component::modifierKeysChanged (mods);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        updateCursor (e.position, e.mods);

        // Chord tool: a ghost of the chord a click would draw, and its name in the toolbar.
        auto p = pattern();
        std::optional<StampedChord> next;
        if (ui.chordTool && ! isListenClick (e.mods) && p.isValid() && row().isValid() && noteArea().toFloat().contains (e.position) && hitAt (e.position).index < 0)
        {
            next = buildChord (pitchFor (noteAt (e.position.y)), ui.chord, SongKey::of (ui.song()));
            hoverTick = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, p.getLengthTicks() - 1), floorToGrid (tickAt (e.position.x), snapOf (e)));
        }
        const auto text = next.has_value() ? "Chord: " + next->readout() : juce::String();
        if (text != panel.chordReadout || next.has_value() != hoverChord.has_value() || next.has_value())
        {
            hoverChord = next;
            if (text != panel.chordReadout) { panel.chordReadout = text; panel.repaint(); }
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (! hoverChord.has_value()) return;
        hoverChord.reset();
        panel.chordReadout.clear();
        panel.repaint();
        repaint();
    }

    /** The ghost under a point, if any (top-most first). */
    const Ghost* ghostAt (juce::Point<float> pos) const
    {
        for (auto it = panel.ghosts.rbegin(); it != panel.ghosts.rend(); ++it)
            if (shown[(size_t) juce::jlimit (0, 127, it->note)] && rectOf ({ {}, it->tick, it->length, 0, it->note, false }).contains (pos))
                return &*it;
        return nullptr;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (isListenClick (e.mods)) return;   // two quick Alt+clicks only listen
        auto p = pattern();
        const auto hit = hitAt (e.position);
        if (p.isValid() && hit.index < 0)
        {
            // Double-clicking a ghost opens its own row (Spec 15).
            if (auto* gh = ghostAt (e.position))
            {
                if (gh->patternId.isEmpty())
                {
                    ui.say ("That is the singer's note (VPitch). Ctrl+Shift+T opens the Pitch tab to tune it.");
                }
                else
                {
                    auto gp = ui.song().findPattern (gh->patternId);
                    if (gp.isValid() && gp.getId() != p.getId())
                    {
                        ui.selectTrack (gp.getTrackId());
                        ui.setCurrentPattern (gp.getTrackId(), gp.getId());
                    }
                    ui.pianoRow = gh->rowId;
                    ui.say ("Opened the ghost's row.");
                }
                ui.state.changed();
            }
            return;
        }
        if (! p.isValid() || hit.index < 0) return;
        auto d = NoteData::from (p.getNotes()[(size_t) hit.index]);
        d.slide = ! d.slide;
        select (editor().updateNotes (p.getId(), { hit.index }, { d }));
        ui.say (d.slide ? "Slide on: this note glides into the next one." : "Slide off.");
        ui.state.changed();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float dy = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
        if (e.mods.isCommandDown())
        {
            // Ctrl + scroll zooms time around the mouse (as on the timeline, Spec 9).
            const auto at = (double) tickAt (e.position.x);
            pixelsPerTick = juce::jlimit (0.02, 4.0, pixelsPerTick * (dy > 0 ? 1.25 : 0.8));
            scrollTick = juce::jmax (0.0, at - (double) (e.position.x - (float) keysWidth) / pixelsPerTick);
        }
        else if (e.mods.isShiftDown())
        {
            const double centre = topNote - (double) noteArea().getHeight() / rowHeight * 0.5;
            rowHeight = juce::jlimit (6.0f, 28.0f, rowHeight * (dy > 0 ? 1.15f : 0.87f));
            topNote = centre + (double) noteArea().getHeight() / rowHeight * 0.5;
        }
        else if (std::abs (w.deltaX) > std::abs (w.deltaY))
        {
            scrollTick = juce::jmax (0.0, scrollTick - (double) w.deltaX * 600.0);
        }
        else
        {
            topNote += dy > 0 ? 3.0 : -3.0;
        }
        clampTop();
        updateCursor (e.position, e.mods);
        repaint();
    }

private:
    PianoRollPanel& panel;
    PatternUi& ui;
};

// ---- Inspector -----------------------------------------------------------------------------

class PianoRollPanel::Inspector final : public juce::Component
{
public:
    Inspector (PianoRollPanel& p, PatternUi& u) : panel (p), ui (u)
    {
        help (*this, "The selected note. Up / Down move it in the song key (or by semitones with Keep in key off); Shift moves an octave.");
        for (auto* b : { &upButton, &downButton, &slideButton, &deleteButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        upButton.setTooltip ("Selected notes up one step in the key (Up; Shift+Up for an octave)");
        downButton.setTooltip ("Selected notes down one step in the key (Down; Shift+Down for an octave)");
        slideButton.setTooltip ("Slide: the note glides into the next one (double-click a note does it too)");
        deleteButton.setTooltip ("Delete the selected notes (Delete)");
        upButton.onClick = [this] { panel.keyPressed (juce::KeyPress (juce::KeyPress::upKey)); };
        downButton.onClick = [this] { panel.keyPressed (juce::KeyPress (juce::KeyPress::downKey)); };
        deleteButton.onClick = [this] { panel.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); };
        slideButton.onClick = [this]
        {
            auto p = ui.pattern();
            std::vector<int> idx (panel.selection.begin(), panel.selection.end());
            if (! p.isValid() || idx.empty()) return;
            std::vector<NoteData> d;
            const bool on = ! NoteData::from (p.getNotes()[(size_t) idx.front()]).slide;
            for (int i : idx) { auto n = NoteData::from (p.getNotes()[(size_t) i]); n.slide = on; d.push_back (n); }
            panel.selectionEdited (SongEditor (ui.state.getDocument()).updateNotes (p.getId(), idx, d));
        };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::surface());
        g.setColour (Pal::outline());
        g.fillRect (getWidth() - 1, 0, 1, getHeight());
        auto p = ui.pattern();
        auto r = ui.row();
        int y = 10;
        auto line = [&] (const juce::String& label, const juce::String& value, bool strong = false, juce::Colour c = Pal::text())
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f));
            g.drawText (label, 12, y, 70, 18, juce::Justification::centredLeft);
            g.setColour (c);
            g.setFont (lkc::Fonts::body (12.5f, strong));
            g.drawText (value, 78, y, getWidth() - 88, 18, juce::Justification::centredLeft, true);
            y += 19;
        };
        line ("Pattern", p.isValid() ? p.getName() : juce::String ("-"), true);
        line ("Row", r.isValid() ? r.getName() : juce::String ("-"), true);
        y += 8;
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (11.0f, true));
        std::vector<int> idx (panel.selection.begin(), panel.selection.end());
        g.drawText (idx.size() > 1 ? juce::String (idx.size()) + " notes selected" : juce::String ("Selected note"), 12, y, getWidth() - 20, 18, juce::Justification::centredLeft);
        y += 20;
        if (idx.empty() || ! p.isValid() || idx.front() >= (int) p.getNotes().size())
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.5f));
            g.drawFittedText ("Click a note, or Ctrl-drag to select several.", 12, y, getWidth() - 24, 34, juce::Justification::topLeft, 2);
            return;
        }
        auto n = NoteData::from (p.getNotes()[(size_t) idx.front()]);
        const auto key = SongKey::of (ui.song());
        line ("Note", noteName (n.note) + (inKey (n.note, key) ? juce::String() : juce::String ("  (out of key)")), true,
              inKey (n.note, key) ? Pal::text() : Pal::tangerine());
        line ("Start", barsBeatsStep (n.tick));
        line ("Length", lengthText (n.length));
        line ("Velocity", juce::String (n.velocity));
        line ("Slide", n.slide ? "on" : "off");
        if (n.rollTicks > 0)
            line ("Roll", rollLabel (n.rollTicks) + " x" + juce::String (rollHits (n.length, n.rollTicks))
                              + (n.rollVelocity < 0 ? ", fade out" : n.rollVelocity > 0 ? ", fade in" : "")
                              + (n.rollPitch != 0 ? ", " + juce::String (n.rollPitch > 0 ? "+" : "") + juce::String (n.rollPitch) + " st" : juce::String()));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 10);
        r = r.removeFromBottom (62);
        auto row1 = r.removeFromTop (28);
        upButton.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 3));
        row1.removeFromLeft (6);
        downButton.setBounds (row1);
        r.removeFromTop (6);
        auto row2 = r.removeFromTop (28);
        slideButton.setBounds (row2.removeFromLeft (row2.getWidth() / 2 - 3));
        row2.removeFromLeft (6);
        deleteButton.setBounds (row2);
    }

private:
    PianoRollPanel& panel;
    PatternUi& ui;
    ChipButton upButton { "Up in key" }, downButton { "Down in key" }, slideButton { "Slide" }, deleteButton { "Delete" };
};

// ---- Panel -------------------------------------------------------------------------------------

PianoRollPanel::PianoRollPanel (PatternUi& u)
    : ui (u), canvas (std::make_unique<Canvas> (*this, u)), inspector (std::make_unique<Inspector> (*this, u))
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (*canvas);
    addAndMakeVisible (*inspector);

    const Tool tools[] { Tool::draw, Tool::paint, Tool::slice, Tool::slip, Tool::mute, Tool::erase, Tool::select, Tool::playback };
    for (int i = 0; i < 8; ++i)
    {
        auto* b = toolButtons.add (new ChipButton ({}));
        b->setIcon (Icons::tool (i));
        b->setWantsKeyboardFocus (false);
        const auto t = tools[i];
        help (*b, nameOf (t) + " (" + juce::String::charToString ((juce::juce_wchar) keyFor (t)) + "). " + helpFor (t));
        b->setTooltip (nameOf (t) + " tool (" + juce::String::charToString ((juce::juce_wchar) keyFor (t)) + ")");
        b->onClick = [this, t] { setChordTool (false); ui.state.tools.setCurrent (t); ui.state.changed(); };
        addAndMakeVisible (b);
    }

    help (snapButton, "Snap for drawing and moving notes. Press Alt while dragging to move without snap.");
    help (lengthButton, "Length of a newly drawn note. It follows the last length you drew or stretched.");
    help (keyLabel, "The song key, set in the transport bar. Rows in the key are lighter.");
    help (keepButton, "Keep in key: notes drawn or moved onto out-of-key rows go to the next in-key note, and Up / Down move by scale steps.");
    help (octUp, "Move the selection up an octave. Shift+Up");
    help (octDown, "Move the selection down an octave. Shift+Down");
    help (rowButton, "The note row being edited. Pick another of this track's note rows.");
    help (hearButton, "Hear notes as you draw or move them.");

    // Hover tips: short names and keys (the help strip has the long version).
    snapButton.setTooltip ("Snap for drawing and moving notes (press Alt while dragging to move without it)");
    lengthButton.setTooltip ("Length of the next note you draw (follows the last one you drew or stretched)");
    keyLabel.setTooltip ("The song key, set in the transport bar. Rows in the key are lighter");
    keepButton.setTooltip ("Keep in key: notes snap to the song key, and Up / Down move by scale steps");
    octUp.setTooltip ("Selected notes up an octave (Shift+Up)");
    octDown.setTooltip ("Selected notes down an octave (Shift+Down)");
    rowButton.setTooltip ("The note row being edited: click to pick another");
    hearButton.setTooltip ("Hear notes as you draw or move them");
    chordButton.setTooltip ("Chord tool (C): click a row to draw a chord in the song key with that row as its root");
    sizeButton.setTooltip ("Triad (3 notes) or 7th chord (4 notes)");
    inversionButton.setTooltip ("Chord inversion (I cycles it)");
    qualityButton.setTooltip ("Chord quality: Auto follows the key; pick one for a borrowed chord");
    ghostsButton.setTooltip ("Ghost notes: show other rows' notes faintly behind this one");
    foldButton.setTooltip ("Fold: show only the rows in the key, or only rows with notes");

    snapButton.onClick = [this] { showSnapMenu(); };
    lengthButton.onClick = [this] { showLengthMenu(); };
    rowButton.onClick = [this] { showRowMenu(); };
    keepButton.onClick = [this] { ui.keepInKey = ! ui.keepInKey; ui.say (ui.keepInKey ? "Keep in key on." : "Keep in key off: notes go exactly where you put them."); ui.state.changed(); };
    hearButton.onClick = [this] { ui.audition = ! ui.audition; ui.state.changed(); };
    octUp.onClick = [this] { keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0)); };
    octDown.onClick = [this] { keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0)); };
    keyLabel.setEnabled (false);

    // Spec 15: chord stamp, ghosts, fold.
    help (chordButton, "Chord tool (C): click a row to draw a chord with that row as its root, built from the song key. Drag right for its length.");
    help (sizeButton, "Triad (3) or 7th chord (7).");
    help (inversionButton, "Inversion (I cycles it). Inversions move the lowest notes up an octave, so the chord rises from the row you click.");
    help (qualityButton, "Auto builds whatever the key gives on the clicked root. Pick a fixed quality for a borrowed chord.");
    help (ghostsButton, "Ghost notes: other notes drawn faintly behind this row, to write against. Double-click a ghost to open its row.");
    help (foldButton, "Fold: show only the rows in the key, or only rows that hold notes.");
    chordButton.onClick = [this] { setChordTool (! ui.chordTool); };
    sizeButton.onClick = [this]
    {
        ui.chord.setSize (ui.chord.size == 3 ? 4 : 3);
        ui.say (ui.chord.size == 4 ? "7th chords (4 notes)." : "Triads (3 notes).");
        ui.state.changed();
    };
    inversionButton.onClick = [this] { ui.chord.cycleInversion(); ui.say ("Chord: " + inversionName (ui.chord.inversion) + "."); ui.state.changed(); };
    qualityButton.onClick = [this] { showQualityMenu(); };
    ghostsButton.onClick = [this] { showGhostsMenu(); };
    foldButton.onClick = [this] { showFoldMenu(); };

    for (auto* b : { &snapButton, &lengthButton, &keyLabel, &keepButton, &octUp, &octDown, &rowButton, &hearButton,
                     &chordButton, &sizeButton, &inversionButton, &qualityButton, &ghostsButton, &foldButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    refresh();
}

PianoRollPanel::~PianoRollPanel() = default;

void PianoRollPanel::refresh()
{
    auto p = ui.pattern();
    auto r = ui.row();
    // Indices go stale after undo or edits elsewhere.
    const int count = p.isValid() ? (int) p.getNotes().size() : 0;
    for (auto it = selection.begin(); it != selection.end();)
    {
        if (*it >= count || p.getNotes()[(size_t) *it].getRow() != r.getId()) it = selection.erase (it);
        else ++it;
    }
    const auto active = ui.state.tools.getActive();
    const Tool tools[] { Tool::draw, Tool::paint, Tool::slice, Tool::slip, Tool::mute, Tool::erase, Tool::select, Tool::playback };
    for (int i = 0; i < toolButtons.size(); ++i)
        toolButtons[i]->setToggleState (! ui.chordTool && (tools[i] == active || (active == Tool::smart && tools[i] == Tool::draw)), juce::dontSendNotification);

    // Spec 15 controls.
    chordButton.setToggleState (ui.chordTool, juce::dontSendNotification);
    chordButton.setButtonText ("Chord");
    sizeButton.setButtonText (ui.chord.size == 4 ? "7th" : "Triad");
    const juce::String invNames[] { "Root", "1st inv", "2nd inv", "3rd inv" };
    inversionButton.setButtonText (invNames[juce::jlimit (0, 3, ui.chord.inversion)]);
    const auto q = ui.chord.quality();
    qualityButton.setButtonText (juce::String (q.has_value() ? menuNameOf (*q) : "Auto") + arrow);
    const char* ghostNames[] { "Off", "This pattern", "Chosen rows", "Vocal" };
    ghostsButton.setButtonText (juce::String ("Ghosts: ") + ghostNames[(int) ui.ghosts] + arrow);
    const char* foldNames[] { "Off", "Scale", "Used" };
    foldButton.setButtonText (juce::String ("Fold: ") + foldNames[(int) ui.fold] + arrow);
    foldButton.setToggleState (ui.fold != Fold::off, juce::dontSendNotification);
    foldButton.setFilledWhenOn (false);
    gatherGhosts();

    juce::String snap = "1/16", len = "1/4";
    for (auto& c : snapChoices()) if (c.ticks == ui.snapTicks) snap = c.label;
    len = lengthText (ui.newNoteTicks);
    for (auto& c : lengthChoices()) if (c.ticks == ui.newNoteTicks) len = c.label;
    snapButton.setButtonText ("Snap " + snap + arrow);
    lengthButton.setButtonText ("New note " + len + arrow);
    keyLabel.setButtonText ("Key: " + SongKey::of (ui.song()).name());
    keepButton.setButtonText (ui.keepInKey ? "Keep in key: on" : "Keep in key: off");
    keepButton.setToggleState (ui.keepInKey, juce::dontSendNotification);
    hearButton.setToggleState (ui.audition, juce::dontSendNotification);
    hearButton.setFilledWhenOn (false);
    rowButton.setButtonText ("Row: " + (r.isValid() ? r.getName() : juce::String ("none")) + arrow);

    resized();
    repaint();
    canvas->updateCursor();
    canvas->repaint();
    inspector->repaint();
}

void PianoRollPanel::frameNotes() { framedFor.clear(); refresh(); }

void PianoRollPanel::playheadMoved()
{
    if (! isShowing()) return;
    const auto p = ui.pattern();
    // Stopped, the playhead stays in view where it rests; playing, it shows only while the pattern sounds.
    const auto now = ui.state.getTransport().isPlaying() ? patterns::RestingPlayhead { ui.playTickIn (p), true }
                                                         : patterns::restingPlayhead (ui.song(), p, ui.state.playheadTick());
    if (now.tick == canvas->playTick && now.onClip == ! canvas->playFaint) return;
    canvas->playTick = now.tick;
    canvas->playFaint = ! now.onClip;
    canvas->repaint();
}

void PianoRollPanel::selectionEdited (std::vector<int> idx)
{
    selection = { idx.begin(), idx.end() };
    canvas->repaint();
    inspector->repaint();
}

void PianoRollPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    g.setColour (Pal::outline());
    g.fillRect (0, toolbarHeight - 1, getWidth(), 1);
    if (! toolButtons.isEmpty())
        g.fillRect (toolButtons.getLast()->getRight() + 8, 9, 1, 40 - 18);
    // The chord readout (Spec 15), right of the second row.
    const auto readout = chordReadout.isNotEmpty() ? chordReadout
                       : ui.chordTool ? juce::String ("Chord: hover a row to see its chord") : juce::String();
    if (readout.isNotEmpty())
    {
        g.setColour (chordReadout.isNotEmpty() ? Pal::yellow() : Pal::muted());
        g.setFont (lkc::Fonts::body (12.5f, true));
        const int left = foldButton.getRight() + 16;
        g.drawText (readout, left, 40, getWidth() - left - 12, toolbarHeight - 40 - 2, juce::Justification::centredRight, true);
    }
}

void PianoRollPanel::resized()
{
    auto r = getLocalBounds();
    auto bars = r.removeFromTop (toolbarHeight);
    auto bar = bars.removeFromTop (40).reduced (10, 0);
    for (auto* b : toolButtons)
    {
        b->setBounds (bar.removeFromLeft (30).withSizeKeepingCentre (30, 26));
        bar.removeFromLeft (3);
    }
    bar.removeFromLeft (14);
    auto place = [&] (juce::Component& c, int w, int gap = 6)
    {
        c.setBounds (bar.removeFromLeft (w).withSizeKeepingCentre (w, 26));
        bar.removeFromLeft (gap);
    };
    place (rowButton, rowButton.idealWidth(), 14);
    place (snapButton, snapButton.idealWidth());
    place (lengthButton, lengthButton.idealWidth(), 14);
    place (keyLabel, keyLabel.idealWidth());
    place (keepButton, keepButton.idealWidth(), 14);
    place (octUp, octUp.idealWidth());
    place (octDown, octDown.idealWidth());
    place (hearButton, hearButton.idealWidth());

    bar = bars.reduced (10, 0).withTrimmedBottom (4);
    place (chordButton, chordButton.idealWidth(), 4);
    place (sizeButton, juce::jmax (52, sizeButton.idealWidth()), 4);
    place (inversionButton, juce::jmax (62, inversionButton.idealWidth()), 4);
    place (qualityButton, juce::jmax (62, qualityButton.idealWidth()), 18);
    place (ghostsButton, ghostsButton.idealWidth());
    place (foldButton, foldButton.idealWidth());
    inspector->setBounds (r.removeFromLeft (inspectorWidth));
    canvas->setBounds (r);
    // Opening another pattern or row frames its notes (Spec 13).
    auto p = ui.pattern();
    auto rw = ui.row();
    const auto framedKey = p.getId() + "/" + rw.getId();
    if (framedKey != framedFor && canvas->getWidth() > 0 && p.isValid() && rw.isValid())
    {
        framedFor = framedKey;
        selection.clear();
        canvas->fit();
    }
}

void PianoRollPanel::showSnapMenu()
{
    juce::PopupMenu m;
    const auto& c = snapChoices();
    for (size_t i = 0; i < c.size(); ++i) m.addItem ((int) i + 1, c[i].label, true, c[i].ticks == ui.snapTicks);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (snapButton),
                     [this] (int r) { if (r > 0) { ui.snapTicks = snapChoices()[(size_t) r - 1].ticks; refresh(); } });
}

void PianoRollPanel::showLengthMenu()
{
    juce::PopupMenu m;
    const auto& c = lengthChoices();
    for (size_t i = 0; i < c.size(); ++i) m.addItem ((int) i + 1, c[i].label, true, c[i].ticks == ui.newNoteTicks);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (lengthButton),
                     [this] (int r) { if (r > 0) { ui.newNoteTicks = lengthChoices()[(size_t) r - 1].ticks; refresh(); } });
}

void PianoRollPanel::showRowMenu()
{
    auto t = ui.track();
    juce::PopupMenu m;
    std::vector<juce::String> ids;
    for (auto& r : t.getRows())
    {
        if (r.getKind() != RowKind::note) continue;
        ids.push_back (r.getId());
        m.addItem ((int) ids.size(), r.getName(), true, r.getId() == ui.row().getId());
    }
    if (ids.empty()) m.addItem (-1, "No note rows on " + t.getName(), false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (rowButton),
                     [this, ids] (int r) { if (r > 0) { ui.pianoRow = ids[(size_t) r - 1]; ui.state.changed(); } });
}

void PianoRollPanel::showChordHoverForScene (int note, juce::int64 tick)
{
    canvas->hoverChord = buildChord (note, ui.chord, SongKey::of (ui.song()));
    canvas->hoverTick = tick;
    chordReadout = "Chord: " + canvas->hoverChord->readout();
    repaint();
    canvas->repaint();
}

void PianoRollPanel::setChordTool (bool on)
{
    if (ui.chordTool == on) return;
    ui.chordTool = on;
    if (on)
    {
        if (ui.state.tools.getActive() != Tool::draw && ui.state.tools.getActive() != Tool::smart) ui.state.tools.setCurrent (Tool::draw);
        ui.say ("Chord tool: click a row to draw a chord on that root. 3 / 7 triad or 7th, I inversion.");
    }
    else
    {
        chordReadout.clear();
        canvas->hoverChord.reset();
    }
    ui.state.changed();
}

void PianoRollPanel::showQualityMenu()
{
    juce::PopupMenu m;
    const auto current = ui.chord.quality();
    m.addItem (1, "Auto (from the key)", true, ! current.has_value());
    m.addSeparator();
    const auto& list = fixedQualities (ui.chord.size);
    for (size_t i = 0; i < list.size(); ++i)
        m.addItem ((int) i + 2, menuNameOf (list[i]), true, current == list[i]);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (qualityButton), [this] (int r)
    {
        if (r <= 0) return;
        const auto& l = fixedQualities (ui.chord.size);
        ui.chord.setQuality (r == 1 ? std::nullopt : std::optional<Quality> (l[(size_t) r - 2]));
        ui.state.changed();
    });
}

void PianoRollPanel::showGhostsMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Off", true, ui.ghosts == PatternUi::Ghosts::off);
    m.addItem (2, "This pattern", true, ui.ghosts == PatternUi::Ghosts::thisPattern);
    m.addItem (3, "Choose rows...", true, ui.ghosts == PatternUi::Ghosts::chosen);
    m.addItem (4, "Vocal (the notes VPitch found in the vocal)", true, ui.ghosts == PatternUi::Ghosts::vocal);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (ghostsButton), [this] (int r)
    {
        if (r <= 0) return;
        ui.ghosts = (PatternUi::Ghosts) (r - 1);
        if (ui.ghosts == PatternUi::Ghosts::vocal && ghosts.empty())
            ui.say ("Vocal ghosts show once a vocal comp plays under a clip of this pattern and VPitch has analysed it.");
        ui.state.changed();
        if (r == 3) showChooseRowsMenu();
    });
}

void PianoRollPanel::showChooseRowsMenu()
{
    auto p = ui.pattern();
    auto rw = ui.row();
    if (! p.isValid() || ! rw.isValid()) return;
    const auto song = ui.song();
    const auto self = RowRef { p.getId(), rw.getId() }.key();
    auto& chosen = ui.chosenGhostRows[self];
    std::vector<RowRef> refs;
    juce::PopupMenu m;
    m.addSectionHeader ("Ghost rows for " + rw.getName());
    for (auto& ref : allNoteRows (song))
    {
        if (ref.key() == self) continue;
        auto gp = song.findPattern (ref.patternId);
        juce::String rowName = ref.rowId;
        for (auto& r : song.findTrack (gp.getTrackId()).getRows()) if (r.getId() == ref.rowId) rowName = r.getName();
        refs.push_back (ref);
        m.addItem ((int) refs.size(), gp.getName() + ": " + rowName, true, chosen.count (ref.key()) > 0);
    }
    if (refs.empty()) m.addItem (-1, "No other note rows yet", false);
    // The menu reopens after each tick, so several rows can be picked in a row.
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (ghostsButton), [this, refs, self] (int r)
    {
        if (r <= 0) return;
        auto& set = ui.chosenGhostRows[self];
        const auto k = refs[(size_t) r - 1].key();
        if (set.count (k) > 0) set.erase (k); else set.insert (k);
        ui.ghosts = PatternUi::Ghosts::chosen;
        ui.state.changed();
        showChooseRowsMenu();
    });
}

void PianoRollPanel::showFoldMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Off: every row", true, ui.fold == Fold::off);
    m.addItem (2, "Scale: only rows in the key", true, ui.fold == Fold::scale);
    m.addItem (3, "Used: only rows with notes", true, ui.fold == Fold::used);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (foldButton), [this] (int r)
    {
        if (r <= 0) return;
        ui.fold = (Fold) (r - 1);
        ui.state.changed();
    });
}

namespace
{
/** Vocal ghosts (Spec 15): the notes VPitch found in every vocal comp that plays under the
    edited pattern's clip (the selected clip of it, else its first on the timeline), as heard
    (after tuning), in the pattern's ticks. Only the clip's first pass through the pattern. */
std::vector<Ghost> vocalGhosts (const PatternUi& ui, const Pattern& p)
{
    std::vector<Ghost> out;
    if (ui.analyses == nullptr || ! p.isValid()) return out;
    const auto song = ui.song();
    const auto map = song.getTempoMap();
    Clip best;
    juce::int64 bestStart = std::numeric_limits<juce::int64>::max();
    for (auto& lane : song.findTrack (p.getTrackId()).getLanes())
        for (auto& c : lane.getClips())
        {
            if (c.getSource() != p.getId()) continue;
            const auto st = c.getStartSamples (map);
            const bool sel = ui.state.selectedClips.count (c.getId()) > 0;
            if (sel || st < bestStart) { best = c; bestStart = sel ? std::numeric_limits<juce::int64>::min() : st; }
        }
    if (! best.isValid()) return out;
    const auto clipTick = map.samplesToTicks (best.getStartSamples (map));
    const auto span = juce::jmin (best.getLength(), p.getLengthTicks() - best.getOffset());
    if (span <= 0) return out;
    const auto from = map.ticksToSamples (clipTick), to = map.ticksToSamples (clipTick + span);
    const auto folder = ui.analyses->getSongFolder();
    if (folder == juce::File()) return out;

    for (auto& t : song.getTracks())
    {
        if (t.getType() != TrackType::vocal) continue;
        for (auto& seg : t.getComp())
        {
            const auto segFrom = juce::jmax (from, seg.start), segTo = juce::jmin (to, seg.end());
            if (segTo <= segFrom) continue;
            Take tk (song.findById (seg.take));
            if (! tk.isValid()) continue;
            for (auto& c : tk.getClips())
            {
                if (c.getKind() != ClipKind::audio || c.isMuted()) continue;
                auto af = song.findAudioFile (c.getSource());
                if (! af.isValid() || af.isMissing()) continue;
                const auto edits = pitch::PitchEdits::fromVar (c.getPitch());
                auto analysis = ui.analyses->get (folder.getChildFile (af.getFile()), af.getHash(), edits.range, true, false);
                if (analysis == nullptr) continue;
                const auto cStart = c.getStartSamples (map);
                const auto lo = juce::jmax (segFrom, cStart), hi = juce::jmin (segTo, cStart + c.getLength());
                if (hi <= lo) continue;
                for (auto& n : pitch::notesFor (analysis->curve, analysis->notes, edits))
                {
                    const auto s0 = juce::jmax (lo, cStart + n.start - c.getOffset());
                    const auto s1 = juce::jmin (hi, cStart + n.end() - c.getOffset());
                    if (s1 <= s0) continue;
                    const auto t0 = map.samplesToTicks (s0), t1 = map.samplesToTicks (s1);
                    Ghost g;
                    g.tick = t0 - clipTick + best.getOffset();
                    g.length = juce::jmax<juce::int64> (1, t1 - t0);
                    g.note = juce::jlimit (0, 127, (int) std::lround (n.tunedCentre()));
                    g.colour = tk.getColour();
                    if (g.tick >= 0 && g.tick < p.getLengthTicks()) out.push_back (g);
                }
            }
        }
    }
    return out;
}
} // namespace

void PianoRollPanel::gatherGhosts()
{
    ghosts.clear();
    auto p = ui.pattern();
    auto rw = ui.row();
    if (p.isValid() && rw.isValid())
    {
        const auto song = ui.song();
        switch (ui.ghosts)
        {
            case PatternUi::Ghosts::thisPattern: ghosts = rowGhosts (song, otherNoteRows (song, p, rw.getId()), p.getLengthTicks()); break;
            case PatternUi::Ghosts::chosen:
            {
                std::vector<RowRef> refs;
                for (auto& k : ui.chosenGhostRows[RowRef { p.getId(), rw.getId() }.key()]) refs.push_back (RowRef::fromKey (k));
                ghosts = rowGhosts (song, refs, p.getLengthTicks());
                break;
            }
            case PatternUi::Ghosts::vocal: ghosts = vocalGhosts (ui, p); break;
            case PatternUi::Ghosts::off: break;
        }
    }
    std::vector<int> used, ghostNotes;
    if (p.isValid() && rw.isValid())
        for (auto& rn : rowNotes (p, rw.getId())) if (rn.data.note >= 0) used.push_back (rn.data.note);
    for (auto& g : ghosts) ghostNotes.push_back (g.note);
    canvas->setRows (foldedRows (ui.fold, SongKey::of (ui.song()), used, ghostNotes));
}

bool PianoRollPanel::keyPressed (const juce::KeyPress& key)
{
    auto p = ui.pattern();
    auto r = ui.row();
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    if (code == juce::KeyPress::F11Key && ! mods.isAnyModifierKeyDown()) { if (onToggleMaximise) onToggleMaximise(); return true; }
    if (! p.isValid() || ! r.isValid()) return false;
    SongEditor ed (ui.state.getDocument());
    std::vector<int> sel (selection.begin(), selection.end());
    const auto key0 = SongKey::of (ui.song());

    if (mods.isCommandDown() && ! mods.isShiftDown() && (code == 'A' || code == 'a'))
    {
        selection.clear();
        for (auto& rn : rowNotes (p, r.getId())) selection.insert (rn.index);
        refresh();
        return true;
    }
    if (mods.isCommandDown() && ! mods.isShiftDown() && (code == 'D' || code == 'd'))
    {
        selectionEdited (duplicateAfter (ed, p, sel));
        return true;
    }
    if (mods.isCommandDown() || mods.isAltDown()) return false;   // Ctrl+Z and friends go to the window

    // Spec 15: C picks the Chord tool, 3 and 7 switch its size, I cycles the inversion. Number
    // pad 3 and 7 stay record and metronome (different key codes).
    if (! mods.isShiftDown())
    {
        if (code == 'C' || code == 'c') { setChordTool (! ui.chordTool); return true; }
        if (code == '3' || code == '7')
        {
            ui.chord.setSize (code == '7' ? 4 : 3);
            ui.say (ui.chord.size == 4 ? "7th chords (4 notes)." : "Triads (3 notes).");
            ui.state.changed();
            return true;
        }
        if (code == 'I' || code == 'i')
        {
            ui.chord.cycleInversion();
            ui.say ("Chord: " + inversionName (ui.chord.inversion) + ".");
            ui.state.changed();
            return true;
        }
        // Another tool letter leaves the Chord tool; the window then picks that tool.
        if (ui.chordTool && toolForKey (code).has_value()) setChordTool (false);
    }

    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        if (sel.empty()) return true;
        ed.removeNotes (p.getId(), sel);
        selection.clear();
        refresh();
        return true;
    }
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        if (sel.empty()) return true;
        const int dir = code == juce::KeyPress::upKey ? 1 : -1;
        auto moved = mods.isShiftDown() ? shiftOctave (ed, p, sel, dir) : transpose (ed, p, sel, dir, ui.keepInKey, key0);
        selectionEdited (moved);
        if (! moved.empty())
            ui.preview (ui.track().getId(), r.getId(), NoteData::from (ui.pattern().getNotes()[(size_t) moved.front()]).note);
        return true;
    }
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        selectionEdited (nudge (ed, p, sel, (code == juce::KeyPress::rightKey ? 1 : -1) * ui.snapTicks));
        return true;
    }
    if (code == 'Q' || code == 'q')
    {
        auto q = quantize (ed, p, r.getId(), sel, ui.snapTicks);
        if (! sel.empty()) selectionEdited (q);
        ui.say (sel.empty() ? "Quantized the whole row to the snap." : "Quantized the selection to the snap.");
        ui.state.changed();
        return true;
    }
    if (code == juce::KeyPress::escapeKey) { selection.clear(); refresh(); return true; }
    return false;
}
} // namespace campus
