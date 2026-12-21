// LKA Campus inline VPitch editor (Spec 14). AGPLv3.
#include "PitchPanel.h"

namespace campus
{
using namespace pitch;

namespace
{
constexpr int keysWidth = 44, waveHeight = 0;

bool isCRow (int midi) { return ((midi % 12) + 12) % 12 == 0; }
} // namespace

//==============================================================================
/** The note area: rows, blobs, curves; all the mouse gestures. */
class PitchPanel::Canvas final : public juce::Component
{
public:
    explicit Canvas (PitchPanel& p) : panel (p) { setWantsKeyboardFocus (false); }

    // View: timeline samples across, MIDI notes down.
    juce::int64 viewStart = 0, viewEnd = 48000;
    double topNote = 72.0;   // the note at the top edge
    float rowHeight = 14.0f;
    juce::int64 playhead = -1;

    float xOf (juce::int64 t) const
    {
        const float w = (float) (getWidth() - keysWidth);
        return (float) keysWidth + w * (float) (t - viewStart) / (float) juce::jmax<juce::int64> (1, viewEnd - viewStart);
    }
    juce::int64 tOf (float x) const
    {
        const float w = (float) (getWidth() - keysWidth);
        return viewStart + (juce::int64) ((x - (float) keysWidth) / juce::jmax (1.0f, w) * (float) (viewEnd - viewStart));
    }
    float yOf (double midi) const { return (float) ((topNote - midi) * rowHeight); }
    double midiOf (float y) const { return topNote - y / rowHeight; }

    /** Fits the view to what is shown. */
    void frame()
    {
        juce::int64 a = std::numeric_limits<juce::int64>::max(), b = std::numeric_limits<juce::int64>::min();
        float lo = 200.0f, hi = -1.0f;
        for (auto& p : panel.pieces)
        {
            a = juce::jmin (a, p.visFrom);
            b = juce::jmax (b, p.visTo);
            for (auto& n : p.notes)
            {
                lo = juce::jmin (lo, (float) juce::jmin ((double) n.sung, n.tunedCentre()));
                hi = juce::jmax (hi, (float) juce::jmax ((double) n.sung, n.tunedCentre()));
            }
        }
        if (a >= b) return;
        const auto pad = (b - a) / 40;
        viewStart = a - pad;
        viewEnd = b + pad;
        if (hi < 0.0f) { lo = 55.0f; hi = 72.0f; }
        const double rows = juce::jmax (12.0, (double) getHeight() / rowHeight);
        topNote = std::ceil ((lo + hi) * 0.5 + rows * 0.5);
        repaint();
    }

    struct Hit { const Piece* piece = nullptr; int index = -1; };
    Hit noteAt (juce::Point<float> pt) const
    {
        for (auto& p : panel.pieces)
            for (int i = 0; i < (int) p.notes.size(); ++i)
                if (blobFor (p, p.notes[(size_t) i]).expanded (0.0f, 2.0f).contains (pt))
                    return { &p, i };
        return {};
    }

    juce::Rectangle<float> blobFor (const Piece& p, const pitch::Note& n) const
    {
        const auto s = juce::jmax (p.toTimeline (n.start), p.visFrom), e = juce::jmin (p.toTimeline (n.end()), p.visTo);
        if (e <= s) return {};
        const float y = yOf (n.tunedCentre() + 0.5);
        return { xOf (s), y + 1.0f, juce::jmax (2.0f, xOf (e) - xOf (s)), rowHeight - 2.0f };
    }

    void paint (juce::Graphics& g) override
    {
        const auto key = panel.key();
        g.fillAll (Pal::bg());
        // Rows, tinted like the piano roll: in-key rows lighter, C rows marked.
        const int first = (int) std::floor (midiOf ((float) getHeight())), last = (int) std::ceil (topNote);
        for (int m = first; m <= last; ++m)
        {
            const float y = yOf (m + 0.5);
            const bool in = patterns::inKey (m, key);
            g.setColour (in ? Pal::surface() : Pal::bg());
            g.fillRect ((float) keysWidth, y, (float) getWidth(), rowHeight);
            g.setColour (Pal::laneGrid());
            g.drawHorizontalLine ((int) y, (float) keysWidth, (float) getWidth());
            // Keys column.
            g.setColour (in ? Pal::raised() : Pal::bg().brighter (0.04f));
            g.fillRect (0.0f, y, (float) keysWidth - 1.0f, rowHeight - 1.0f);
            if (isCRow (m) || rowHeight >= 13.0f)
            {
                g.setColour (isCRow (m) ? Pal::text() : Pal::muted());
                g.setFont (juce::FontOptions (10.0f));
                g.drawText (patterns::noteName (m), 4, (int) y, keysWidth - 8, (int) rowHeight, juce::Justification::centredRight);
            }
            if (isCRow (m))
            {
                g.setColour (Pal::yellow().withAlpha (0.06f));
                g.fillRect ((float) keysWidth, y, (float) getWidth(), rowHeight);
            }
        }
        // Comp segment edges.
        for (auto& p : panel.pieces)
        {
            g.setColour (p.colour.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (p.visFrom), 0.0f, xOf (p.visTo), (float) getHeight()).withHeight (3.0f));
        }

        for (auto& p : panel.pieces)
        {
            if (p.analysis == nullptr)
            {
                g.setColour (Pal::muted());
                g.setFont (juce::FontOptions (13.0f));
                const auto txt = p.progress >= 0.0 ? "Analysing " + p.label + "... " + juce::String ((int) (100.0 * p.progress)) + " %"
                                                   : "Can't analyse " + p.label + " (is its audio file missing?)";
                g.drawText (txt, juce::Rectangle<float>::leftTopRightBottom (xOf (p.visFrom), 8.0f, xOf (p.visTo), 30.0f).toNearestInt(),
                            juce::Justification::centredLeft, true);
                continue;
            }
            for (auto& n : p.notes)
            {
                const auto r = blobFor (p, n);
                if (r.isEmpty() || r.getRight() < keysWidth || r.getX() > getWidth()) continue;
                const bool sel = panel.selection.count ({ p.clipId, n.start }) != 0;
                g.setColour (p.colour.withAlpha (sel ? 0.55f : 0.30f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (sel ? Pal::text() : p.colour.withAlpha (0.8f));
                g.drawRoundedRectangle (r, 4.0f, sel ? 1.6f : 1.0f);
                drawCurve (g, p, n, true);
                if (n.edited && std::abs (n.centreShift()) > 0.005) drawCurve (g, p, n, false);
            }
        }
        if (playhead >= viewStart && playhead <= viewEnd)
        {
            g.setColour (Pal::text().withAlpha (0.8f));
            g.drawVerticalLine ((int) xOf (playhead), 0.0f, (float) getHeight());
        }
        if (! box.isEmpty())
        {
            g.setColour (Pal::yellow().withAlpha (0.15f));
            g.fillRect (box);
            g.setColour (Pal::yellow());
            g.drawRect (box, 1.0f);
        }
        if (panel.pieces.empty())
        {
            g.setColour (Pal::muted());
            g.setFont (juce::FontOptions (14.0f));
            g.drawText ("Pick a vocal track or an audio clip, then press Tune on its header or Ctrl+Shift+T.",
                        getLocalBounds().withTrimmedLeft (keysWidth), juce::Justification::centred);
        }
    }

    /** The sung pitch inside a note: tuned (bright, thin), or the original (faint). */
    void drawCurve (juce::Graphics& g, const Piece& p, const pitch::Note& n, bool tuned)
    {
        const auto& c = p.analysis->curve;
        juce::Path path;
        bool open = false;
        const int step = juce::jmax (1, (int) ((double) (viewEnd - viewStart) / juce::jmax (1, getWidth()) / c.hop));
        for (size_t i = 0; i < c.f0Hz.size(); i += (size_t) step)
        {
            const auto t = c.frameTime (i);
            if (t < n.start || t >= n.end()) { if (t >= n.end()) break; continue; }
            const auto tl = p.toTimeline (t);
            if (tl < p.visFrom || tl >= p.visTo || c.f0Hz[i] <= 0.0f) { open = false; continue; }
            double m = tuner::hzToMidi (c.f0Hz[i]);
            if (tuned) m += p.plan.centsAt ((double) t) / 100.0;
            const juce::Point<float> pt (xOf (tl), yOf (m));
            if (! open) path.startNewSubPath (pt); else path.lineTo (pt);
            open = true;
        }
        g.setColour (tuned ? Pal::text().withAlpha (0.9f) : Pal::text().withAlpha (0.28f));
        g.strokePath (path, juce::PathStrokeType (tuned ? 1.3f : 1.0f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        panel.grabKeyboardFocus();
        dragged = false;
        downAt = e.position;
        box = {};
        const auto hit = noteAt (e.position);
        if (hit.piece == nullptr)
        {
            if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) panel.selection.clear();
            boxing = true;
            panel.repaint();
            return;
        }
        boxing = false;
        const NoteRef ref { hit.piece->clipId, hit.piece->notes[(size_t) hit.index].start };
        if (panel.splitTool && ! e.mods.isAltDown())
        {
            panel.splitAt (ref, tOf (e.position.x));
            grabbed = {};
            return;
        }
        if (e.mods.isCommandDown())
        {
            if (panel.selection.count (ref) != 0) panel.selection.erase (ref); else panel.selection.insert (ref);
        }
        else if (e.mods.isShiftDown()) panel.selection.insert (ref);
        else if (panel.selection.count (ref) == 0) panel.selection = { ref };
        grabbed = ref;
        // What the drag starts from: each clip's edits and notes as they are now.
        dragFrom.clear();
        for (auto& p : panel.pieces) dragFrom[p.clipId] = { p.edits, p.notes };
        panel.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 3 && ! dragged) return;
        if (boxing)
        {
            box = juce::Rectangle<float> (downAt, e.position);
            std::set<NoteRef> inside;
            for (auto& p : panel.pieces)
                for (auto& n : p.notes)
                    if (box.intersects (blobFor (p, n))) inside.insert ({ p.clipId, n.start });
            if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) panel.selection = inside;
            else for (auto& r : inside) panel.selection.insert (r);
            panel.repaint();
            return;
        }
        if (grabbed.clipId.isEmpty()) return;
        auto& doc = panel.state.getDocument();
        if (! dragged) { doc.beginGesture (e.mods.isAltDown() ? "Move notes (cents)" : "Move notes"); dragged = true; }
        const double dSemis = (downAt.y - e.position.y) / rowHeight;
        std::map<juce::String, PitchEdits> next;
        for (auto& [clip, idx] : panel.selectedByClip())
        {
            auto it = dragFrom.find (clip);
            if (it == dragFrom.end()) continue;
            // Indices into the notes as they were when the drag began.
            std::vector<int> from;
            for (int i = 0; i < (int) it->second.second.size(); ++i)
                if (panel.selection.count ({ clip, it->second.second[(size_t) i].start }) != 0) from.push_back (i);
            juce::ignoreUnused (idx);
            next[clip] = dragTo (it->second.first, it->second.second, from, dSemis, panel.keepInKey, e.mods.isAltDown(), panel.key());
        }
        panel.apply (next, "Move notes");
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged) panel.state.getDocument().endGesture();
        else if (! boxing && grabbed.clipId.isNotEmpty() && e.mods.isAltDown())
            panel.splitAt (grabbed, tOf (e.position.x));   // Alt-click splits (Alt-drag moves in cents)
        dragged = boxing = false;
        grabbed = {};
        box = {};
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto hit = noteAt (e.position);
        if (hit.piece != nullptr)
            panel.correctFully ({ hit.piece->clipId, hit.piece->notes[(size_t) hit.index].start });
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto hit = noteAt (e.position);
        juce::String tip;
        if (hit.piece != nullptr)
        {
            const auto& n = hit.piece->notes[(size_t) hit.index];
            tip = noteName (n.sung) + " " + centsText (100.0 * ((double) n.sung - n.nearest())) + " as sung";
            if (n.edited) tip << ", now " << noteName (n.tunedCentre()) << " " << centsText (100.0 * (n.tunedCentre() - std::round (n.tunedCentre())));
        }
        if (tip != hover) { hover = tip; if (panel.onMessage && tip.isNotEmpty()) panel.onMessage (tip); }
        setMouseCursor (panel.splitTool && hit.piece != nullptr ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown())
        {
            // Zoom in time around the mouse.
            const auto at = tOf (e.position.x);
            const double f = w.deltaY > 0 ? 0.8 : 1.25;
            viewStart = at - (juce::int64) ((double) (at - viewStart) * f);
            viewEnd = at + (juce::int64) ((double) (viewEnd - at) * f);
        }
        else if (e.mods.isShiftDown())
        {
            const auto span = viewEnd - viewStart;
            const auto d = (juce::int64) (-(w.deltaY != 0 ? w.deltaY : w.deltaX) * 0.25f * (float) span);
            viewStart += d;
            viewEnd += d;
        }
        else if (e.mods.isAltDown())
        {
            rowHeight = juce::jlimit (6.0f, 30.0f, rowHeight * (w.deltaY > 0 ? 1.15f : 0.87f));
        }
        else
        {
            topNote += w.deltaY > 0 ? 2.0 : -2.0;
        }
        repaint();
    }

private:
    PitchPanel& panel;
    juce::Point<float> downAt;
    juce::Rectangle<float> box;
    bool dragged = false, boxing = false;
    NoteRef grabbed;
    std::map<juce::String, std::pair<PitchEdits, std::vector<pitch::Note>>> dragFrom;
    juce::String hover;
};

//==============================================================================
/** The selected note's readout and its own Correct / Drift / Formant / Transition. */
class PitchPanel::Inspector final : public juce::Component
{
public:
    explicit Inspector (PitchPanel& p) : panel (p)
    {
        auto setUp = [this] (juce::Slider& s, double lo, double hi, double step, const juce::String& suffix, Param which)
        {
            s.setSliderStyle (juce::Slider::LinearBar);
            s.setRange (lo, hi, step);
            s.setTextValueSuffix (suffix);
            s.onDragStart = [this] { panel.state.getDocument().beginGesture ("Note settings"); };
            s.onDragEnd = [this] { panel.state.getDocument().endGesture(); };
            s.onValueChange = [this, &s, which]
            {
                if (updating) return;
                const double v = which == Param::correct || which == Param::drift ? s.getValue() / 100.0 : s.getValue();
                panel.setParamOnSelection (which, v);
            };
            addAndMakeVisible (s);
        };
        setUp (correct, 0.0, 100.0, 1.0, " %", Param::correct);
        setUp (drift, 0.0, 100.0, 1.0, " %", Param::drift);
        setUp (formant, -6.0, 6.0, 0.1, " st", Param::formant);
        setUp (transition, 0.0, 120.0, 1.0, " ms", Param::transition);
        correct.setTooltip ("Correct: how far this note is pulled onto the pitch (100 % = right on it)");
        drift.setTooltip ("Drift: flattens slow wandering inside the note but keeps vibrato (0 % keeps it as sung)");
        formant.setTooltip ("Formant: moves the vowel colour without moving the pitch, in semitones");
        transition.setTooltip ("Transition: how long the glide into this note takes");
    }

    void update()
    {
        const pitch::Note* n = nullptr;
        for (auto& p : panel.pieces)
            for (auto& note : p.notes)
                if (n == nullptr && panel.selection.count ({ p.clipId, note.start }) != 0) n = &note;
        const bool any = n != nullptr;
        for (auto* s : { &correct, &drift, &formant, &transition }) s->setEnabled (any);
        updating = true;
        if (any)
        {
            correct.setValue (100.0 * n->edit.correct, juce::dontSendNotification);
            drift.setValue (100.0 * n->edit.drift, juce::dontSendNotification);
            formant.setValue (n->edit.formant, juce::dontSendNotification);
            transition.setValue (n->edit.transitionMs >= 0.0 ? n->edit.transitionMs : defaultTransitionMs, juce::dontSendNotification);
            noteText = noteName (n->sung) + " (" + centsText (100.0 * ((double) n->sung - n->nearest())) + ")";
            if (n->edited) noteText << "  ->  " << noteName (n->tunedCentre());
        }
        else
        {
            noteText = panel.selection.empty() ? "No note selected" : "";
        }
        updating = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::surface());
        g.setColour (Pal::outline());
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.setColour (Pal::text());
        g.drawText (title, 10, 6, getWidth() - 20, 18, juce::Justification::centredLeft, true);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (Pal::muted());
        g.drawText ("Selected note", 10, 28, getWidth() - 20, 16, juce::Justification::centredLeft);
        g.setColour (Pal::text());
        g.drawText (noteText, 10, 44, getWidth() - 20, 16, juce::Justification::centredLeft, true);
        g.setColour (Pal::muted());
        const char* names[] { "Correct", "Drift", "Formant", "Transition" };
        for (int i = 0; i < 4; ++i)
            g.drawText (names[i], 10, 68 + i * 30, 70, 22, juce::Justification::centredLeft);
    }

    void resized() override
    {
        int y = 68;
        for (auto* s : { &correct, &drift, &formant, &transition })
        {
            s->setBounds (80, y, getWidth() - 90, 22);
            y += 30;
        }
    }

    juce::String title;

private:
    PitchPanel& panel;
    juce::Slider correct, drift, formant, transition;
    juce::String noteText;
    bool updating = false;
};

//==============================================================================
PitchPanel::PitchPanel (TimelineState& s, PitchAnalyses& a) : state (s), analyses (a)
{
    canvas = std::make_unique<Canvas> (*this);
    inspector = std::make_unique<Inspector> (*this);
    addAndMakeVisible (*canvas);
    addAndMakeVisible (*inspector);
    setWantsKeyboardFocus (true);

    for (auto* b : { &selectTool, &splitToolButton, &keyLabel, &keepButton, &tuneButton, &resetButton, &showButton })
        addAndMakeVisible (*b);
    selectTool.setClickingTogglesState (false);
    splitToolButton.setClickingTogglesState (false);
    selectTool.onClick = [this] { splitTool = false; updateToolbar(); };
    splitToolButton.onClick = [this] { splitTool = true; updateToolbar(); };
    keyLabel.setEnabled (false);
    keepButton.setClickingTogglesState (true);
    keepButton.setToggleState (keepInKey, juce::dontSendNotification);
    keepButton.onClick = [this] { keepInKey = keepButton.getToggleState(); };
    selectTool.setTooltip ("Select tool: click or drag notes to select and move them");
    splitToolButton.setTooltip ("Split tool: click a note to split it in two (Alt-click with Select does it too; J joins)");
    keyLabel.setTooltip ("The song key, set in the transport bar");
    keepButton.setTooltip ("Keep in key: moved notes land on the song key's notes");
    showButton.setTooltip ("Which to tune: the comp or one take");
    correctSlider.setTooltip ("Correct for Tune selected: how far notes are pulled onto the pitch");
    driftSlider.setTooltip ("Drift for Tune selected: flattens slow wandering, keeps vibrato");
    tuneButton.setTooltip ("Ctrl+T: the Correct and Drift amounts on the selected notes, or on every note");
    tuneButton.onClick = [this] { tuneSelected(); };
    resetButton.setTooltip ("Back to as sung: the selected notes, or the whole clip");
    resetButton.onClick = [this] { resetSelected(); };
    showButton.onClick = [this]
    {
        auto t = state.getDocument().getSong().findTrack (trackId);
        if (! t.isValid() || t.getType() != TrackType::vocal) return;
        juce::PopupMenu m;
        m.addItem (1, "Comp", true, takeId.isEmpty());
        int i = 2;
        for (auto& take : t.getTakes())
            m.addItem (i++, take.getName().isNotEmpty() ? take.getName() : "Take " + juce::String (i - 2 + 1), true, takeId == take.getId());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (showButton), [this, t] (int r)
        {
            if (r <= 0) return;
            const auto takes = t.getTakes();
            openTrack (trackId, r == 1 ? juce::String() : takes[(size_t) (r - 2)].getId());
        });
    };

    rangeBox.addItemList ({ "Voice: Low", "Voice: Mid", "Voice: High" }, 1);
    rangeBox.setSelectedItemIndex (1, juce::dontSendNotification);
    rangeBox.setTooltip ("VPitch's voice range: changing it analyses the clip again");
    rangeBox.onChange = [this] { setVoiceRange ((VoiceRange) rangeBox.getSelectedItemIndex()); };
    addAndMakeVisible (rangeBox);

    for (auto* sl : { &correctSlider, &driftSlider })
    {
        sl->setSliderStyle (juce::Slider::LinearBar);
        sl->setRange (0.0, 100.0, 1.0);
        sl->setTextValueSuffix (" %");
        addAndMakeVisible (*sl);
    }
    correctSlider.setValue (100.0 * toolbarCorrect, juce::dontSendNotification);
    driftSlider.setValue (100.0 * toolbarDrift, juce::dontSendNotification);
    correctSlider.onValueChange = [this] { toolbarCorrect = correctSlider.getValue() / 100.0; };
    driftSlider.onValueChange = [this] { toolbarDrift = driftSlider.getValue() / 100.0; };
    for (auto* l : { &correctLabel, &driftLabel })
    {
        l->setColour (juce::Label::textColourId, Pal::muted());
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (*l);
    }
    updateToolbar();
}

PitchPanel::~PitchPanel() = default;

patterns::SongKey PitchPanel::key() const
{
    return patterns::SongKey::of (state.getDocument().getSong());
}

void PitchPanel::openTrack (const juce::String& t, const juce::String& take)
{
    trackId = t;
    takeId = take;
    clipId = {};
    selection.clear();
    gather();
    canvas->frame();
}

void PitchPanel::openClip (const juce::String& c)
{
    // A clip on a vocal track's take lane opens that take; anything else opens the clip alone.
    auto node = state.getDocument().getSong().findById (c);
    if (node.getParent().getParent().hasType (NodeType::Take))
    {
        auto track = node.getParent().getParent().getParent().getParent();
        openTrack (track[P::id].toString(), node.getParent().getParent()[P::id].toString());
        return;
    }
    trackId = {};
    takeId = {};
    clipId = c;
    selection.clear();
    gather();
    canvas->frame();
}

bool PitchPanel::openSelection()
{
    auto song = state.getDocument().getSong();
    for (auto& id : state.selectedClips)
    {
        Clip c (song.findById (id));
        if (c.isValid() && c.getKind() == ClipKind::audio) { openClip (id); return true; }
    }
    for (auto& id : state.selectedTracks)
        if (auto t = song.findTrack (id); t.isValid() && t.getType() == TrackType::vocal) { openTrack (id); return true; }
    for (auto& t : song.getTracks())
        if (t.getType() == TrackType::vocal && ! t.getTakes().empty()) { openTrack (t.getId()); return true; }
    return false;
}

void PitchPanel::gather()
{
    pieces.clear();
    waiting = false;
    auto& doc = state.getDocument();
    auto song = doc.getSong();
    const auto map = song.getTempoMap();
    juce::File folder = analyses.getSongFolder();

    auto addClip = [&] (const Clip& clip, juce::int64 from, juce::int64 to, juce::Colour colour, const juce::String& label)
    {
        if (! clip.isValid() || clip.getKind() != ClipKind::audio) return;
        Piece p;
        p.clipId = clip.getId();
        p.label = label;
        p.colour = colour;
        p.clipStart = clip.getStartSamples (map);
        p.fileOffset = clip.getOffset();
        p.visFrom = juce::jmax (from, p.clipStart);
        p.visTo = juce::jmin (to, p.clipStart + clip.getLength());
        if (p.visTo <= p.visFrom) return;
        p.edits = PitchEdits::fromVar (clip.getPitch());
        auto af = song.findAudioFile (clip.getSource());
        if (af.isValid() && ! af.isMissing() && folder != juce::File())
        {
            p.analysis = analyses.get (folder.getChildFile (af.getFile()), af.getHash(), p.edits.range, true, true);
            p.progress = p.analysis != nullptr ? 1.0 : analyses.progress (af.getHash(), p.edits.range);
            if (p.progress < 0.0 && p.analysis == nullptr && ! af.isMissing()) p.progress = 0.0;
        }
        if (p.analysis != nullptr)
        {
            // Only the notes that sound in the window shown.
            for (auto& n : notesFor (p.analysis->curve, p.analysis->notes, p.edits))
                if (p.toTimeline (n.end()) > p.visFrom && p.toTimeline (n.start) < p.visTo)
                    p.notes.push_back (n);
            p.plan = buildPlan (p.analysis->curve, notesFor (p.analysis->curve, p.analysis->notes, p.edits));
        }
        else
        {
            waiting = waiting || p.progress >= 0.0;
        }
        pieces.push_back (std::move (p));
    };

    juce::String title;
    if (clipId.isNotEmpty())
    {
        Clip c (song.findById (clipId));
        if (! c.isValid()) clipId = {};
        else
        {
            auto track = Track (c.state.getParent().getParent().getParent().getParent());
            title = (track.isValid() ? track.getName() + "  " : juce::String()) + c.getName();
            addClip (c, std::numeric_limits<juce::int64>::min() / 4, std::numeric_limits<juce::int64>::max() / 4,
                     colourFromHex (track.isValid() ? track.getColour() : juce::String()), title);
        }
    }
    else if (auto t = song.findTrack (trackId); t.isValid() && t.getType() == TrackType::vocal)
    {
        title = t.getName();
        const auto takes = t.getTakes();
        auto takeLabel = [&] (const Take& tk)
        {
            for (size_t i = 0; i < takes.size(); ++i)
                if (takes[i].getId() == tk.getId()) return tk.getName().isNotEmpty() ? tk.getName() : "T" + juce::String ((int) i + 1);
            return juce::String();
        };
        if (takeId.isNotEmpty())
        {
            Take tk (song.findById (takeId));
            if (tk.isValid())
            {
                title << "  " << takeLabel (tk);
                for (auto& c : tk.getClips())
                    addClip (c, std::numeric_limits<juce::int64>::min() / 4, std::numeric_limits<juce::int64>::max() / 4,
                             colourFromHex (tk.getColour()), takeLabel (tk));
            }
            else takeId = {};
        }
        if (takeId.isEmpty())
        {
            title << "  comp";
            for (auto& seg : t.getComp())
            {
                Take tk (song.findById (seg.take));
                if (! tk.isValid()) continue;
                for (auto& c : tk.getClips())
                    addClip (c, seg.start, seg.end(), colourFromHex (tk.getColour()), takeLabel (tk));
            }
        }
    }
    else
    {
        trackId = {};
    }

    // Drop selected notes that are gone.
    std::set<NoteRef> still;
    for (auto& p : pieces)
        for (auto& n : p.notes)
            if (selection.count ({ p.clipId, n.start }) != 0) still.insert ({ p.clipId, n.start });
    selection = still;

    inspector->title = title.isNotEmpty() ? title : "Pitch";
    if (! pieces.empty())
        rangeBox.setSelectedItemIndex ((int) pieces.front().edits.range, juce::dontSendNotification);
    showButton.setButtonText (takeId.isNotEmpty() ? "Show: " + title.fromLastOccurrenceOf ("  ", false, false) : "Show: Comp");
    showButton.setVisible (trackId.isNotEmpty());
    keyLabel.setButtonText ("Key: " + key().name());
    inspector->update();
    if (waiting) startTimer (250); else stopTimer();
    repaint();
}

void PitchPanel::timerCallback()
{
    if (! isShowing()) return;
    const bool wasEmpty = std::all_of (pieces.begin(), pieces.end(), [] (auto& p) { return p.notes.empty(); });
    gather();
    if (wasEmpty) canvas->frame();
}

void PitchPanel::analysesChanged()
{
    if (pieces.empty()) return;
    const bool wasEmpty = std::all_of (pieces.begin(), pieces.end(), [] (auto& p) { return p.notes.empty(); });
    gather();
    if (wasEmpty) canvas->frame();
}

void PitchPanel::refresh()
{
    gather();
}

void PitchPanel::playheadMoved()
{
    const auto p = state.getTransport().getPositionSamples();
    if (p != canvas->playhead)
    {
        canvas->playhead = p;
        canvas->repaint();
    }
}

const PitchPanel::Piece* PitchPanel::pieceFor (const juce::String& c) const
{
    for (auto& p : pieces)
        if (p.clipId == c) return &p;
    return nullptr;
}

std::map<juce::String, std::vector<int>> PitchPanel::selectedByClip() const
{
    std::map<juce::String, std::vector<int>> out;
    for (auto& p : pieces)
        for (int i = 0; i < (int) p.notes.size(); ++i)
            if (selection.count ({ p.clipId, p.notes[(size_t) i].start }) != 0)
                out[p.clipId].push_back (i);
    return out;
}

void PitchPanel::apply (const std::map<juce::String, PitchEdits>& next, const juce::String& what)
{
    auto& doc = state.getDocument();
    SongEditor ed (doc);
    const bool own = ! doc.isInGesture() && next.size() > 1;
    if (own) doc.beginGesture (what);
    for (auto& [clip, edits] : next)
    {
        const auto v = edits.toVar();
        ed.setClipPitch (clip, v.isVoid() ? juce::var (new juce::DynamicObject()) : v, what);
    }
    if (own) doc.endGesture();
    // Notes keep their place in the selection: a moved note keeps its start.
    gather();
}

void PitchPanel::tuneSelected()
{
    std::map<juce::String, PitchEdits> next;
    if (selection.empty())
    {
        for (auto& p : pieces)
            if (! p.notes.empty())
            {
                std::vector<int> all;
                for (int i = 0; i < (int) p.notes.size(); ++i) all.push_back (i);
                next[p.clipId] = tune (p.edits, p.notes, all, toolbarCorrect, toolbarDrift);
            }
    }
    else
    {
        for (auto& [clip, idx] : selectedByClip())
            if (auto* p = pieceFor (clip)) next[clip] = tune (p->edits, p->notes, idx, toolbarCorrect, toolbarDrift);
    }
    apply (next, "Tune selected");
    if (onMessage) onMessage ("Tuned " + juce::String (selection.empty() ? "every note" : "the selected notes")
                              + ": Correct " + juce::String ((int) std::lround (100 * toolbarCorrect)) + " %, Drift "
                              + juce::String ((int) std::lround (100 * toolbarDrift)) + " %");
}

void PitchPanel::resetSelected()
{
    std::map<juce::String, PitchEdits> next;
    for (auto& p : pieces)
    {
        if (selection.empty()) { if (! p.edits.notes.empty()) next[p.clipId] = reset (p.edits, p.notes, {}); continue; }
        auto sel = selectedByClip();
        if (auto it = sel.find (p.clipId); it != sel.end()) next[p.clipId] = reset (p.edits, p.notes, it->second);
    }
    apply (next, "Reset pitch");
}

void PitchPanel::moveSelected (int steps)
{
    std::map<juce::String, PitchEdits> next;
    for (auto& [clip, idx] : selectedByClip())
        if (auto* p = pieceFor (clip)) next[clip] = moveBySteps (p->edits, p->notes, idx, steps, keepInKey, key());
    apply (next, "Move notes");
}

void PitchPanel::moveSelectedCents (double cents)
{
    std::map<juce::String, PitchEdits> next;
    for (auto& [clip, idx] : selectedByClip())
        if (auto* p = pieceFor (clip)) next[clip] = moveCents (p->edits, p->notes, idx, cents);
    apply (next, "Move notes (cents)");
}

void PitchPanel::joinSelected()
{
    for (auto& [clip, idx] : selectedByClip())
    {
        if (idx.size() != 2) continue;
        auto* p = pieceFor (clip);
        if (p == nullptr) continue;
        auto e = join (p->edits, p->notes, idx[0], idx[1]);
        if (e == p->edits) { if (onMessage) onMessage ("Only two touching notes join"); return; }
        const auto start = p->notes[(size_t) idx[0]].start;
        apply ({ { clip, e } }, "Join notes");
        selection = { { clip, start } };
        inspector->update();
        return;
    }
    if (onMessage) onMessage ("Select two touching notes, then press J to join them");
}

void PitchPanel::splitAt (const NoteRef& ref, juce::int64 timelineSample)
{
    auto* p = pieceFor (ref.clipId);
    if (p == nullptr) return;
    for (int i = 0; i < (int) p->notes.size(); ++i)
        if (p->notes[(size_t) i].start == ref.start)
        {
            auto e = split (p->edits, p->notes, i, p->toFile (timelineSample));
            if (e == p->edits) return;
            const auto clip = ref.clipId;
            apply ({ { clip, e } }, "Split note");
            return;
        }
}

void PitchPanel::correctFully (const NoteRef& ref)
{
    auto* p = pieceFor (ref.clipId);
    if (p == nullptr) return;
    for (int i = 0; i < (int) p->notes.size(); ++i)
        if (p->notes[(size_t) i].start == ref.start)
            apply ({ { ref.clipId, setParam (p->edits, p->notes, { i }, Param::correct, 1.0) } }, "Correct note");
}

void PitchPanel::setVoiceRange (VoiceRange r)
{
    std::map<juce::String, PitchEdits> next;
    for (auto& p : pieces)
    {
        if (p.edits.range == r) continue;
        auto e = p.edits;
        e.range = r;
        next[p.clipId] = e;
    }
    apply (next, "Voice range");
}

void PitchPanel::setParamOnSelection (Param which, double value)
{
    std::map<juce::String, PitchEdits> next;
    for (auto& [clip, idx] : selectedByClip())
        if (auto* p = pieceFor (clip)) next[clip] = setParam (p->edits, p->notes, idx, which, value);
    apply (next, "Note settings");
}

void PitchPanel::selectAll()
{
    selection.clear();
    for (auto& p : pieces)
        for (auto& n : p.notes) selection.insert ({ p.clipId, n.start });
    inspector->update();
    repaint();
}

bool PitchPanel::keyPressed (const juce::KeyPress& k)
{
    const auto m = k.getModifiers();
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const int dir = code == juce::KeyPress::upKey ? 1 : -1;
        if (selection.empty()) return false;
        if (m.isCommandDown()) moveSelectedCents (10.0 * dir); else moveSelected (dir);
        return true;
    }
    if (k == juce::KeyPress ('j') || k == juce::KeyPress ('J')) { joinSelected(); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { selectAll(); return true; }
    if (k == juce::KeyPress ('t', juce::ModifierKeys::commandModifier, 0)) { tuneSelected(); return true; }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        if (selection.empty()) return false;
        resetSelected();
        return true;
    }
    if (code == juce::KeyPress::escapeKey && ! selection.empty()) { selection.clear(); inspector->update(); repaint(); return true; }
    return false;
}

void PitchPanel::updateToolbar()
{
    selectTool.setToggleState (! splitTool, juce::dontSendNotification);
    splitToolButton.setToggleState (splitTool, juce::dontSendNotification);
}

void PitchPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.drawHorizontalLine (toolbarHeight - 1, 0.0f, (float) getWidth());
}

void PitchPanel::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (toolbarHeight).reduced (8, 7);
    auto place = [&] (juce::Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (6); };
    place (selectTool, selectTool.idealWidth());
    place (splitToolButton, splitToolButton.idealWidth());
    bar.removeFromLeft (8);
    place (keyLabel, keyLabel.idealWidth() + 30);
    place (keepButton, keepButton.idealWidth());
    place (rangeBox, 120);
    place (correctLabel, 52);
    place (correctSlider, 90);
    place (driftLabel, 40);
    place (driftSlider, 90);
    place (tuneButton, tuneButton.idealWidth());
    place (resetButton, resetButton.idealWidth());
    if (showButton.isVisible()) place (showButton, juce::jmax (110, showButton.idealWidth()));
    inspector->setBounds (r.removeFromLeft (inspectorWidth));
    canvas->setBounds (r);
}
} // namespace campus
