// LKA Campus step grid. AGPLv3.
#include "StepGridPanel.h"
#include "NameBox.h"
#include "StarterKit.h"
#include "NameTags.h"

namespace campus
{
using namespace patterns;

namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }
const juce::String arrow (juce::CharPointer_UTF8 (" \xe2\x96\xbe"));

bool isKit (const Track& t) { return t.getType() == TrackType::instrument && t.getInstrument().getType() == InsertType::talentShow; }

/** The channel a row plays through: its own bus (format 9), else the kit's strip. */
Track channelOf (const Song& song, const Track& kit, const Row& row)
{
    auto bus = song.findTrack (row.getOutput());
    return SongEditor::canTakeRowOutput (bus) ? bus : kit;
}

/** "Give every sound its own mixer channel" on a kit, with a line in the status bar. */
void splitKit (PatternUi& ui, const Track& kit)
{
    const int made = SongEditor (ui.state.getDocument()).splitKitToChannels (kit.getId());
    ui.say (made == 0 ? juce::String ("Every sound in " + kit.getName() + " already has its own mixer channel.")
                      : juce::String (made) + " mixer channel" + (made == 1 ? "" : "s") + " made, one per sound in " + kit.getName()
                            + ". Open the mixer (F9) to mix them. Ctrl+Z undoes it.");
    ui.state.changed();
}

/** The kit menu shared by the grid's "Mixer channels" button and each row's channel chip. */
void addKitItems (juce::PopupMenu& m, PatternUi& ui, const Track& kit)
{
    bool anyRouted = false, anyLeft = false;
    for (auto& r : kit.getRows())
    {
        const bool routed = channelOf (ui.song(), kit, r) != kit;
        anyRouted = anyRouted || routed;
        anyLeft = anyLeft || (! routed && r.getTarget().isNotEmpty());
    }
    m.addItem ("Give every sound its own mixer channel", anyLeft, false, [&ui, kit] { splitKit (ui, kit); });
    m.addItem ("Send every sound back to " + kit.getName() + "'s channel", anyRouted, false, [&ui, kit]
    {
        SongEditor (ui.state.getDocument()).clearRowOutputs (kit.getId());
        ui.say ("Every sound plays through " + kit.getName() + "'s own channel again. Its old channels stay in the mixer.");
        ui.state.changed();
    });
}
} // namespace

// ---- DragValueChip -----------------------------------------------------------------------------

DragValueChip::DragValueChip (juce::String l, double minimum, double maximum, double resetTo)
    : label (std::move (l)), lo (minimum), hi (maximum), reset (resetTo), value (resetTo)
{
    setWantsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

int DragValueChip::idealWidth() const
{
    return juce::GlyphArrangement::getStringWidthInt (lkc::Fonts::body (13.0f, true), label + " 100 %") + 22;
}

void DragValueChip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Pal::raised());
    g.fillRoundedRectangle (r, 7.0f);
    // fill bar shows the amount
    const float f = (float) ((value - lo) / juce::jmax (1.0e-9, hi - lo));
    g.setColour (Pal::yellow().withAlpha (0.18f));
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * f), 7.0f);
    g.setColour (Pal::outline());
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (13.0f, true));
    g.drawText (label + " " + juce::String (juce::roundToInt (value)) + " %", getLocalBounds(), juce::Justification::centred);
}

void DragValueChip::mouseDown (const juce::MouseEvent&) { dragStart = value; }

void DragValueChip::mouseDrag (const juce::MouseEvent& e)
{
    const double v = juce::jlimit (lo, hi, dragStart + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * (hi - lo) / 200.0);
    if (! juce::approximatelyEqual (v, value)) { value = v; repaint(); if (onChange) onChange (value, false); }
}

void DragValueChip::mouseUp (const juce::MouseEvent& e) { if (e.mouseWasDraggedSinceMouseDown() && onChange) onChange (value, true); }
void DragValueChip::mouseDoubleClick (const juce::MouseEvent&) { value = reset; repaint(); if (onChange) onChange (value, true); }

void DragValueChip::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    value = juce::jlimit (lo, hi, value + (w.deltaY > 0 ? 1.0 : -1.0) * (hi - lo) / 50.0);
    repaint();
    if (onChange) onChange (value, true);
}

// ---- Body: the rows ----------------------------------------------------------------------------

class StepGridPanel::Body final : public juce::Component, public juce::DragAndDropTarget, public juce::TooltipClient
{
public:
    explicit Body (PatternUi& u) : ui (u)
    {
        setWantsKeyboardFocus (false);
        help (*this, "Left-click turns a step on, right-click off; drag along a row to paint. Scroll over a step for velocity. "
                     "Alt+click rolls a step (Alt+scroll changes the roll, R cycles it). "
                     "Click a row name to hear it; double-click a note row for the piano roll.");
    }

    struct Line
    {
        enum Kind { trackHeader, rowLine, addRow, noPattern } kind;
        Track track;
        Pattern pattern;
        Row row;
        bool dim = false;   // another track's pattern
        int y = 0, h = 0;
    };
    std::vector<Line> lines;
    static constexpr int nameWidth = 240, outWidth = 60, rowHeight = 26, noteStrip = 14, headerLine = 24, minCell = 15, gap = 3;

    // Keyboard cursor: a line index and a step (-1 = on the row name).
    int cursorLine = -1, cursorStep = 0;
    int dropLine = -1;           // a sound being dragged over this line
    bool dropOnAdd = false;
    juce::int64 playTick = -1;   // of the selected track's pattern

    void rebuild (int viewWidth)
    {
        lines.clear();
        int y = 4;
        auto add = [&] (Line l, int h) { l.y = y; l.h = h; y += h; lines.push_back (l); };
        auto top = ui.track();
        auto addTrack = [&] (const Track& t, bool dim)
        {
            auto p = ui.patternFor (t);
            if (dim || ui.showOtherTracks) add ({ Line::trackHeader, t, p, {}, dim }, headerLine);
            if (! p.isValid()) { add ({ Line::noPattern, t, p, {}, dim }, rowHeight); return; }
            for (auto& r : t.getRows())
                add ({ Line::rowLine, t, p, r, dim }, rowHeight + (r.getKind() == RowKind::note ? noteStrip : 0) + 4);
            if (! dim) add ({ Line::addRow, t, p, {}, false }, rowHeight + 6);
        };
        if (top.isValid())
        {
            addTrack (top, false);
            if (ui.showOtherTracks)
                for (auto& t : ui.instrumentTracks())
                    if (t.getId() != top.getId()) { y += 6; addTrack (t, true); }
        }
        int steps = 16;
        for (auto& l : lines) if (l.pattern.isValid()) steps = juce::jmax (steps, stepCount (l.pattern));
        const int w = juce::jmax (viewWidth, nameWidth + 20 + steps * (minCell + gap) + steps / 4 * 4);
        if (cursorLine >= (int) lines.size()) cursorLine = -1;
        setSize (w, y + 8);
        repaint();
    }

    int stepsOf (const Line& l) const { return l.pattern.isValid() ? stepCount (l.pattern) : 16; }

    /** Every pattern in the grid shares one column width: the widest pattern fills the width. */
    float cellWidth() const
    {
        int steps = 16;
        for (auto& l : lines) if (l.pattern.isValid()) steps = juce::jmax (steps, stepCount (l.pattern));
        const float avail = (float) (getWidth() - nameWidth - 18) - (float) (steps / 4) * 4.0f;
        return juce::jmax ((float) minCell, avail / (float) steps - gap);
    }

    juce::Rectangle<float> cellRect (const Line& l, int step) const
    {
        const float w = cellWidth();
        const float x = (float) nameWidth + 8.0f + (float) step * (w + gap) + (float) (step / 4) * 4.0f;
        return { x, (float) l.y + 2.0f, w, (float) rowHeight - 4.0f };
    }

    juce::Rectangle<float> noteRect (const Line& l, int step) const
    {
        auto c = cellRect (l, step);
        return { c.getX(), c.getBottom() + 1.0f, c.getWidth(), (float) noteStrip };
    }

    juce::Rectangle<int> muteRect (const Line& l) const { return { 10, l.y + 3, 22, rowHeight - 6 }; }
    juce::Rectangle<int> soloRect (const Line& l) const { return { 35, l.y + 3, 22, rowHeight - 6 }; }
    juce::Rectangle<int> nameRect (const Line& l) const { return { 62, l.y, nameWidth - 66 - (hasOutChip (l) ? outWidth + 4 : 0), rowHeight }; }
    /** The row's mixer channel chip (Talent Show kits only): where this sound plays. */
    juce::Rectangle<int> outRect (const Line& l) const { return { nameWidth - 4 - outWidth, l.y + 3, outWidth, rowHeight - 6 }; }
    static bool hasOutChip (const Line& l) { return l.kind == Line::rowLine && isKit (l.track); }

    int lineAt (int y) const
    {
        for (int i = 0; i < (int) lines.size(); ++i)
            if (y >= lines[(size_t) i].y && y < lines[(size_t) i].y + lines[(size_t) i].h) return i;
        return -1;
    }

    int stepAt (const Line& l, float x, bool noteStripToo, float y) const
    {
        for (int s = 0; s < stepsOf (l); ++s)
        {
            auto c = cellRect (l, s);
            if (x >= c.getX() - gap * 0.5f && x < c.getRight() + gap * 0.5f + (s % 4 == 3 ? 4.0f : 0.0f))
                return (y <= c.getBottom() + 1.0f || noteStripToo) ? s : -1;
        }
        return -1;
    }

    juce::Colour colourOf (const Line& l) const
    {
        if (l.row.isValid() && l.row.getColour().isNotEmpty()) return colourFromHex (l.row.getColour());
        return colourFromHex (l.track.getColour());
    }

    // ---- painting ----

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg());
        const auto key = SongKey::of (ui.song());
        for (int i = 0; i < (int) lines.size(); ++i)
        {
            const auto& l = lines[(size_t) i];
            g.saveState();
            if (l.dim) g.setOpacity (0.62f);
            switch (l.kind)
            {
                case Line::trackHeader: paintTrackHeader (g, l); break;
                case Line::noPattern:   paintNoPattern (g, l); break;
                case Line::addRow:      paintAddRow (g, l, i); break;
                case Line::rowLine:         paintRow (g, l, i, key); break;
            }
            g.restoreState();
        }
        if (lines.empty())
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (13.0f));
            g.drawText ("Add an instrument track (Track > Add instrument track) to make a beat.", getLocalBounds(), juce::Justification::centred);
        }
    }

    void paintTrackHeader (juce::Graphics& g, const Line& l)
    {
        auto r = juce::Rectangle<int> (8, l.y + 2, getWidth() - 16, l.h - 4);
        g.setColour (colourFromHex (l.track.getColour()));
        g.fillRoundedRectangle (r.removeFromLeft (4).toFloat(), 2.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (12.0f, true));
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        auto text = l.track.getName() + (l.pattern.isValid() ? dot + l.pattern.getName() : juce::String());
        g.drawText (text, r.withTrimmedLeft (8), juce::Justification::centredLeft, true);
        if (l.dim)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f));
            g.drawText ("click the name to put it on top", r, juce::Justification::centredRight);
        }
    }

    void paintNoPattern (juce::Graphics& g, const Line& l)
    {
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (12.0f));
        g.drawText ("No pattern on this track yet. Click here (or + New) to start one.", juce::Rectangle<int> (nameWidth + 8, l.y, getWidth() - nameWidth - 16, l.h),
                    juce::Justification::centredLeft);
    }

    void paintAddRow (juce::Graphics& g, const Line& l, int index)
    {
        const bool hot = dropLine == index || dropOnAdd;
        g.setColour (hot ? Pal::yellow() : Pal::muted());
        g.setFont (lkc::Fonts::body (12.0f, true));
        g.drawText ("+ Add row", juce::Rectangle<int> (14, l.y, nameWidth - 14, l.h), juce::Justification::centredLeft);
        g.setFont (lkc::Fonts::body (11.0f));
        g.setColour (hot ? Pal::yellow() : Pal::muted().withAlpha (0.7f));
        g.drawText (hot ? "Drop to add a row with this sound" : "or drop a sound from the browser here",
                    juce::Rectangle<int> (nameWidth + 8, l.y, getWidth() - nameWidth - 16, l.h), juce::Justification::centredLeft);
    }

    void paintRow (juce::Graphics& g, const Line& l, int index, SongKey key)
    {
        const auto colour = colourOf (l);
        const bool muted = (bool) l.row.state[P::mute], soloed = (bool) l.row.state[P::solo];
        auto chip = [&] (juce::Rectangle<int> r, const char* t, bool on, juce::Colour c)
        {
            g.setColour (on ? c : Pal::raised());
            g.fillRoundedRectangle (r.toFloat(), 4.0f);
            g.setColour (on ? c : Pal::outline());
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setColour (on ? Pal::ink() : Pal::text());
            g.setFont (lkc::Fonts::body (10.0f, true));
            g.drawText (t, r, juce::Justification::centred);
        };
        chip (muteRect (l), "M", muted, Pal::tangerine());
        chip (soloRect (l), "S", soloed, Pal::yellow());
        if (hasOutChip (l)) paintOutChip (g, l);

        const bool empty = rowIsEmpty (l.pattern, l.row.getId());
        auto nr = nameRect (l);
        if (dropLine == index)
        {
            g.setColour (Pal::yellow().withAlpha (0.2f));
            g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, (float) l.y, (float) getWidth() - 8.0f, (float) l.h - 2.0f), 5.0f);
        }
        g.setColour (empty ? Pal::muted() : Pal::text());
        g.setFont (lkc::Fonts::body (12.5f, true));
        const bool isNote = l.row.getKind() == RowKind::note;
        g.drawText (l.row.getName(), nr.withTrimmedRight (isNote ? 30 : 0), juce::Justification::centredLeft, true);
        if (isNote)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (10.0f));
            g.drawText ("note", nr, juce::Justification::centredRight);
        }
        if (cursorLine == index && cursorStep < 0 && hasKeyboardFocusInPanel())
        {
            g.setColour (Pal::text());
            g.drawRoundedRectangle (nr.toFloat().expanded (2.0f, -2.0f), 4.0f, 1.5f);
        }

        const auto cells = rowCells (l.pattern, l.row.getId());
        const int playStep = (! l.dim && playTick >= 0) ? (int) (playTick / juce::jmax<juce::int64> (1, l.pattern.getStepTicks())) : -1;
        for (int s = 0; s < (int) cells.size(); ++s)
        {
            const auto& c = cells[(size_t) s];
            auto r = cellRect (l, s);
            const bool beatStart = s % 4 == 0;
            auto bg = empty ? Pal::laneGrid() : Pal::raised();
            if (c.held) bg = colour.withAlpha (0.25f).overlaidWith (juce::Colours::transparentBlack);
            if (s == playStep) bg = bg.brighter (0.25f);
            g.setColour (bg);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (beatStart ? Pal::outline().brighter (0.15f) : Pal::outline());
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            if (c.on && c.rollHits > 1)
            {
                // A roll: one bar per hit, heights following its velocity ramp.
                const int hits = c.rollHits;
                const float gapW = hits > 4 ? 1.0f : 2.0f;
                const float bw = (r.getWidth() - 2.0f - gapW * (float) (hits - 1)) / (float) hits;
                const double ramp = juce::jlimit (-100, 100, c.rollVelocity) / 100.0;
                g.setColour ((muted || c.muted) ? colour.withSaturation (0.0f).withAlpha (0.5f) : colour);
                for (int k = 0; k < hits; ++k)
                {
                    const double pos = (double) k / (double) (hits - 1);
                    const double scale = ramp < 0.0 ? 1.0 + ramp * pos : 1.0 - ramp * (1.0 - pos);
                    const float h = juce::jmax (3.0f, r.getHeight() * (float) (c.velocity * scale) / 127.0f);
                    g.fillRoundedRectangle (r.getX() + 1.0f + (float) k * (bw + gapW), r.getBottom() - h, juce::jmax (1.0f, bw), h, 1.5f);
                }
                if (c.rollPitch != 0)
                {
                    g.setColour (Pal::text());
                    g.setFont (lkc::Fonts::body (8.5f, true));
                    g.drawText ((c.rollPitch > 0 ? "+" : "") + juce::String (c.rollPitch), r.reduced (2.0f, 1.0f).toNearestInt(), juce::Justification::topLeft);
                }
            }
            else if (c.on)
            {
                const float h = juce::jmax (4.0f, r.getHeight() * (float) c.velocity / 127.0f);
                g.setColour ((muted || c.muted) ? colour.withSaturation (0.0f).withAlpha (0.5f) : colour);
                g.fillRoundedRectangle (r.withTop (r.getBottom() - h), 3.0f);
            }
            if (c.on && c.extra > 0)
            {
                g.setColour (c.rollHits > 1 ? Pal::text() : Pal::ink());
                g.setFont (lkc::Fonts::body (9.0f, true));
                g.drawText ("+" + juce::String (c.extra), r.reduced (2.0f, 1.0f).toNearestInt(), juce::Justification::topRight);
            }
            if (c.on && c.slide)
            {
                g.setColour (c.rollHits > 1 ? Pal::text() : Pal::ink());
                g.drawLine (r.getX() + 3.0f, r.getBottom() - 4.0f, r.getRight() - 3.0f, r.getY() + 5.0f, 1.5f);
            }
            if (c.offStep)
            {
                juce::Path notch;
                notch.addTriangle (r.getX() + 1.0f, r.getY() + 1.0f, r.getX() + 8.0f, r.getY() + 1.0f, r.getX() + 1.0f, r.getY() + 8.0f);
                g.setColour (Pal::yellow());
                g.fillPath (notch);
            }
            if (cursorLine == index && cursorStep == s && hasKeyboardFocusInPanel())
            {
                g.setColour (Pal::text());
                g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
            }
            if (isNote && c.on)
            {
                auto nrect = noteRect (l, s);
                g.setFont (lkc::Fonts::body (9.5f, ! inKey (c.note, key) ? false : true));
                g.setColour (inKey (c.note, key) ? Pal::text() : Pal::tangerine());
                g.drawText (noteName (c.note), nrect.toNearestInt(), juce::Justification::centredLeft, false);
            }
        }
    }

    void paintOutChip (juce::Graphics& g, const Line& l)
    {
        const auto channel = channelOf (ui.song(), l.track, l.row);
        const bool own = channel != l.track;
        auto r = outRect (l).toFloat();
        g.setColour (Pal::raised());
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (own ? colourFromHex (channel.getColour()) : Pal::outline());
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, own ? 1.5f : 1.0f);
        // A small fader-strip mark, then the channel's name.
        auto icon = r.reduced (5.0f, 4.0f).removeFromLeft (6.0f);
        g.setColour (own ? colourFromHex (channel.getColour()) : Pal::muted());
        g.fillRect (icon.getCentreX() - 0.75f, icon.getY(), 1.5f, icon.getHeight());
        g.fillRoundedRectangle (icon.getX(), icon.getY() + icon.getHeight() * (own ? 0.25f : 0.55f), icon.getWidth(), 4.0f, 1.0f);
        g.setColour (own ? Pal::text() : Pal::muted());
        g.setFont (lkc::Fonts::body (10.0f, own));
        g.drawText (channel.getName(), r.withTrimmedLeft (14.0f).withTrimmedRight (3.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }

    void showOutMenu (const Line& l)
    {
        juce::PopupMenu m;
        const auto song = ui.song();
        const auto current = channelOf (song, l.track, l.row);
        const auto track = l.track.getId(), row = l.row.getId();
        auto route = [this, track, row] (const juce::String& busId)
        {
            auto r = SongEditor (ui.state.getDocument()).setRowOutput (track, row, busId);
            if (r.failed()) ui.say (r.getErrorMessage());
            ui.state.changed();
        };
        m.addSectionHeader (l.row.getName() + " plays through");
        m.addItem (l.track.getName() + " (the kit's channel)", true, current == l.track, [route] { route ({}); });
        for (auto& t : song.getTracks())
            if (SongEditor::canTakeRowOutput (t))
                m.addItem (t.getName(), true, current == t, [route, id = t.getId()] { route (id); });
        m.addSeparator();
        m.addItem ("New mixer channel for " + l.row.getName(), [this, l]
        {
            SongEditor (ui.state.getDocument()).splitKitToChannels (l.track.getId(), l.row.getId());
            ui.say (l.row.getName() + " has its own mixer channel now. Open the mixer (F9) to mix it.");
            ui.state.changed();
        });
        addKitItems (m, ui, l.track);
        m.addSeparator();
        m.addItem ("Show " + current.getName() + " in the mixer", ui.onShowInMixer != nullptr, false,
                   [this, id = current.getId()] { if (ui.onShowInMixer) ui.onShowInMixer (id); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (outRect (l))));
    }

    bool hasKeyboardFocusInPanel() const
    {
        auto* p = findParentComponentOfClass<StepGridPanel>();
        return p != nullptr && p->hasKeyboardFocus (true);
    }

    // ---- mouse ----

    enum class Paint { none, on, off } painting = Paint::none;
    int paintLine = -1;
    juce::String gestureName;

    Pattern ensurePattern (Line& l)
    {
        if (l.pattern.isValid()) return l.pattern;
        auto id = SongEditor (ui.state.getDocument()).addPattern (l.track.getId());
        ui.setCurrentPattern (l.track.getId(), id);
        return ui.song().findPattern (id);
    }

    /** Hover tips for the row's buttons and name; the steps themselves stay quiet. */
    juce::String getTooltip() override
    {
        const auto pos = getMouseXYRelative();
        const int li = lineAt (pos.y);
        if (li < 0) return {};
        const auto& l = lines[(size_t) li];
        if (l.kind == Line::trackHeader) return "Click to edit this track's pattern";
        if (l.kind == Line::noPattern) return "Click to start a pattern on this track";
        if (l.kind == Line::addRow) return "Add a row: a sound from the kit, the library, or a note row";
        if (l.kind != Line::rowLine) return {};
        if (muteRect (l).contains (pos)) return "Mute this row";
        if (soloRect (l).contains (pos)) return "Solo: hear only this row";
        if (hasOutChip (l) && outRect (l).contains (pos)) return "Mixer channel this sound plays on: click to pick one";
        if (pos.x < nameWidth)
            return l.row.getKind() == RowKind::note ? "Click to hear it, double-click for the piano roll, right-click for more"
                                                    : "Click to hear it, right-click for more. Alt+Up / Down swaps in a sound-alike";
        if (l.row.getKind() == RowKind::note)
        {
            const int step = stepAt (l, (float) pos.x, true, (float) pos.y);
            if (step >= 0 && (float) pos.y > cellRect (l, step).getBottom() + 1.0f) return "This step's note: click to pick another";
        }
        return {};
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (auto* p = findParentComponentOfClass<StepGridPanel>()) p->grabKeyboardFocus();
        painting = Paint::none;
        const int li = lineAt (e.y);
        if (li < 0) return;
        auto l = lines[(size_t) li];
        SongEditor ed (ui.state.getDocument());

        if (l.kind == Line::trackHeader)
        {
            ui.selectTrack (l.track.getId());
            ui.state.changed();
            return;
        }
        if (l.kind == Line::noPattern)
        {
            ensurePattern (l);
            ui.state.changed();
            return;
        }
        if (l.kind == Line::addRow)
        {
            showAddRowMenu (l);
            return;
        }

        if (muteRect (l).contains (e.getPosition())) { ed.setRowMute (l.track.getId(), l.row.getId(), ! (bool) l.row.state[P::mute]); return; }
        if (soloRect (l).contains (e.getPosition())) { ed.setRowSolo (l.track.getId(), l.row.getId(), ! (bool) l.row.state[P::solo]); return; }
        if (hasOutChip (l) && outRect (l).contains (e.getPosition())) { showOutMenu (l); return; }
        if (e.x < nameWidth)
        {
            cursorLine = li; cursorStep = -1;
            // Picking a row also picks where a MIDI keyboard plays (Spec 16): a note row takes
            // every key; a hit row leaves the keys on their pads.
            ui.selectTrack (l.track.getId());
            ui.pianoRow = l.row.getId();
            if (e.mods.isPopupMenu()) showRowMenu (l);
            else ui.preview (l.track.getId(), l.row.getId(), l.row.getRoot());
            repaint();
            return;
        }

        const int step = stepAt (l, (float) e.x, true, (float) e.y);
        if (step < 0) return;
        cursorLine = li; cursorStep = step;
        const auto cells = rowCells (l.pattern, l.row.getId());
        const auto& c = cells[(size_t) step];
        const bool onNoteStrip = l.row.getKind() == RowKind::note && (float) e.y > cellRect (l, step).getBottom() + 1.0f;

        if (onNoteStrip && ! e.mods.isPopupMenu())
        {
            if (c.on) showNotePicker (l, step, c);
            repaint();
            return;
        }
        if (e.mods.isAltDown() && ! e.mods.isPopupMenu())
        {
            // Alt+click: roll this step with the last roll used, or take its roll off.
            auto r = ui.lastRoll;
            if (c.on && c.rollTicks > 0) r.ticks = 0;
            setStepRoll (ui.state.getDocument(), ensurePattern (l).getId(), l.row.getId(), step, r);
            say (r.ticks > 0 ? "Roll " + rollLabel (r.ticks) + " on this step. Alt+scroll changes it, R cycles it." : "Roll off.");
            if (r.ticks > 0) ui.preview (l.track.getId(), l.row.getId(), l.row.getRoot(), 100);
            return;
        }
        if (! e.mods.isPopupMenu() && c.on && c.offStep && l.row.getKind() == RowKind::note)
        {
            // Spec 13: a step holding a note between steps opens the piano roll at the note.
            openPianoRoll (l);
            return;
        }

        painting = e.mods.isPopupMenu() ? Paint::off : Paint::on;
        paintLine = li;
        ui.state.getDocument().beginGesture (painting == Paint::on ? "Paint steps" : "Erase steps");
        setStep (l, step);
        if (painting == Paint::on && ! c.on) ui.preview (l.track.getId(), l.row.getId(), l.row.getRoot(), 100);
    }

    void setStep (const Line& l, int step)
    {
        // With the Roll brush on, painted steps get its roll (already-on steps too).
        if (painting == Paint::on && ui.rollBrush.ticks > 0)
            setStepRoll (ui.state.getDocument(), l.pattern.getId(), l.row.getId(), step, ui.rollBrush);
        else
            SongEditor (ui.state.getDocument()).setStep (l.pattern.getId(), l.row.getId(), step, painting == Paint::on);
    }

    void say (const juce::String& text) { ui.say (text); ui.state.changed(); }

    /** Alt+scroll and R: a step's roll rate, up (faster) or down (slower), through off. */
    void stepRoll (const Line& l, int step, int dir, bool evenOnly)
    {
        const auto cells = rowCells (l.pattern, l.row.getId());
        if (! juce::isPositiveAndBelow (step, (int) cells.size()) || ! cells[(size_t) step].on) return;
        const auto& c = cells[(size_t) step];
        const auto len = l.pattern.getNotes()[(size_t) c.topIndex].getLengthTicks();
        int next = 0;
        if (evenOnly) next = nextRollTicks (len, c.rollTicks);
        else
        {
            std::vector<int> rates { 0 };
            for (auto& rc : rollChoices()) if (rc.ticks < len) rates.push_back ((int) rc.ticks);
            int at = 0;
            for (int i = 0; i < (int) rates.size(); ++i) if (rates[(size_t) i] == c.rollTicks) at = i;
            next = rates[(size_t) juce::jlimit (0, (int) rates.size() - 1, at + dir)];
        }
        auto r = c.rollTicks > 0 ? RollSettings { next, c.rollVelocity, c.rollPitch } : RollSettings { next, ui.lastRoll.velocity, ui.lastRoll.pitch };
        setStepRoll (ui.state.getDocument(), l.pattern.getId(), l.row.getId(), step, r);
        if (next > 0) ui.lastRoll.ticks = next;
        say (next > 0 ? "Roll " + rollLabel (next) + " (" + juce::String (rollHits (len, next)) + " hits)" : juce::String ("Roll off"));
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (painting == Paint::none || paintLine < 0 || paintLine >= (int) lines.size()) return;
        const auto& l = lines[(size_t) paintLine];
        const int step = stepAt (l, (float) e.x, true, (float) l.y + 4.0f);
        if (step < 0) return;
        // A fast drag skips cells between mouse events: fill every step from the last one.
        const int from = cursorStep < 0 ? step : cursorStep;
        for (int s = juce::jmin (from, step); s <= juce::jmax (from, step); ++s) setStep (l, s);
        cursorStep = step;
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (painting != Paint::none) ui.state.getDocument().endGesture();
        painting = Paint::none;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int li = lineAt (e.y);
        if (li < 0 || e.x >= nameWidth || e.x < 60) return;
        const auto& l = lines[(size_t) li];
        if (l.kind != Line::rowLine) return;
        if (l.row.getKind() == RowKind::note) openPianoRoll (l);
        else ui.say ("Drum rows stay in the grid. Right-click the name and pick \"Make this a note row\" to open it in the piano roll.");
        ui.state.changed();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int li = lineAt (e.y);
        if (li >= 0 && lines[(size_t) li].kind == Line::rowLine && e.x > nameWidth && ! e.mods.isCommandDown() && ! e.mods.isShiftDown())
        {
            const auto& l = lines[(size_t) li];
            const int step = stepAt (l, (float) e.x, false, (float) e.y);
            if (step >= 0 && rowCells (l.pattern, l.row.getId())[(size_t) step].on)
            {
                if (e.mods.isAltDown()) stepRoll (l, step, w.deltaY > 0 ? 1 : -1, false);
                else changeVelocity (l, step, w.deltaY > 0 ? 8 : -8);
                return;
            }
        }
        Component::mouseWheelMove (e, w);   // the viewport scrolls
    }

    void changeVelocity (const Line& l, int step, int delta)
    {
        const auto stepTicks = juce::jmax<juce::int64> (1, l.pattern.getStepTicks());
        std::vector<int> idx;
        std::vector<NoteData> data;
        for (auto& rn : rowNotes (l.pattern, l.row.getId()))
            if (rn.data.tick / stepTicks == step)
            {
                auto d = rn.data;
                d.velocity = juce::jlimit (1, 127, d.velocity + delta);
                idx.push_back (rn.index);
                data.push_back (d);
            }
        if (idx.empty()) return;
        SongEditor (ui.state.getDocument()).updateNotes (l.pattern.getId(), idx, data);
        ui.say ("Velocity " + juce::String (data.front().velocity));
    }

    void openPianoRoll (const Line& l)
    {
        ui.selectTrack (l.track.getId());
        ui.setCurrentPattern (l.track.getId(), l.pattern.getId());
        ui.pianoRow = l.row.getId();
        if (ui.onOpenPianoRoll) ui.onOpenPianoRoll();
        ui.state.changed();
    }

    // ---- menus ----

    void showNotePicker (const Line& l, int step, const StepCell& c)
    {
        const auto key = SongKey::of (ui.song());
        juce::PopupMenu m, others;
        m.addSectionHeader ("In " + key.name());
        for (int n : pickerNotes (c.note, key))
        {
            juce::PopupMenu::Item it (noteName (n));
            it.itemID = 1 + n;
            it.isTicked = n == c.note;
            if (inKey (n, key)) m.addItem (it); else others.addItem (it);
        }
        m.addSubMenu ("Other notes", others);
        if (c.extra > 0) m.addSectionHeader ("Changes the top note of the chord");
        auto pattern = l.pattern.getId();
        auto top = c.topIndex;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (noteRect (l, step).toNearestInt())),
            [this, pattern, top, track = l.track.getId(), row = l.row.getId()] (int r)
            {
                if (r <= 0) return;
                auto p = ui.song().findPattern (pattern);
                if (! p.isValid() || top < 0 || top >= (int) p.getNotes().size()) return;
                auto d = NoteData::from (p.getNotes()[(size_t) top]);
                d.note = r - 1;
                SongEditor (ui.state.getDocument()).updateNotes (pattern, { top }, { d });
                ui.preview (track, row, d.note, d.velocity);
            });
    }

    void showRowMenu (const Line& l)
    {
        juce::PopupMenu m;
        const bool isNote = l.row.getKind() == RowKind::note;
        m.addItem (1, "Rename...");
        if (isNote) m.addItem (2, "Open in piano roll");
        m.addItem (3, isNote ? "Make this a hit row" : "Make this a note row");
        if (isKit (l.track)) m.addItem (5, "Mixer channel...");
        m.addSeparator();
        m.addItem (4, "Delete row");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (nameRect (l))),
            [this, l] (int r)
            {
                SongEditor ed (ui.state.getDocument());
                const auto track = l.track.getId(), row = l.row.getId();
                if (r == 1) rename (l);
                if (r == 2) openPianoRoll (l);
                if (r == 3) ed.setRowKind (track, row, isNoteRow (l) ? RowKind::hit : RowKind::note);
                if (r == 4) deleteRow (l);
                if (r == 5) showOutMenu (l);
            });
    }

    static bool isNoteRow (const Line& l) { return l.row.getKind() == RowKind::note; }

    void rename (const Line& l)
    {
        auto* w = new juce::AlertWindow ("Rename row", {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", l.row.getName());
        w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, track = l.track.getId(), row = l.row.getId()] (int r)
        {
            if (r == 1) SongEditor (ui.state.getDocument()).renameRow (track, row, w->getTextEditorContents ("name"));
        }), true);
        namebox::focusAndSelectAll (*w, "name");
    }

    void deleteRow (const Line& l)
    {
        int steps = 0;
        for (auto& p : ui.song().getPatterns())
            if (p.getTrackId() == l.track.getId())
                for (auto& n : p.getNotes()) if (n.getRow() == l.row.getId()) ++steps;
        auto doDelete = [this, track = l.track.getId(), row = l.row.getId()]
        {
            SongEditor (ui.state.getDocument()).deleteRow (track, row);
            ui.say ("Row deleted. Ctrl+Z brings it back.");
            ui.state.changed();
        };
        if (steps == 0) { doDelete(); return; }
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Delete " + l.row.getName() + "?")
                                          .withMessage (juce::String (steps) + " step(s) in this track's patterns use it. Delete them too? (Undo brings them back.)")
                                          .withButton ("Delete", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
                                      [doDelete] (int r) { if (r == 1) doDelete(); });
    }

    void showAddRowMenu (const Line& l)
    {
        juce::PopupMenu m, hits, notes;
        auto all = kit::sounds();
        for (size_t i = 0; i < all.size(); ++i)
            (all[i].chromatic ? notes : hits).addItem ((int) i + 1, all[i].label);
        m.addSectionHeader ("Starter kit sound on the next free pad");
        m.addSubMenu ("Drum row", hits);
        m.addSubMenu ("Note row (808, keys)", notes);
        m.addSeparator();
        m.addItem (1000, "Empty drum row");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
            [this, l, all] (int r)
            {
                if (r <= 0) return;
                if (r == 1000) { addRowWithSound (l.track, {}); return; }
                if (r - 1 < (int) all.size()) addRowWithSound (l.track, all[(size_t) r - 1].file);
            });
    }

    // ---- sounds from the browser ----

    void addRowWithSound (const Track& track, const juce::String& file)
    {
        auto& doc = ui.state.getDocument();
        const auto pad = kit::nextFreePad (track);
        if (pad.isEmpty()) { ui.say ("Talent Show's 64 pads are all used on this track."); ui.state.changed(); return; }
        ScopedCommand cmd (doc, "Add row");
        SongEditor ed (doc);
        auto name = juce::String ("Row");
        bool chromatic = false;
        int root = 60;
        for (auto& s : kit::sounds())
            if (s.file == file) { name = s.label.upToFirstOccurrenceOf (" ", false, false) + " " + s.label.fromLastOccurrenceOf (" ", false, false); chromatic = s.chromatic; root = s.root; }
        if (file.isNotEmpty())
            ed.setInstrumentPad (track.getId(), pad, kit::padEntryFor (file, track.getInstrument().getExtra().getProperty ("pads", {})));
        ed.addRow (track.getId(), name, chromatic ? RowKind::note : RowKind::hit, pad, root);
        ui.say ("Added a row on pad " + pad + (file.isNotEmpty() ? " with " + file : juce::String()) + ".");
        ui.state.changed();
    }

    void replaceSound (const Line& l, const juce::String& file)
    {
        auto pads = l.track.getInstrument().getExtra().getProperty ("pads", {});
        applyPadEntry (l, kit::padEntryFor (file, padsWithout (pads, l.row.getTarget())), file, "Change row sound");
    }

    /** The track's pad entries without one pad, so a row keeps its MIDI channel when it can. */
    static juce::var padsWithout (const juce::var& pads, const juce::String& pad)
    {
        auto* copy = new juce::DynamicObject();
        if (auto* o = pads.getDynamicObject())
            for (auto& p : o->getProperties())
                if (p.name.toString() != pad) copy->setProperty (p.name, p.value);
        return juce::var (copy);
    }

    void applyPadEntry (const Line& l, const juce::var& entry, const juce::String& label, const juce::String& undoName)
    {
        auto& doc = ui.state.getDocument();
        ScopedCommand cmd (doc, undoName);
        SongEditor ed (doc);
        ed.setInstrumentPad (l.track.getId(), l.row.getTarget(), entry);
        const bool chromatic = (bool) entry.getProperty ("chromatic", false);
        if (chromatic != (l.row.getKind() == RowKind::note))
            ed.setRowKind (l.track.getId(), l.row.getId(), chromatic ? RowKind::note : RowKind::hit);
        if (chromatic) ed.setRowTarget (l.track.getId(), l.row.getId(), l.row.getTarget(), (int) entry.getProperty ("root", 60));
        ui.say (l.row.getName() + " now plays " + label + ".");
        ui.state.changed();
    }

    // ---- sounds from the library (Spec 20) ----

    /** The pad entry for a library file, or a void var (with `error`) when it can't be used. */
    juce::var libraryEntry (const juce::File& f, const juce::var& existingPads, juce::String& rowName, juce::String& error)
    {
        rowName = f.getFileNameWithoutExtension().substring (0, 18);
        if (f.getParentDirectory() == kit::folder())
            return kit::padEntryFor (f.getFileName(), existingPads);
        juce::String type;
        double pitch = 0;
        if (ui.library != nullptr)
            if (auto s = ui.library->findByPath (f.getFullPathName())) { type = s->type; pitch = s->pitchHz; }
        if (type.isEmpty()) type = library::readNames (f.getFileNameWithoutExtension(), {}).type;
        const auto ref = ui.padFileFor ? ui.padFileFor (f, error) : f.getFullPathName();
        if (ref.isEmpty()) return {};
        kit::PadHints h;
        h.chromatic = type == "808" || type == "keys" || type == "bass";
        h.poly = type == "keys";
        h.root = pitch > 0 ? juce::jlimit (12, 108, library::noteOf (pitch)) : (type == "keys" ? 60 : 36);
        h.source = f.getFullPathName();
        return kit::padEntryFor (ref, existingPads, h);
    }

    void replaceWithLibrarySound (const Line& l, const juce::File& f, const juce::String& undoName)
    {
        juce::String name, error;
        auto pads = padsWithout (l.track.getInstrument().getExtra().getProperty ("pads", {}), l.row.getTarget());
        auto entry = libraryEntry (f, pads, name, error);
        if (entry.isVoid()) { ui.say (error); ui.state.changed(); return; }
        applyPadEntry (l, entry, f.getFileNameWithoutExtension(), undoName);
    }

    void addRowWithLibrarySound (const Track& track, const juce::File& f)
    {
        if (f.getParentDirectory() == kit::folder()) { addRowWithSound (track, f.getFileName()); return; }
        auto& doc = ui.state.getDocument();
        const auto pad = kit::nextFreePad (track);
        if (pad.isEmpty()) { ui.say ("Talent Show's 64 pads are all used on this track."); ui.state.changed(); return; }
        juce::String name, error;
        auto entry = libraryEntry (f, track.getInstrument().getExtra().getProperty ("pads", {}), name, error);
        if (entry.isVoid()) { ui.say (error); ui.state.changed(); return; }
        ScopedCommand cmd (doc, "Add row");
        SongEditor ed (doc);
        ed.setInstrumentPad (track.getId(), pad, entry);
        const bool chromatic = (bool) entry.getProperty ("chromatic", false);
        ed.addRow (track.getId(), name, chromatic ? RowKind::note : RowKind::hit, pad, (int) entry.getProperty ("root", 60));
        ui.say ("Added a row on pad " + pad + " with " + f.getFileName() + ".");
        ui.state.changed();
    }

public:
    /** Alt + Up / Down on the cursor's row (Spec 20): the next or previous sound-alike, keeping
        the steps. One undo step each, and the new sound plays. */
    bool swapRowSound (int dir)
    {
        if (cursorLine < 0 || cursorLine >= (int) lines.size() || lines[(size_t) cursorLine].kind != Line::rowLine) return false;
        const auto l = lines[(size_t) cursorLine];
        if (ui.library == nullptr) { ui.say ("The sound library isn't open."); ui.state.changed(); return true; }
        const auto pad = l.track.getInstrument().getExtra().getProperty ("pads", {}).getProperty (l.row.getTarget(), {});
        auto current = pad.getProperty ("source", {}).toString();
        if (current.isEmpty()) current = kit::resolve (pad.getProperty ("file", {}).toString()).getFullPathName();
        if (current.isEmpty()) { ui.say (l.row.getName() + " has no sound to swap yet. Drag one from the browser first."); ui.state.changed(); return true; }
        auto& chain = ui.swapChains[l.track.getId() + "/" + l.row.getId()];
        const auto r = library::swapSound (*ui.library, chain, current, dir);
        if (r.path.isNotEmpty())
        {
            replaceWithLibrarySound (l, juce::File (r.path), dir > 0 ? "Swap to sound-alike" : "Swap back");
            // Heard at once on the preview bus; the pad itself reloads a moment later.
            if (ui.audition) ui.state.getTransport().previewSound (juce::File (r.path), false);
        }
        ui.say (r.message);
        ui.state.changed();
        return true;
    }

private:

    static juce::String kitFile (const SourceDetails& d)
    {
        const auto s = d.description.toString();
        return s.startsWith ("kit:") ? s.fromFirstOccurrenceOf ("kit:", false, false) : juce::String();
    }

    /** A sound from the library (Spec 20): "file:<path>". */
    static juce::String libraryFile (const SourceDetails& d)
    {
        const auto s = d.description.toString();
        return s.startsWith ("file:") ? s.fromFirstOccurrenceOf ("file:", false, false) : juce::String();
    }

    bool isInterestedInDragSource (const SourceDetails& d) override { return kitFile (d).isNotEmpty() || libraryFile (d).isNotEmpty(); }
    void itemDragEnter (const SourceDetails& d) override { itemDragMove (d); }
    void itemDragMove (const SourceDetails& d) override
    {
        const int li = lineAt (d.localPosition.y);
        const int was = dropLine;
        const bool wasAdd = dropOnAdd;
        dropLine = li >= 0 && (lines[(size_t) li].kind == Line::rowLine || lines[(size_t) li].kind == Line::addRow) && ! lines[(size_t) li].dim ? li : -1;
        dropOnAdd = dropLine < 0;
        if (was != dropLine || wasAdd != dropOnAdd) repaint();
    }
    void itemDragExit (const SourceDetails&) override { dropLine = -1; dropOnAdd = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        const auto file = kitFile (d);
        const auto libFile = libraryFile (d);
        const int li = dropLine;
        dropLine = -1;
        dropOnAdd = false;
        repaint();
        const bool onRow = li >= 0 && lines[(size_t) li].kind == Line::rowLine;
        if (libFile.isNotEmpty())
        {
            if (onRow) replaceWithLibrarySound (lines[(size_t) li], juce::File (libFile), "Change row sound");
            else if (auto t = ui.track(); t.isValid()) addRowWithLibrarySound (t, juce::File (libFile));
            return;
        }
        if (onRow) replaceSound (lines[(size_t) li], file);
        else if (auto t = ui.track(); t.isValid()) addRowWithSound (t, file);
    }

private:
    PatternUi& ui;
};

// ---- Panel -------------------------------------------------------------------------------------

StepGridPanel::StepGridPanel (PatternUi& u) : ui (u), body (std::make_unique<Body> (u))
{
    setWantsKeyboardFocus (true);
    viewport.setViewedComponent (body.get(), false);
    viewport.setScrollBarsShown (true, true);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    help (patternButton, "The pattern on top. Pick another of this track's patterns; drag the name at the left onto the timeline.");
    help (newButton, "A new empty pattern on this track, with the same rows.");
    help (cloneButton, "A copy of this pattern with its own notes. Ctrl+D");
    help (lengthButton, "Pattern length, 1 to 16 bars.");
    help (doubleButton, "Double: twice as long, bar 2 starts as a copy of bar 1. Ctrl+Shift+D");
    help (stepsButton, "Step size: 1/8, 1/16, 1/16 triplets or 1/32.");
    help (rollButton, "Roll brush: while on, painted steps play as rolls (hi-hat rolls). Also: Alt+click a step, Alt+scroll over it, or R.");
    help (swing, "Swing delays every second step; 100 % lands it on the triplet. Drag sideways or scroll; double-click resets.");
    help (linkButton, "Link off: copying a pattern clip copies the pattern too. Link on: copies share one pattern.");
    help (othersButton, "Show every other instrument track's current pattern under this one, dimmed.");
    help (channelsButton, "Mixer channels: give every sound in this kit its own mixer channel (one click), or send them back to the kit's. "
                          "Each row's chip at the left picks its channel on its own.");

    // Hover tips: short names and keys (the help strip has the long version).
    patternButton.setTooltip ("The pattern being edited: click to pick another of this track's patterns");
    newButton.setTooltip ("New empty pattern on this track, with the same rows");
    cloneButton.setTooltip ("Clone: a copy of this pattern with its own notes (Ctrl+D)");
    lengthButton.setTooltip ("Pattern length, 1 to 16 bars");
    doubleButton.setTooltip ("Double the length; the new half starts as a copy (Ctrl+Shift+D)");
    stepsButton.setTooltip ("Step size: 1/8, 1/16, 1/16 triplets or 1/32");
    rollButton.setTooltip ("Roll brush for hi-hat rolls: painted steps play as rolls (R cycles it, Alt+click rolls one step)");
    swing.setTooltip ("Swing: drag sideways or scroll; double-click resets");
    linkButton.setTooltip ("Link: on, copies of a pattern clip share one pattern; off, each copy gets its own");
    othersButton.setTooltip ("Show the other instrument tracks' patterns under this one, dimmed");
    channelsButton.setTooltip ("Give every kit sound its own mixer channel, or send them all back to the kit's");

    patternButton.onClick = [this] { showPatternMenu(); };
    newButton.onClick = [this]
    {
        auto t = ui.track();
        if (! t.isValid()) return;
        auto id = SongEditor (ui.state.getDocument()).addPattern (t.getId());
        ui.setCurrentPattern (t.getId(), id);
        ui.state.changed();
    };
    cloneButton.onClick = [this] { clonePattern(); };
    lengthButton.onClick = [this] { showLengthMenu(); };
    doubleButton.onClick = [this] { doublePattern(); };
    stepsButton.onClick = [this] { showStepsMenu(); };
    rollButton.onClick = [this] { showRollMenu(); };
    linkButton.onClick = [this]
    {
        auto& doc = ui.state.getDocument();
        SongEditor (doc).setPatternLink (! doc.getSong().isPatternLinkOn());
    };
    othersButton.onClick = [this] { ui.showOtherTracks = ! ui.showOtherTracks; ui.state.changed(); };
    channelsButton.onClick = [this] { showChannelsMenu(); };
    swing.onChange = [this] (double v, bool final)
    {
        auto p = ui.pattern();
        if (! p.isValid()) return;
        auto& doc = ui.state.getDocument();
        if (! doc.isInGesture()) doc.beginGesture ("Swing");
        SongEditor (doc).setPatternSwing (p.getId(), v);
        if (final) doc.endGesture();
    };

    for (auto* b : { &patternButton, &newButton, &cloneButton, &lengthButton, &doubleButton, &stepsButton, &rollButton, &linkButton, &othersButton, &channelsButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    addAndMakeVisible (swing);
    refresh();
}

StepGridPanel::~StepGridPanel() = default;

void StepGridPanel::refresh()
{
    auto p = ui.pattern();
    auto t = ui.track();
    const auto bar = ui.state.map().ticksPerBar();
    patternButton.setButtonText ((p.isValid() ? p.getName() : juce::String ("No pattern")) + arrow);
    const auto bars = p.isValid() ? (int) (p.getLengthTicks() / juce::jmax<juce::int64> (1, bar)) : 1;
    lengthButton.setButtonText (juce::String (bars) + (bars == 1 ? " bar" : " bars") + arrow);
    juce::String steps = "1/16";
    for (auto& c : stepChoices()) if (p.isValid() && c.ticks == p.getStepTicks()) steps = c.label;
    stepsButton.setButtonText ("Steps " + steps + arrow);
    rollButton.setButtonText ("Roll: " + rollLabel (ui.rollBrush.ticks) + arrow);
    rollButton.setToggleState (ui.rollBrush.ticks > 0, juce::dontSendNotification);
    if (p.isValid()) swing.setValue (p.getSwing());
    const bool link = ui.song().isPatternLinkOn();
    linkButton.setButtonText (link ? "Link: on" : "Link: off");
    linkButton.setToggleState (link, juce::dontSendNotification);
    othersButton.setToggleState (ui.showOtherTracks, juce::dontSendNotification);
    othersButton.setFilledWhenOn (false);
    for (auto* b : { &patternButton, &cloneButton, &lengthButton, &doubleButton, &stepsButton, &rollButton })
        b->setEnabled (p.isValid());
    swing.setEnabled (p.isValid());
    newButton.setEnabled (t.isValid());
    channelsButton.setButtonText ("Mixer channels" + arrow);
    channelsButton.setEnabled (isKit (t));
    doubleButton.setEnabled (p.isValid() && p.getLengthTicks() * 2 <= 16 * bar);
    body->rebuild (viewport.getMaximumVisibleWidth());
    resized();
    repaint();
}

void StepGridPanel::playheadMoved()
{
    const auto t = ui.playTickIn (ui.pattern());
    if (t != body->playTick) { body->playTick = t; body->repaint(); }
}

juce::Rectangle<int> StepGridPanel::dragHandleArea() const { return { 0, 0, Body::nameWidth, headerHeight }; }

juce::String StepGridPanel::getTooltip()
{
    return dragHandleArea().contains (getMouseXYRelative()) ? "Drag this pattern onto the timeline to place it in the song" : juce::String();
}

void StepGridPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    auto t = ui.track();
    auto p = ui.pattern();
    auto r = dragHandleArea().reduced (10, 8);
    if (p.isValid())
    {
        // The drag handle: grip dots, then the pattern's colour and track.
        g.setColour (Pal::muted());
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j)
                g.fillEllipse ((float) r.getX() + (float) j * 4.0f, (float) r.getCentreY() - 6.0f + (float) i * 5.0f, 2.2f, 2.2f);
        g.setColour (colourFromHex (p.getColour()));
        g.fillRoundedRectangle ((float) r.getX() + 12.0f, (float) r.getCentreY() - 5.0f, 10.0f, 10.0f, 2.0f);
    }
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (13.0f, true));
    g.drawText (t.isValid() ? t.getName() : juce::String ("No instrument track"), r.withTrimmedLeft (28), juce::Justification::centredLeft, true);
    g.setColour (Pal::outline());
    g.fillRect (0, headerHeight - 1, getWidth(), 1);
}

void StepGridPanel::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (headerHeight);
    header.removeFromLeft (Body::nameWidth);
    auto place = [&] (juce::Component& c, int w, int gapAfter = 6)
    {
        c.setBounds (header.removeFromLeft (w).withSizeKeepingCentre (w, 26));
        header.removeFromLeft (gapAfter);
    };
    place (patternButton, juce::jmax (110, patternButton.idealWidth()));
    place (newButton, newButton.idealWidth());
    place (cloneButton, cloneButton.idealWidth(), 14);
    place (lengthButton, lengthButton.idealWidth(), 4);
    place (doubleButton, doubleButton.idealWidth(), 14);
    place (stepsButton, stepsButton.idealWidth());
    place (rollButton, rollButton.idealWidth());
    place (swing, swing.idealWidth(), 14);
    place (linkButton, linkButton.idealWidth());
    place (othersButton, othersButton.idealWidth(), 14);
    place (channelsButton, channelsButton.idealWidth());
    viewport.setBounds (r);
    if (body->getWidth() != viewport.getMaximumVisibleWidth()) body->rebuild (viewport.getMaximumVisibleWidth());
}

void StepGridPanel::mouseDown (const juce::MouseEvent&) { dragOutStarted = false; grabKeyboardFocus(); }

void StepGridPanel::mouseDrag (const juce::MouseEvent& e)
{
    // Drag the pattern from the header onto the timeline (Spec 6).
    auto p = ui.pattern();
    if (dragOutStarted || ! p.isValid() || ! dragHandleArea().contains (e.getMouseDownPosition()) || e.getDistanceFromDragStart() < 5) return;
    if (auto* dnd = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragOutStarted = true;
        juce::Image img (juce::Image::ARGB, 120, 22, true);
        {
            juce::Graphics g (img);
            g.setColour (colourFromHex (ui.track().getColour()));
            g.fillRoundedRectangle (0, 0, 120, 22, 5);
            g.setColour (Pal::ink());
            g.setFont (lkc::Fonts::body (11.0f, true));
            g.drawText (p.getName(), 6, 0, 110, 22, juce::Justification::centredLeft, true);
        }
        dnd->startDragging ("source:" + p.getId(), this, juce::ScaledImage (img));
    }
}

void StepGridPanel::clonePattern()
{
    auto p = ui.pattern();
    if (! p.isValid()) return;
    auto id = SongEditor (ui.state.getDocument()).clonePattern (p.getId());
    ui.setCurrentPattern (p.getTrackId(), id);
    ui.say ("Cloned " + p.getName() + ".");
    ui.state.changed();
}

void StepGridPanel::doublePattern()
{
    auto p = ui.pattern();
    if (! p.isValid()) return;
    auto r = SongEditor (ui.state.getDocument()).doublePattern (p.getId());
    ui.say (r.failed() ? r.getErrorMessage() : p.getName() + " doubled: the new half starts as a copy.");
    ui.state.changed();
}

void StepGridPanel::showPatternMenu()
{
    auto t = ui.track();
    juce::PopupMenu m;
    std::vector<juce::String> ids;
    for (auto& p : ui.song().getPatterns())
    {
        if (p.getTrackId() != t.getId()) continue;
        ids.push_back (p.getId());
        juce::PopupMenu::Item it (p.getName());
        it.itemID = (int) ids.size();
        it.isTicked = p.getId() == ui.pattern().getId();
        it.colour = colourFromHex (p.getColour());
        m.addItem (it);
    }
    m.addSeparator();
    m.addItem (1000, "Rename...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (patternButton),
        [this, ids, track = t.getId()] (int r)
        {
            if (r == 1000)
            {
                auto p = ui.pattern();
                auto* w = new juce::AlertWindow ("Rename pattern", {}, juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", p.getName());
                w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, id = p.getId()] (int res)
                {
                    if (res == 1) SongEditor (ui.state.getDocument()).renamePattern (id, w->getTextEditorContents ("name"));
                }), true);
                namebox::focusAndSelectAll (*w, "name");
                return;
            }
            if (r > 0 && r <= (int) ids.size()) { ui.setCurrentPattern (track, ids[(size_t) r - 1]); ui.state.changed(); }
        });
}

void StepGridPanel::showLengthMenu()
{
    auto p = ui.pattern();
    if (! p.isValid()) return;
    const auto bar = ui.state.map().ticksPerBar();
    juce::PopupMenu m;
    for (int b = 1; b <= 16; ++b)
        m.addItem (b, juce::String (b) + (b == 1 ? " bar" : " bars"), true, p.getLengthTicks() == b * bar);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (lengthButton),
                     [this, id = p.getId()] (int r) { if (r > 0) SongEditor (ui.state.getDocument()).setPatternBars (id, r); });
}

void StepGridPanel::showStepsMenu()
{
    auto p = ui.pattern();
    if (! p.isValid()) return;
    juce::PopupMenu m;
    const auto& choices = stepChoices();
    for (size_t i = 0; i < choices.size(); ++i)
        m.addItem ((int) i + 1, choices[i].label, true, p.getStepTicks() == choices[i].ticks);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (stepsButton),
        [this, id = p.getId()] (int r)
        {
            if (r > 0) SongEditor (ui.state.getDocument()).setPatternStepTicks (id, stepChoices()[(size_t) r - 1].ticks);
        });
}

void StepGridPanel::showRollMenu()
{
    // Rate (off = brush off), then the velocity and pitch ramps every new roll gets.
    auto& b = ui.rollBrush;
    const auto shown = b.ticks > 0 ? b : RollSettings { 0, ui.lastRoll.velocity, ui.lastRoll.pitch };
    juce::PopupMenu m, vel, pitch;
    m.addSectionHeader ("Roll brush: painted steps roll");
    m.addItem (1, "Off", true, b.ticks == 0);
    const auto& rates = rollChoices();
    for (size_t i = 0; i < rates.size(); ++i)
        m.addItem (10 + (int) i, rates[i].label, true, b.ticks == rates[i].ticks);
    const std::pair<int, const char*> vels[] { { 0, "Flat" }, { -40, "Fade out" }, { -75, "Fade out, deep" }, { 40, "Fade in" }, { 75, "Fade in, deep" } };
    for (int i = 0; i < 5; ++i) vel.addItem (100 + i, vels[i].second, true, shown.velocity == vels[i].first);
    const std::pair<int, const char*> pitches[] { { 0, "None" }, { 12, "Up an octave" }, { 5, "Up 5" }, { 2, "Up 2" },
                                                  { -2, "Down 2" }, { -5, "Down 5" }, { -12, "Down an octave" } };
    for (int i = 0; i < 7; ++i) pitch.addItem (200 + i, pitches[i].second, true, shown.pitch == pitches[i].first);
    m.addSeparator();
    m.addSubMenu ("Velocity", vel);
    m.addSubMenu ("Pitch (note rows)", pitch);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (rollButton),
        [this, vels, pitches] (int r)
        {
            auto& b = ui.rollBrush;
            if (r == 1) b.ticks = 0;
            else if (r >= 10 && r < 10 + (int) rollChoices().size()) b.ticks = (int) rollChoices()[(size_t) r - 10].ticks;
            else if (r >= 100 && r < 105) ui.lastRoll.velocity = b.velocity = vels[r - 100].first;
            else if (r >= 200 && r < 207) ui.lastRoll.pitch = b.pitch = pitches[r - 200].first;
            else return;
            b.velocity = ui.lastRoll.velocity;
            b.pitch = ui.lastRoll.pitch;
            if (b.ticks > 0) ui.lastRoll.ticks = b.ticks;
            ui.say (b.ticks > 0 ? "Roll brush " + rollLabel (b.ticks) + ": painted steps roll. Pick Off to paint plain steps."
                                : juce::String ("Roll brush off."));
            ui.state.changed();
        });
}

void StepGridPanel::showChannelsMenu()
{
    auto kit = ui.track();
    if (! isKit (kit)) return;
    juce::PopupMenu m;
    addKitItems (m, ui, kit);
    m.addSeparator();
    m.addItem ("Show " + kit.getName() + " in the mixer", ui.onShowInMixer != nullptr, false,
               [this, id = kit.getId()] { if (ui.onShowInMixer) ui.onShowInMixer (id); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (channelsButton));
}

void StepGridPanel::selectRow (const juce::String& rowId)
{
    for (size_t i = 0; i < body->lines.size(); ++i)
        if (body->lines[i].kind == Body::Line::rowLine && ! body->lines[i].dim && body->lines[i].row.getId() == rowId)
        {
            body->cursorLine = (int) i;
            body->cursorStep = -1;
            body->repaint();
        }
}

int StepGridPanel::selectedRowNote() const
{
    const auto& lines = body->lines;
    const int i = body->cursorLine;
    if (i < 0 || i >= (int) lines.size() || lines[(size_t) i].kind != Body::Line::rowLine) return -1;
    const auto& row = lines[(size_t) i].row;
    return row.getKind() == RowKind::note ? row.getRoot() : -1;
}

void StepGridPanel::swapRowSound (int dir)
{
    // Spec 20: Alt + Up / Down swaps the row's sound for the next or previous sound-alike.
    if (! body->swapRowSound (dir))
    {
        ui.say ("Pick a step grid row first (click its name), then Alt+Up / Alt+Down swaps its sound for sound-alikes.");
        ui.state.changed();
    }
}

bool StepGridPanel::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    if (mods.isCommandDown() && ! mods.isAltDown() && (code == 'D' || code == 'd'))
    {
        if (mods.isShiftDown()) doublePattern(); else clonePattern();
        return true;
    }
    auto& lines = body->lines;
    auto isRow = [&] (int i) { return i >= 0 && i < (int) lines.size() && lines[(size_t) i].kind == Body::Line::rowLine; };
    auto moveLine = [&] (int dir)
    {
        int i = body->cursorLine;
        do { i += dir; } while (i >= 0 && i < (int) lines.size() && ! isRow (i));
        if (isRow (i)) body->cursorLine = i;
    };
    if (mods.isCommandDown() || mods.isAltDown()) return false;
    if (! isRow (body->cursorLine) && (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey
                                       || code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey))
    {
        body->cursorLine = -1;
        moveLine (1);
        body->cursorStep = 0;
        body->repaint();
        return true;
    }
    if (! isRow (body->cursorLine)) return false;
    auto& l = lines[(size_t) body->cursorLine];
    const int steps = body->stepsOf (l);

    if (mods.isShiftDown() && (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey))
    {
        // Shift + Up / Down moves the step's note through the song key's scale (Spec 6).
        if (l.row.getKind() != RowKind::note || body->cursorStep < 0) return true;
        auto c = rowCells (l.pattern, l.row.getId())[(size_t) body->cursorStep];
        if (! c.on) return true;
        auto d = NoteData::from (l.pattern.getNotes()[(size_t) c.topIndex]);
        d.note = stepInKey (d.note, code == juce::KeyPress::upKey ? 1 : -1, SongKey::of (ui.song()));
        SongEditor (ui.state.getDocument()).updateNotes (l.pattern.getId(), { c.topIndex }, { d });
        ui.preview (l.track.getId(), l.row.getId(), d.note, d.velocity);
        return true;
    }
    if ((code == 'R' || code == 'r') && ! mods.isShiftDown())
    {
        // R: cycle the cursor step's roll through the even splits, then off.
        if (body->cursorStep >= 0) body->stepRoll (l, body->cursorStep, 1, true);
        return true;
    }
    if (code == juce::KeyPress::upKey)    { moveLine (-1); body->repaint(); return true; }
    if (code == juce::KeyPress::downKey)  { moveLine (1); body->repaint(); return true; }
    if (code == juce::KeyPress::leftKey)  { body->cursorStep = juce::jmax (-1, body->cursorStep - 1); body->repaint(); return true; }
    if (code == juce::KeyPress::rightKey) { body->cursorStep = juce::jmin (steps - 1, body->cursorStep + 1); body->repaint(); return true; }
    if (code == juce::KeyPress::returnKey)
    {
        if (body->cursorStep < 0)
        {
            // Enter on a row name: note rows open in the piano roll (Spec 13).
            if (l.row.getKind() == RowKind::note) body->openPianoRoll (l);
            else ui.preview (l.track.getId(), l.row.getId(), l.row.getRoot());
            return true;
        }
        const bool on = rowCells (l.pattern, l.row.getId())[(size_t) body->cursorStep].on;
        SongEditor (ui.state.getDocument()).setStep (l.pattern.getId(), l.row.getId(), body->cursorStep, ! on);
        if (! on) ui.preview (l.track.getId(), l.row.getId(), l.row.getRoot());
        return true;
    }
    return false;
}
} // namespace campus
