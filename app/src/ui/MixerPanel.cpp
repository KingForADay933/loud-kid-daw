// LKA Campus mixer panel. AGPLv3.
#include "MixerPanel.h"
#include "NameBox.h"
#include "BuiltinInserts.h"
#include "Ducker.h"
#include "EffectEditor.h"
#include "Bass808.h"
#include "PluginHost.h"
#include "PluginKeyHook.h"
#include "PluginPicker.h"
#include "Vst3Insert.h"
#include "Tips.h"
#include <cmath>
#include <map>

namespace campus
{
using namespace mixer;

namespace
{
constexpr int instrumentArrowWidth = 22;   // the instrument slot's change arrow
juce::Font font (float size, bool bold = false) { return lkc::Fonts::body (size, bold); }

float gainToMeterPos (float gain)
{
    // Meters share the fader's scale so a strip reads straight across (0 dBFS at 0.8).
    const double db = juce::Decibels::gainToDecibels ((double) gain, -100.0);
    return (float) dbToFaderPos (db <= -100.0 ? -std::numeric_limits<double>::infinity() : juce::jmin (db, faderMaxDb));
}

/** Hover tips for Duck's and 808's knobs (by parameter id). Double-click resets any of them. */
juce::String knobTip (const juce::String& id, bool isKnob = true)
{
    static const std::map<juce::String, juce::String> tips {
        { "threshold", "Threshold: how loud the sidechain must get before this strip ducks" },
        { "ratio",     "Ratio: how hard it ducks once past the threshold" },
        { "attack",    "Attack: how fast it ducks when the sidechain hits" },
        { "release",   "Release: how fast it comes back up after" },
        { "depth",     "Depth: the most it will duck, however loud the sidechain" },
        { "level",     "Level: the 808's volume" },
        { "length",    "Length: how long a note rings, to silence" },
        { "glide",     "Glide: how long a slide takes to reach the next note" },
        { "punch",     "Punch: how far the pitch drops at each hit, in semitones" },
        { "punchTime", "Punch time: how fast that drop settles" },
        { "drive",     "Drive: distortion, for an 808 that cuts through on small speakers" },
        { "tone",      "Tone: a low-pass filter; lower is rounder, higher is brighter" },
        { "velocity",  "Velocity: how much harder hits play louder (0 % = all the same)" },
        { "cut",       "Cut at note end: stop at the note's end instead of ringing out" },
    };
    auto it = tips.find (id);
    if (it == tips.end()) return {};
    return isKnob ? it->second + ". Double-click resets it." : it->second;
}

/** Gesture helper: one undo step per drag (fader, pan, send). */
struct GestureScope
{
    SongDocument* doc = nullptr;
    void begin (SongDocument& d, const juce::String& name) { end(); doc = &d; d.beginGesture (name); }
    void end() { if (doc != nullptr) { doc->endGesture(); doc = nullptr; } }
};
} // namespace

// ================================================================================================
// Plug-in windows: the product's own editor (VStrip, Assembly, Honor Roll) or Duck's small panel.

class MixerPanel::DuckEditor final : public juce::Component, private juce::Timer
{
public:
    DuckEditor (MixerPanel& p, std::shared_ptr<Ducker> d, juce::String insert)
        : panel (p), duck (std::move (d)), insertId (std::move (insert))
    {
        for (auto& par : Ducker::params())
        {
            auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            s->setRange (par.min, par.max, par.max - par.min > 100 ? 1.0 : 0.1);
            if (juce::String (par.id) == "attack" || juce::String (par.id) == "release") s->setSkewFactorFromMidPoint (par.id[0] == 'a' ? 5.0 : 150.0);
            s->setTextValueSuffix (juce::String (" ") + par.unit);
            s->setValue (duck->getParameter (par.id), juce::dontSendNotification);
            s->setDoubleClickReturnValue (true, par.def);
            const juce::String id (par.id);
            s->setTooltip (knobTip (id));
            s->onDragStart = [this] { panel.doc().beginGesture ("Duck"); };
            s->onDragEnd = [this] { panel.doc().endGesture(); };
            s->onValueChange = [this, id, sl = s.get()]
            {
                auto [trackId, slot] = locateInsert (panel.doc().getSong(), insertId);
                if (trackId.isNotEmpty()) SongEditor (panel.doc()).setInsertParam (trackId, slot, id, sl->getValue());
            };
            addAndMakeVisible (*s);
            sliders.push_back (std::move (s));
        }
        setSize (440, 190);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg());
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (26);
        g.setColour (Pal::text());
        g.setFont (font (16.0f, true));
        g.drawText ("Duck", top.removeFromLeft (60), juce::Justification::centredLeft);
        g.setColour (Pal::muted());
        g.setFont (font (12.0f));
        g.drawText ("Sidechain compressor: ducks this strip under the strips sidechained to it",
                    top, juce::Justification::centredLeft, true);
        // Gain reduction meter along the bottom.
        auto m = getLocalBounds().reduced (12).removeFromBottom (8).toFloat();
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (m, 3.0f);
        const float w = juce::jlimit (0.0f, 1.0f, -shownReduction / 24.0f);
        g.setColour (Pal::tangerine());
        g.fillRoundedRectangle (m.withWidth (m.getWidth() * w), 3.0f);
        auto& ps = Ducker::params();
        for (size_t i = 0; i < sliders.size(); ++i)
        {
            g.setColour (Pal::muted());
            g.setFont (font (11.0f, true));
            g.drawText (ps[i].name, sliders[i]->getBounds().withHeight (14).translated (0, -14), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        r.removeFromTop (44);
        r.removeFromBottom (14);
        const int w = r.getWidth() / (int) sliders.size();
        for (auto& s : sliders)
            s->setBounds (r.removeFromLeft (w).reduced (4, 0));
    }

private:
    void timerCallback() override
    {
        const float r = duck->takeReductionDb();
        shownReduction = juce::jmin (r, shownReduction * 0.8f);
        // Follow undo and redo.
        auto& ps = Ducker::params();
        for (size_t i = 0; i < sliders.size(); ++i)
            if (! sliders[i]->isMouseButtonDown())
                sliders[i]->setValue (duck->getParameter (ps[i].id), juce::dontSendNotification);
        repaint (getLocalBounds().removeFromBottom (24));
    }

    MixerPanel& panel;
    std::shared_ptr<Ducker> duck;
    juce::String insertId;
    std::vector<std::unique_ptr<juce::Slider>> sliders;
    float shownReduction = 0.0f;
};

/** 808's panel: eight knobs and a "Cut at note end" switch, saved in the instrument's params. */
class MixerPanel::Bass808Editor final : public juce::Component, private juce::Timer
{
public:
    Bass808Editor (MixerPanel& p, std::shared_ptr<Bass808> b, juce::String track)
        : panel (p), bass (std::move (b)), trackId (std::move (track))
    {
        const auto& ps = Bass808::params();
        for (int i = 0; i < Bass808::numParams; ++i)
        {
            const auto& par = ps[(size_t) i];
            const juce::String id (par.id);
            if (i == Bass808::cut)
            {
                cut.setButtonText (par.name);
                cut.setTooltip (knobTip (id, false));
                cut.setToggleState (bass->getParameter (id) >= 0.5, juce::dontSendNotification);
                cut.onClick = [this, id] { SongEditor (panel.doc()).setInstrumentParam (trackId, id, cut.getToggleState() ? 1.0 : 0.0); };
                addAndMakeVisible (cut);
                continue;
            }
            auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            const double span = par.max - par.min;
            s->setRange (par.min, par.max, span >= 1000 ? 1.0 : span >= 50 ? 1.0 : 0.1);
            if (i == Bass808::length) s->setSkewFactorFromMidPoint (1000.0);
            if (i == Bass808::glide) s->setSkewFactorFromMidPoint (100.0);
            if (i == Bass808::punchTime) s->setSkewFactorFromMidPoint (40.0);
            if (i == Bass808::tone) s->setSkewFactorFromMidPoint (1500.0);
            s->setTextValueSuffix (juce::String (" ") + par.unit);
            s->setValue (bass->getParameter (id), juce::dontSendNotification);
            s->setDoubleClickReturnValue (true, par.def);
            s->setTooltip (knobTip (id));
            s->onDragStart = [this] { panel.doc().beginGesture ("808"); };
            s->onDragEnd = [this] { panel.doc().endGesture(); };
            s->onValueChange = [this, id, sl = s.get()] { SongEditor (panel.doc()).setInstrumentParam (trackId, id, sl->getValue()); };
            addAndMakeVisible (*s);
            knobs.push_back ({ i, std::move (s) });
        }
        setSize (560, 220);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg());
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (26);
        g.setColour (Pal::text());
        g.setFont (font (16.0f, true));
        g.drawText ("808", top.removeFromLeft (44), juce::Justification::centredLeft);
        g.setColour (Pal::muted());
        g.setFont (font (12.0f));
        const double p = bass->currentPitch();
        g.drawText (p >= 0 ? "Playing " + noteText (p) : juce::String ("Gliding sub bass: slide a note into the next one to glide"),
                    top, juce::Justification::centredLeft, true);
        const auto& ps = Bass808::params();
        for (auto& k : knobs)
        {
            g.setColour (Pal::muted());
            g.setFont (font (11.0f, true));
            g.drawText (ps[(size_t) k.index].name, k.slider->getBounds().withHeight (14).translated (0, -14), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        r.removeFromTop (44);
        cut.setBounds (r.removeFromBottom (24).removeFromLeft (180));
        r.removeFromBottom (6);
        const int w = r.getWidth() / (int) knobs.size();
        for (auto& k : knobs)
            k.slider->setBounds (r.removeFromLeft (w).reduced (2, 0));
    }

private:
    static juce::String noteText (double pitch)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int n = (int) std::lround (pitch);
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 2);
    }

    void timerCallback() override
    {
        // Follow undo, redo and automation.
        for (auto& k : knobs)
            if (! k.slider->isMouseButtonDown())
                k.slider->setValue (bass->getParameter (Bass808::params()[(size_t) k.index].id), juce::dontSendNotification);
        cut.setToggleState (bass->getParameter ("cut") >= 0.5, juce::dontSendNotification);
        repaint (getLocalBounds().removeFromTop (40));
    }

    struct Knob { int index; std::unique_ptr<juce::Slider> slider; };
    MixerPanel& panel;
    std::shared_ptr<Bass808> bass;
    juce::String trackId;
    std::vector<Knob> knobs;
    juce::ToggleButton cut;
};

/** A plug-in window's content: a header (Pin, Keys) over the plug-in's own editor. The frame
    follows the editor's size, and a resizable editor follows the window's. */
class MixerPanel::PluginFrame final : public juce::Component, private juce::ComponentListener
{
public:
    static constexpr int headerHeight = 30, minWidth = 240;

    explicit PluginFrame (juce::Component* ed) : editor (ed)
    {
        pin.setClickingTogglesState (true);
        pin.setTooltip ("Pin: keep this window open when you click elsewhere in Campus.");
        addAndMakeVisible (pin);
        addAndMakeVisible (keys);
        addAndMakeVisible (*editor);
        editor->addComponentListener (this);
        // Hover tips for Pin, Keys and Campus-made editors; an LKA editor brings its own window.
        tipWindow = tips::windowFor (*this);
        fitToEditor();
    }
    ~PluginFrame() override { editor->removeComponentListener (this); }

    void showKeyTarget (pluginwindow::KeyTarget t)
    {
        keys.setButtonText (pluginwindow::keyButtonText (t));
        keys.setToggleState (t == pluginwindow::KeyTarget::plugin, juce::dontSendNotification);
        keys.setTooltip (pluginwindow::keyButtonTooltip (t));
        resized();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg());
        g.setColour (Pal::surface());
        g.fillRect (getLocalBounds().removeFromTop (headerHeight));
        g.setColour (Pal::outline());
        g.fillRect (0, headerHeight - 1, getWidth(), 1);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto h = r.removeFromTop (headerHeight).reduced (6, 4);
        pin.setBounds (h.removeFromLeft (pin.idealWidth()));
        h.removeFromLeft (6);
        keys.setBounds (h.removeFromLeft (keys.idealWidth()));
        const juce::ScopedValueSetter<bool> s (laying, true);
        if (resizableEditor) editor->setBounds (r);
        else editor->setTopLeftPosition (r.getTopLeft());
    }

    bool resizableEditor = false;
    ChipButton pin { "Pin" }, keys { "Keys: Campus", Pal::tangerine() };
    std::unique_ptr<juce::Component> editor;
    std::unique_ptr<juce::TooltipWindow> tipWindow;

private:
    void fitToEditor() { setSize (juce::jmax (minWidth, editor->getWidth()), editor->getHeight() + headerHeight); }
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && ! laying) fitToEditor();   // the plug-in changed its own size
    }
    bool laying = false;
};

class MixerPanel::PluginWindow final : public juce::DocumentWindow
{
public:
    PluginWindow (const juce::String& title, std::shared_ptr<engine::Processor> p, juce::Component* editor, bool canResize)
        : juce::DocumentWindow (title, Pal::bg(), juce::DocumentWindow::closeButton), processor (std::move (p))
    {
        // Opened by the press that is still going on (an instrument slot opens on mouse-down)?
        openedByThisPress = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown();
        frame = new PluginFrame (editor);
        frame->resizableEditor = canResize;
        frame->pin.onClick = [this] { if (onPinChanged) onPinChanged (frame->pin.getToggleState()); };
        frame->keys.onClick = [this] { if (onKeysClicked) onKeysClicked(); };
        setUsingNativeTitleBar (true);
        setContentOwned (frame, true);
        setResizable (canResize, false);
        setAlwaysOnTop (true);   // Spec 11: plug-in windows float over Campus
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    /** Spec 11: windows reopen where they were (for this run of Campus). */
    void placeAt (std::optional<juce::Point<int>> where) { if (where.has_value()) setTopLeftPosition (*where); }
    ~PluginWindow() override
    {
        if (auto* v = dynamic_cast<plugins::Vst3Insert*> (processor.get()))
            v->onEdited = nullptr;
        if (auto* pi = dynamic_cast<PluginInsert*> (processor.get()))
        {
            pi->onUserChange = nullptr;
            pi->onUserGesture = nullptr;
        }
        clearContentComponent();   // the editor goes before its processor
    }
    void closeButtonPressed() override { if (onClose) onClose(); }

    bool isPinned() const { return frame->pin.getToggleState(); }
    void setPinned (bool p) { frame->pin.setToggleState (p, juce::dontSendNotification); }
    void showKeyTarget (pluginwindow::KeyTarget t) { frame->showKeyTarget (t); }

   #if ! JUCE_WINDOWS
    // Windows uses PluginKeyHook (a VST3 editor's keys never reach JUCE there).
    bool keyPressed (const juce::KeyPress& k) override { return onKey != nullptr && onKey (k); }
    bool keyStateChanged (bool isDown) override { if (! isDown && onKeyUp) onKeyUp(); return false; }
   #endif

    std::shared_ptr<engine::Processor> processor;
    std::function<void()> onClose, onKeysClicked, onKeyUp;
    std::function<void (bool)> onPinChanged;
    std::function<bool (const juce::KeyPress&)> onKey;
    bool openedByThisPress = false;

private:
    PluginFrame* frame = nullptr;   // owned as the content component
};

/** Sees every mouse press in Campus (Desktop listener) for click-away closing. */
struct MixerPanel::ClickAwayListener final : juce::MouseListener
{
    explicit ClickAwayListener (MixerPanel& p) : panel (p) { juce::Desktop::getInstance().addGlobalMouseListener (this); }
    ~ClickAwayListener() override { juce::Desktop::getInstance().removeGlobalMouseListener (this); }
    void mouseDown (const juce::MouseEvent& e) override { panel.pressOnDesktop (e); }
    void mouseUp (const juce::MouseEvent&) override { panel.clickAway.endPress(); }
    MixerPanel& panel;
};

// ================================================================================================
// One channel strip, drawn by hand (Spec 10 table, top to bottom).

class MixerPanel::Strip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Strip (MixerPanel& p, juce::String id) : trackId (std::move (id)), panel (p) {}

    const juce::String trackId;

    Track track() const { return panel.doc().getSong().findTrack (trackId); }
    bool isMaster() const { return track().getType() == TrackType::master; }

    // Automation (Spec 18): every control goes through the writer, and shows what plays.
    AutomationWriter& aw() const { return panel.state.getAutomation(); }
    ParamRef ref (const juce::String& param, const juce::String& insertId = {}) const { return { trackId, param, insertId }; }
    static juce::String sendParam (const juce::String& sendId) { return autom::ParamId::sendPrefix + sendId; }
    double shownFader (const campus::Strip& s) const { return aw().displayValue (ref (autom::ParamId::fader), s.getFaderDb()); }
    double shownPan (const campus::Strip& s) const { return aw().displayValue (ref (autom::ParamId::pan), s.getPan()); }
    double shownSend (const Send& s) const { return aw().displayValue (ref (sendParam (s.getId())), s.getLevelDb()); }
    bool shownMute (const Track& t) const { return aw().displayValue (ref (autom::ParamId::mute), t.isMuted() ? 1.0 : 0.0) > 0.5; }
    bool shownBypass (const Insert& ins) const { return aw().displayValue (ref (autom::ParamId::bypass, ins.getId()), ins.isBypassed() ? 1.0 : 0.0) > 0.5; }
    /** The small dot on a control whose lane has something on it. */
    void laneDot (juce::Graphics& g, const ParamRef& r, juce::Point<float> at) const
    {
        if (! aw().hasLaneData (r)) return;
        g.setColour (Pal::yellow());
        g.fillEllipse (at.x - 2.5f, at.y - 2.5f, 5.0f, 5.0f);
    }

    struct Layout
    {
        juce::Rectangle<int> title, instrument, insertsLabel, sendsLabel, sendsArea, pan, fader, meter, db, buttons, output;
        std::array<juce::Rectangle<int>, insertSlotsPerStrip> slots;
    };

    Layout layout() const
    {
        Layout l;
        auto r = getLocalBounds().reduced (6, 5);
        l.title = r.removeFromTop (22);
        r.removeFromTop (3);
        // The instrument slot (instrument tracks); kept on every strip so the faders line up.
        l.instrument = r.removeFromTop (19);
        r.removeFromTop (3);
        l.insertsLabel = r.removeFromTop (13);
        for (auto& s : l.slots) { s = r.removeFromTop (17); r.removeFromTop (1); }
        r.removeFromTop (3);
        l.sendsLabel = r.removeFromTop (13);
        l.sendsArea = r.removeFromTop (4 * 18);
        r.removeFromTop (2);
        l.pan = r.removeFromTop (26);
        l.output = r.removeFromBottom (20);
        r.removeFromBottom (3);
        l.buttons = r.removeFromBottom (20);
        r.removeFromBottom (2);
        l.db = r.removeFromBottom (15);
        auto f = r.reduced (0, 2);
        const int meterW = 18, gap = 8, faderW = 30;
        auto row = f.withSizeKeepingCentre (faderW + gap + meterW, f.getHeight());
        l.fader = row.removeFromLeft (faderW);
        row.removeFromLeft (gap);
        l.meter = row;
        return l;
    }

    /** The strip's automation chip: the track's lanes' mode, when it has lanes. */
    juce::Rectangle<int> modeChip (const Layout& l) const
    {
        if (track().getAutomation().empty()) return {};
        return l.db.withSizeKeepingCentre (l.db.getWidth(), l.db.getHeight()).removeFromRight (34);
    }
    juce::String modeChipText() const
    {
        auto lanes = track().getAutomation();
        if (lanes.empty()) return {};
        const auto m = lanes.front().getMode();
        for (auto& lane : lanes) if (lane.getMode() != m) return "Mix";
        return autom::modeName (m);
    }

    void paint (juce::Graphics& g) override
    {
        auto t = track();
        if (! t.isValid()) return;
        auto song = panel.doc().getSong();
        const auto colour = colourFromHex (t.getColour());
        const auto l = layout();
        const bool sel = panel.getSelectedStrip() == trackId;

        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Pal::surface());
        g.fillRoundedRectangle (bounds, 9.0f);
        g.setColour (sel ? colour : Pal::outline());
        g.drawRoundedRectangle (bounds, 9.0f, sel ? 2.0f : 1.0f);

        // Title: swatch, name, colour underline.
        {
            auto r = l.title;
            g.setColour (colour);
            g.fillRoundedRectangle (r.removeFromLeft (10).withSizeKeepingCentre (10, 10).toFloat(), 3.0f);
            r.removeFromLeft (6);
            g.setColour (Pal::text());
            g.setFont (font (13.0f, true));
            g.drawText (t.getName(), r, juce::Justification::centredLeft, true);
            g.setColour (colour);
            g.fillRect (l.title.getX(), l.title.getBottom() - 2, l.title.getWidth(), 3);
        }

        auto label = [&] (juce::Rectangle<int> r, const juce::String& text, const juce::String& extra = {})
        {
            g.setColour (Pal::muted());
            g.setFont (font (10.0f, true));
            g.drawText (text, r, juce::Justification::centredLeft);
            if (extra.isNotEmpty())
            {
                // Right-aligned, and cut short rather than running into the label (instrument names).
                const int used = juce::GlyphArrangement::getStringWidthInt (font (10.0f, true), text) + 6;
                g.setFont (font (10.0f));
                g.drawText (extra, r.withTrimmedLeft (used), juce::Justification::centredRight, true);
            }
        };

        // The instrument slot: a box of its own, so a VST3 instrument is easy to find.
        if (t.getType() == TrackType::instrument)
        {
            juce::String st;
            const auto inst = t.getInstrument();
            const auto name = inst.isValid() ? panel.insertLabel (inst, &st) : juce::String ("Choose instrument");
            auto box = l.instrument.toFloat();
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (colour);
            g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
            auto rr = l.instrument.reduced (6, 0);
            auto arrow = rr.removeFromRight (instrumentArrowWidth - 6);
            g.setColour (Pal::outline());
            g.drawVerticalLine (arrow.getX() - 3, box.getY() + 3.0f, box.getBottom() - 3.0f);
            g.setColour (Pal::text());
            g.setFont (font (11.0f));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xbe")), arrow, juce::Justification::centred);
            if (st.isNotEmpty())
            {
                g.setColour (Pal::tangerine());
                g.setFont (font (9.5f, true));
                const int w = juce::jmin (rr.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (font (9.5f, true), st) + 2);
                g.drawText (st, rr.removeFromRight (w), juce::Justification::centredRight, false);
            }
            g.setColour (Pal::text().withMultipliedAlpha (st.isNotEmpty() ? 0.5f : 1.0f));
            g.setFont (font (11.0f, true));
            g.drawText (name, rr, juce::Justification::centredLeft, true);
        }
        label (l.insertsLabel, "INSERTS", isSoloSafe (t) ? "solo-safe" : "");
        auto strip = t.getStrip();
        bool firstEmptyShown = false;
        for (int i = 0; i < insertSlotsPerStrip; ++i)
        {
            auto r = l.slots[(size_t) i].toFloat();
            auto ins = strip.getInsertInSlot (i);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r, 4.0f);
            if (! ins.isValid())
            {
                g.setColour (Pal::outline());
                g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
                if (! firstEmptyShown)
                {
                    firstEmptyShown = true;
                    g.setColour (juce::Colour (0xff6a6a6a));
                    g.setFont (font (11.0f));
                    g.drawText ("+ Add", r.reduced (6, 0), juce::Justification::centredLeft);
                }
                continue;
            }
            const bool byp = shownBypass (ins);
            const bool builtin = ins.isBuiltIn();
            g.setColour ((builtin ? colour : Pal::outline()).withMultipliedAlpha (byp ? 0.45f : 1.0f));
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            auto rr = l.slots[(size_t) i].reduced (5, 0);
            auto dot = rr.removeFromLeft (8).withSizeKeepingCentre (6, 6).toFloat();
            g.setColour (byp ? juce::Colour (0xff666666) : juce::Colour (0xff7ce38b));
            g.fillEllipse (dot);
            bool insertAutomated = false;
            for (auto& lane : t.getAutomation()) insertAutomated = insertAutomated || (lane.getInsertId() == ins.getId() && lane.hasData());
            if (insertAutomated)
            {
                g.setColour (Pal::yellow());
                g.fillEllipse (r.getRight() - 7.0f, r.getY() + 2.0f, 4.0f, 4.0f);
            }
            rr.removeFromLeft (4);
            juce::String status;
            const auto name = panel.insertLabel (ins, &status);
            if (status.isNotEmpty())
            {
                g.setColour (Pal::tangerine());
                g.setFont (font (9.5f, true));
                const int w = juce::jmin (rr.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (font (9.5f, true), status) + 2);
                g.drawText (status, rr.removeFromRight (w), juce::Justification::centredRight, false);
            }
            g.setColour (Pal::text().withMultipliedAlpha (byp || status.isNotEmpty() ? 0.45f : 1.0f));
            g.setFont (font (11.0f, builtin));
            g.drawText (name, rr, juce::Justification::centredLeft, true);
        }

        // Sends (or the master's loudness readout, which has no sends).
        if (isMaster())
        {
            label (l.sendsLabel, "LOUDNESS", "after Honor Roll");
            auto r = l.sendsArea.toFloat();
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (Pal::outline());
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            const auto lo = panel.getLoudness();
            auto fmt = [] (float v, const char* unit) { return v <= -99.0f ? juce::String ("-inf") : juce::String (v, 1) + unit; };
            const std::array<std::pair<const char*, juce::String>, 4> rows { {
                { "Momentary", fmt (lo.momentary, "") }, { "Short-term", fmt (lo.shortTerm, "") },
                { "Integrated", fmt (lo.integrated, " LUFS") }, { "True peak", fmt (lo.truePeak, " dBTP") } } };
            auto a = l.sendsArea.reduced (7, 3);
            const int h = a.getHeight() / 4;
            for (auto& [name, value] : rows)
            {
                auto row = a.removeFromTop (h);
                g.setColour (Pal::muted());
                g.setFont (font (11.0f));
                g.drawText (name, row, juce::Justification::centredLeft);
                const bool hot = juce::String (name) == "True peak" && lo.truePeak > -1.0f;
                g.setColour (hot ? Pal::pink() : Pal::text());
                g.setFont (font (11.0f, true));
                g.drawText (value, row, juce::Justification::centredRight);
            }
        }
        else
        {
            auto sends = strip.getSends();
            label (l.sendsLabel, "SENDS", sends.size() > 4 ? juce::String (sendScroll + 1) + "-" + juce::String (juce::jmin ((int) sends.size(), sendScroll + 4)) + " of " + juce::String ((int) sends.size()) : juce::String());
            if (sends.empty())
            {
                auto r = l.sendsArea.withHeight (17).toFloat();
                g.setColour (juce::Colours::black);
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (juce::Colour (0xff6a6a6a));
                g.setFont (font (11.0f));
                g.drawText (t.getBusKind() == BusKind::mix ? "Feeds the master" : "None", r.reduced (6, 0), juce::Justification::centredLeft);
            }
            for (int i = 0; i < 4 && sendScroll + i < (int) sends.size(); ++i)
            {
                const auto& s = sends[(size_t) (sendScroll + i)];
                auto r = sendRow (l, i).toFloat();
                const bool hot = panel.hoveredSend == s.getId();
                g.setColour (juce::Colours::black);
                g.fillRoundedRectangle (r, 4.0f);
                const double shownDb = shownSend (s);
                const double pos = dbToFaderPos (shownDb) / 1.0;
                auto target = song.findTrack (s.getTarget());
                const auto tc = target.isValid() ? colourFromHex (target.getColour()) : Pal::muted();
                g.setColour (tc.withAlpha (s.isSidechainOnly() ? 0.25f : 0.35f));
                g.fillRoundedRectangle (r.withWidth ((float) (r.getWidth() * juce::jlimit (0.0, 1.0, pos))), 4.0f);
                g.setColour (hot ? Pal::text() : Pal::outline());
                g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
                auto rr = r.toNearestInt().reduced (6, 0);
                g.setColour (Pal::text());
                g.setFont (font (11.0f));
                const auto value = formatDb (shownDb) + (s.isPreFader() ? " pre" : "");
                laneDot (g, ref (sendParam (s.getId())), { r.getX() + 3.5f, r.getCentreY() });
                g.drawText (value, rr, juce::Justification::centredRight);
                rr.removeFromRight (juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), value) + 4);
                g.setColour (s.isSidechainOnly() ? Pal::tangerine() : Pal::text());
                g.drawText (sendLabel (song, s), rr, juce::Justification::centredLeft, true);
            }
        }

        // Pan.
        {
            auto r = l.pan;
            g.setColour (Pal::muted());
            g.setFont (font (11.0f));
            g.drawText ("Pan", r.removeFromLeft (30), juce::Justification::centredLeft);
            g.drawText (panText (shownPan (strip)), r.removeFromRight (30), juce::Justification::centredRight);
            auto k = r.withSizeKeepingCentre (24, 24).toFloat();
            g.setColour (Pal::raised());
            g.fillEllipse (k);
            g.setColour (Pal::outline());
            g.drawEllipse (k.reduced (0.5f), 1.0f);
            laneDot (g, ref (autom::ParamId::pan), k.getTopRight().translated (1.0f, 1.0f));
            const float a = (float) shownPan (strip) * juce::MathConstants<float>::pi * 0.75f;
            const auto c = k.getCentre();
            g.setColour (Pal::text());
            g.drawLine (c.x + std::sin (a) * 4.0f, c.y - std::cos (a) * 4.0f, c.x + std::sin (a) * 10.0f, c.y - std::cos (a) * 10.0f, 2.0f);
        }

        // Fader with the 0 dB line.
        {
            auto f = l.fader.toFloat();
            auto groove = f.withSizeKeepingCentre (5.0f, f.getHeight() - 12.0f);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (groove, 2.0f);
            g.setColour (Pal::outline());
            g.drawRoundedRectangle (groove, 2.0f, 1.0f);
            const float y0 = posToY (l, 0.8);
            g.setColour (Pal::muted().withAlpha (0.6f));
            g.drawHorizontalLine ((int) y0, f.getX(), f.getX() + 6.0f);
            g.drawHorizontalLine ((int) y0, f.getRight() - 6.0f, f.getRight());
            const float y = posToY (l, dbToFaderPos (shownFader (strip)));
            laneDot (g, ref (autom::ParamId::fader), { f.getRight() + 1.0f, f.getY() + 3.0f });
            auto cap = juce::Rectangle<float> (f.getX() + 1.0f, y - 8.0f, f.getWidth() - 2.0f, 16.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (cap.translated (0, 2), 4.0f);
            g.setColour (Pal::text());
            g.fillRoundedRectangle (cap, 4.0f);
            g.setColour (Pal::bg());
            g.fillRect (cap.reduced (4.0f, 7.0f));
        }

        // Meter: peak (bright) over RMS (body), 2 s peak hold, clip light on top.
        {
            const auto& m = panel.meterFor (trackId);
            auto r = l.meter;
            auto clipR = r.removeFromTop (6).toFloat();
            g.setColour (m.clip ? Pal::pink() : juce::Colour (0xff2a2a2a));
            g.fillRoundedRectangle (clipR, 2.0f);
            r.removeFromTop (2);
            auto body = r.toFloat();
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (body, 3.0f);
            g.setColour (Pal::outline());
            g.drawRoundedRectangle (body.reduced (0.5f), 3.0f, 1.0f);
            auto inner = body.reduced (2.0f);
            const float half = (inner.getWidth() - 1.0f) * 0.5f;
            juce::ColourGradient grad (Pal::pink(), 0, inner.getY(), juce::Colour (0xff7ce38b), 0, inner.getBottom(), false);
            grad.addColour (0.18, Pal::yellow());
            grad.addColour (0.35, juce::Colour (0xff7ce38b));
            for (int c = 0; c < 2; ++c)
            {
                auto col = juce::Rectangle<float> (inner.getX() + (float) c * (half + 1.0f), inner.getY(), half, inner.getHeight());
                const float pk = gainToMeterPos (m.peak[c]), rm = gainToMeterPos (m.rms[c]), hd = gainToMeterPos (m.hold[c]);
                g.setGradientFill (grad);
                g.setOpacity (0.45f);
                g.fillRect (col.withTop (col.getBottom() - col.getHeight() * pk));
                g.setOpacity (1.0f);
                g.fillRect (col.withTop (col.getBottom() - col.getHeight() * rm));
                if (hd > 0.01f)
                    g.fillRect (col.getX(), col.getBottom() - col.getHeight() * hd, col.getWidth(), 1.5f);
            }
        }

        g.setColour (Pal::muted());
        g.setFont (font (11.0f));
        g.drawText (formatDb (shownFader (strip)) + " dB", l.db, juce::Justification::centred);
        if (auto chip = modeChip (l); ! chip.isEmpty())
        {
            const auto text = modeChipText();
            const bool writing = text == "Touch" || text == "Latch" || text == "Write";
            g.setColour (writing ? Pal::pink() : text == "Off" ? Pal::raised() : Pal::yellow().withAlpha (0.8f));
            g.fillRoundedRectangle (chip.toFloat(), 3.0f);
            g.setColour (text == "Off" ? Pal::muted() : Pal::ink());
            g.setFont (font (9.0f, true));
            g.drawText (text, chip, juce::Justification::centred);
        }

        // Mute, solo (none on the solo-safe mix bus, master and cue bus).
        if (! isSoloSafe (t))
        {
            auto [mr, sr] = muteSoloRects (l);
            auto button = [&] (juce::Rectangle<int> r, const char* text, bool on, juce::Colour c)
            {
                g.setColour (on ? c : Pal::raised());
                g.fillRoundedRectangle (r.toFloat(), 5.0f);
                g.setColour (on ? c : Pal::outline());
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 5.0f, 1.0f);
                g.setColour (on ? Pal::ink() : Pal::text());
                g.setFont (font (11.0f, true));
                g.drawText (text, r, juce::Justification::centred);
            };
            button (mr, "M", shownMute (t), Pal::pink());
            laneDot (g, ref (autom::ParamId::mute), mr.toFloat().getTopRight().translated (-3.0f, 3.0f));
            button (sr, "S", t.isSoloed(), Pal::yellow());
        }

        // Output.
        {
            auto r = l.output.toFloat();
            g.setColour (Pal::raised());
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (Pal::outline());
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
            g.setColour (Pal::muted());
            g.setFont (font (11.0f));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92 ")) + outputLabel (song, t), l.output.reduced (6, 0),
                        juce::Justification::centredLeft, true);
        }
    }

    // ---- mouse ---------------------------------------------------------------------------------
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto t = track();
        if (! t.isValid()) return;
        const auto l = layout();
        const auto p = e.getPosition();
        drag = Drag::none;
        SongEditor ed (panel.doc());

        if (l.title.contains (p))
        {
            if (e.mods.isPopupMenu()) { panel.showStripMenu (trackId); return; }
            drag = Drag::strip;   // a click selects (on release), a drag reorders
            stripMoving = false;
            return;
        }
        if (l.instrument.contains (p) && t.getType() == TrackType::instrument)
        {
            // Spec 11: the instrument track's instrument slot (click = open; the arrow or a
            // right-click = change it).
            if (e.mods.isPopupMenu() || ! t.getInstrument().isValid() || p.x >= l.instrument.getRight() - instrumentArrowWidth)
                panel.showInstrumentMenu (trackId);
            else panel.openInstrument (trackId);
            return;
        }
        for (int i = 0; i < insertSlotsPerStrip; ++i)
        {
            if (! l.slots[(size_t) i].contains (p)) continue;
            auto ins = t.getStrip().getInsertInSlot (i);
            if (e.mods.isPopupMenu() || ! ins.isValid()) { panel.showInsertMenu (trackId, i); return; }
            if (p.x < l.slots[(size_t) i].getX() + 16)   // the dot: bypass
            {
                const bool byp = shownBypass (ins);
                if (! aw().set (ref (autom::ParamId::bypass, ins.getId()), byp ? 0.0 : 1.0)) ed.setInsertBypass (trackId, i, ! byp);
                return;
            }
            drag = Drag::insert;
            dragSlot = i;
            return;
        }
        if (! isMaster())
        {
            const auto sends = t.getStrip().getSends();
            for (int i = 0; i < 4 && sendScroll + i < (int) sends.size(); ++i)
            {
                if (! sendRow (l, i).contains (p)) continue;
                const auto& s = sends[(size_t) (sendScroll + i)];
                if (e.mods.isPopupMenu()) { panel.showSendMenu (trackId, s.getId()); return; }
                drag = Drag::send;
                dragSendId = s.getId();
                startPos = dbToFaderPos (shownSend (s));
                hold (ref (sendParam (s.getId())), shownSend (s), "Send level");
                return;
            }
        }
        if (auto chip = modeChip (l); chip.contains (p)) { panel.showTrackModeMenu (trackId, localAreaToGlobal (chip)); return; }
        if (l.pan.contains (p))
        {
            if (e.mods.isPopupMenu()) { panel.showAutomationMenu (ref (autom::ParamId::pan)); return; }
            drag = Drag::pan;
            startPos = shownPan (t.getStrip());
            hold (ref (autom::ParamId::pan), startPos, "Pan");
            return;
        }
        if (l.fader.expanded (6, 0).contains (p))
        {
            if (e.mods.isPopupMenu()) { panel.showAutomationMenu (ref (autom::ParamId::fader)); return; }
            drag = Drag::fader;
            startPos = dbToFaderPos (shownFader (t.getStrip()));
            hold (ref (autom::ParamId::fader), shownFader (t.getStrip()), "Fader");
            // Click off the cap jumps there (FL and Ableton do this too).
            const double clicked = yToPos (l, (float) p.y);
            if (std::abs (posToY (l, startPos) - (float) p.y) > 9.0f)
            {
                startPos = clicked;
                if (! aw().move (held, faderPosToDb (clicked))) ed.setFader (trackId, faderPosToDb (clicked));
            }
            return;
        }
        if (l.meter.contains (p)) { panel.resetClip (trackId); repaint(); return; }
        if (! isSoloSafe (t))
        {
            auto [mr, sr] = muteSoloRects (l);
            if (mr.contains (p))
            {
                if (e.mods.isPopupMenu()) { panel.showAutomationMenu (ref (autom::ParamId::mute)); return; }
                const bool muted = shownMute (t);
                if (! aw().set (ref (autom::ParamId::mute), muted ? 0.0 : 1.0)) ed.setMute (trackId, ! muted);
                return;
            }
            if (sr.contains (p)) { ed.setSolo (trackId, ! t.isSoloed()); return; }
        }
        if (l.output.contains (p) && ! isMaster()) { panel.showOutputMenu (trackId); return; }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto l = layout();
        const float fine = e.mods.isCtrlDown() ? 0.1f : 1.0f;   // Ctrl-drag for fine moves (Spec 10)
        SongEditor ed (panel.doc());
        switch (drag)
        {
            case Drag::fader:
            {
                const double travel = juce::jmax (40.0f, (float) l.fader.getHeight() - 12.0f);
                const double pos = juce::jlimit (0.0, 1.0, startPos - e.getDistanceFromDragStartY() * fine / travel);
                if (! aw().move (held, faderPosToDb (pos))) ed.setFader (trackId, faderPosToDb (pos));
                break;
            }
            case Drag::pan:
            {
                const double v = juce::jlimit (-1.0, 1.0, startPos + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * fine / 100.0);
                if (! aw().move (held, v)) ed.setPan (trackId, v);
                break;
            }
            case Drag::send:
            {
                const double pos = juce::jlimit (0.0, 1.0, startPos + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * fine / 150.0);
                if (! aw().move (held, faderPosToDb (pos))) ed.setSendLevel (trackId, dragSendId, faderPosToDb (pos));
                break;
            }
            case Drag::insert:
                if (e.getDistanceFromDragStart() > 4) setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                break;
            case Drag::strip:
                if (! isDeletable (track())) break;   // the mix bus and master stay put
                if (! stripMoving && std::abs (e.getDistanceFromDragStartX()) < 5) break;
                stripMoving = true;
                setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                beginDragAutoRepeat (40);   // keeps scrolling while the mouse is held at the edge
                panel.dragStrip (trackId, e.getEventRelativeTo (&panel).x);
                break;
            case Drag::none: break;
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (held.isValid()) { aw().release (held); held = {}; }
        gesture.end();
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (drag == Drag::insert)
        {
            const auto l = layout();
            if (e.getDistanceFromDragStart() <= 4)
                panel.openInsert (trackId, dragSlot);
            else
                for (int i = 0; i < insertSlotsPerStrip; ++i)
                    if (i != dragSlot && l.slots[(size_t) i].contains (e.getPosition()))
                        SongEditor (panel.doc()).moveInsert (trackId, dragSlot, i);   // drag to reorder (swaps if taken)
        }
        const bool wasTitle = drag == Drag::strip, wasMoving = stripMoving;
        drag = Drag::none;
        stripMoving = false;
        if (wasTitle && wasMoving) panel.dropStrip (trackId);
        else if (wasTitle) panel.selectStrip (panel.getSelectedStrip() == trackId ? juce::String() : trackId);
    }

    /** Rename in place: the box covers the strip's name, focused with the name selected. Enter or
        clicking away keeps it, Esc cancels. The master strip keeps its name. */
    void rename()
    {
        auto t = track();
        if (! t.isValid() || isMaster()) return;
        auto r = layout().title;
        r.removeFromLeft (16);
        nameEditor = std::make_unique<juce::TextEditor>();
        nameEditor->setFont (font (13.0f, true));
        nameEditor->setText (t.getName(), false);
        nameEditor->setBounds (r.withSizeKeepingCentre (r.getWidth(), 20));
        addAndMakeVisible (*nameEditor);
        namebox::focusAndSelectAll (*nameEditor);
        namebox::wireCommitCancel (*nameEditor, [this] (bool commit)
        {
            if (nameEditor == nullptr) return;
            const auto text = nameEditor->getText().trim();
            if (commit && text.isNotEmpty() && text != track().getName()) SongEditor (panel.doc()).renameTrack (trackId, text);
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<Strip> (this)] { if (sp) sp->nameEditor.reset(); });
        });
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto l = layout();
        SongEditor ed (panel.doc());
        if (l.title.contains (e.getPosition())) { rename(); return; }
        if (l.fader.expanded (6, 0).contains (e.getPosition()))   // Spec 10: 0 dB
        {
            if (! aw().set (ref (autom::ParamId::fader), 0.0)) ed.setFader (trackId, 0.0);
        }
        else if (l.pan.contains (e.getPosition()))
        {
            if (! aw().set (ref (autom::ParamId::pan), 0.0)) ed.setPan (trackId, 0.0);
        }
        else
        {
            auto t = track();
            const auto sends = t.getStrip().getSends();
            for (int i = 0; i < 4 && sendScroll + i < (int) sends.size(); ++i)
                if (sendRow (l, i).contains (e.getPosition()))
                {
                    const auto id = sends[(size_t) (sendScroll + i)].getId();
                    if (! aw().set (ref (sendParam (id)), 0.0)) ed.setSendLevel (trackId, id, 0.0);
                }
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const auto l = layout();
        const int n = (int) track().getStrip().getSends().size();
        if (l.sendsArea.contains (e.getPosition()) && n > 4)
        {
            sendScroll = juce::jlimit (0, n - 4, sendScroll + (w.deltaY < 0 ? 1 : -1));
            repaint();
            return;
        }
        juce::Component::mouseWheelMove (e, w);   // the panel scrolls sideways
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto l = layout();
        juce::String hot;
        juce::String tip;
        auto t = track();
        if (t.isValid() && ! isMaster())
        {
            const auto sends = t.getStrip().getSends();
            for (int i = 0; i < 4 && sendScroll + i < (int) sends.size(); ++i)
                if (sendRow (l, i).contains (e.getPosition()))
                {
                    hot = sends[(size_t) (sendScroll + i)].getId();
                    tip = sendLabel (panel.doc().getSong(), sends[(size_t) (sendScroll + i)]) + ": drag to set, double-click for 0 dB, right-click for pre/post or to remove it";
                }
        }
        if (t.isValid())
        {
            for (int i = 0; i < insertSlotsPerStrip; ++i)
                if (l.slots[(size_t) i].contains (e.getPosition()))
                {
                    auto ins = t.getStrip().getInsertInSlot (i);
                    tip = ins.isValid() ? panel.insertLabel (ins, nullptr) + ": click to open, dot to bypass, drag to reorder, right-click for more"
                                        : juce::String ("Click to add a plug-in");
                }
            if (l.title.contains (e.getPosition())) tip = t.getName() + (isMaster() ? juce::String (": click to show its routing")
                                                                                 : juce::String (": click to show its routing, double-click to rename") + (isDeletable (t) ? ", drag left or right to reorder" : ""));
            if (l.instrument.contains (e.getPosition()) && t.getType() == TrackType::instrument)
                tip = "Instrument: click to open it, click the arrow (or right-click) to change it: Talent Show, 808 or a VST3 instrument";
            if (l.fader.expanded (6, 0).contains (e.getPosition())) tip = "Fader: double-click for 0 dB, Ctrl-drag for fine moves, right-click for automation";
            if (l.pan.contains (e.getPosition())) tip = "Pan: drag, double-click to centre, right-click for automation";
            if (modeChip (l).contains (e.getPosition())) tip = "Automation mode for this track's lanes: Read plays them; Touch, Latch and Write record your moves";
            if (l.meter.contains (e.getPosition())) tip = "Level meter (red at the top = it clipped): click to clear the clip light";
            if (! isSoloSafe (t))
            {
                auto [mr, sr] = muteSoloRects (l);
                if (mr.contains (e.getPosition())) tip = "Mute this strip (right-click for automation)";
                if (sr.contains (e.getPosition())) tip = "Solo: hear only this strip and the ones soloed with it";
            }
            if (l.output.contains (e.getPosition()) && ! isMaster()) tip = "Output: where this strip goes (the master or a bus). Click to change it";
        }
        setTooltip (tip);
        if (hot != panel.hoveredSend)
        {
            panel.hoveredSend = hot;
            panel.repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (panel.hoveredSend.isNotEmpty()) { panel.hoveredSend = {}; panel.repaint(); }
    }

private:
    enum class Drag { none, fader, pan, send, insert, strip };

    juce::Rectangle<int> sendRow (const Layout& l, int i) const { return l.sendsArea.withHeight (17).translated (0, i * 18); }
    std::pair<juce::Rectangle<int>, juce::Rectangle<int>> muteSoloRects (const Layout& l) const
    {
        auto r = l.buttons.withSizeKeepingCentre (64, l.buttons.getHeight());
        auto m = r.removeFromLeft (30);
        r.removeFromLeft (4);
        return { m, r };
    }
    float posToY (const Layout& l, double pos) const
    {
        const auto f = l.fader.toFloat().reduced (0, 6.0f);
        return f.getBottom() - (float) pos * f.getHeight();
    }
    double yToPos (const Layout& l, float y) const
    {
        const auto f = l.fader.toFloat().reduced (0, 6.0f);
        return juce::jlimit (0.0, 1.0, (double) ((f.getBottom() - y) / f.getHeight()));
    }

    /** Grab a control: automation takes it (no song change), or the song's own undo step begins. */
    void hold (const ParamRef& r, double value, const juce::String& undoName)
    {
        held = r;
        if (! aw().grab (r, value)) gesture.begin (panel.doc(), undoName);
    }

    MixerPanel& panel;
    ParamRef held;
    Drag drag = Drag::none;
    int dragSlot = -1, sendScroll = 0;
    bool stripMoving = false;   // the title is being dragged to reorder the strips
    std::unique_ptr<juce::TextEditor> nameEditor;   // open while renaming
    juce::String dragSendId;
    double startPos = 0.0;
    GestureScope gesture;
};

// ================================================================================================

MixerPanel::MixerPanel (TimelineState& s, MixerAudio* a) : state (s), audio (a)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (8);
    viewport.onScroll = [this] { repaint(); };
    addAndMakeVisible (viewport);
    addAndMakeVisible (pinnedArea);

    addFxButton.onClick = [this]
    {
        const auto id = addFxBus (doc());
        selectStrip (id);
        const auto first = doc().getSong().findTrack (id).getStrip().getInsertInSlot (0);
        say ((first.isValid() ? builtinName (first.getType()) + " bus" : juce::String ("FX bus")) + " added: every strip now has a send knob for it, at -inf dB. Turn one up to use it.");
    };
    addBusButton.onClick = [this]
    {
        selectStrip (addPlainBus (doc()));
        say ("Bus added. Route strips to it with their output box, or click its arrow after selecting a strip.");
    };
    addFxButton.setTooltip ("Add an FX bus (reverb, delay): every strip gets a send knob for it");
    addBusButton.setTooltip ("Add a bus: route strips to it with their output box to mix them together");
    for (auto* b : { &addFxButton, &addBusButton })
        addAndMakeVisible (*b);

    tapL.resize (8192);
    tapR.resize (8192);
    refresh();
    startTimerHz (30);
}

MixerPanel::~MixerPanel()
{
    keyHook = nullptr;
    clickAwayListener = nullptr;
    windows.clear();
}

void MixerPanel::songReplaced()
{
    windows.clear();
    pinnedWindows.clear();
    updateKeyHook();
    meters.clear();
    selected = {};
    resetLoudness();
    refresh();
}

void MixerPanel::refresh()
{
    const auto order = stripOrder (doc().getSong());
    auto sync = [this] (std::vector<std::unique_ptr<Strip>>& list, const std::vector<Track>& tracks, juce::Component& parent)
    {
        bool same = list.size() == tracks.size();
        for (size_t i = 0; same && i < tracks.size(); ++i)
            same = list[i]->trackId == tracks[i].getId();
        if (same) return;
        std::map<juce::String, std::unique_ptr<Strip>> old;
        for (auto& st : list) old[st->trackId] = std::move (st);
        list.clear();
        for (auto& t : tracks)
        {
            auto it = old.find (t.getId());
            list.push_back (it != old.end() ? std::move (it->second) : std::make_unique<Strip> (*this, t.getId()));
            parent.addAndMakeVisible (*list.back());
        }
    };
    sync (strips, order.scrolling, content);
    sync (pinned, order.pinned, pinnedArea);
    if (selected.isNotEmpty() && ! doc().getSong().findTrack (selected).isValid())
        selected = {};
    closeStaleWindows();
    resized();
    repaint();
}

void MixerPanel::selectStrip (const juce::String& trackId)
{
    selected = trackId;
    repaint();
    for (auto& s : strips) s->repaint();
    for (auto& s : pinned) s->repaint();
}

juce::Rectangle<int> MixerPanel::band() const
{
    return getLocalBounds().withTrimmedTop (headerHeight).withHeight (bandHeight);
}

void MixerPanel::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (headerHeight).reduced (8, 3);
    addBusButton.setBounds (header.removeFromRight (addBusButton.idealWidth()));
    header.removeFromRight (6);
    addFxButton.setBounds (header.removeFromRight (addFxButton.idealWidth()));
    r.removeFromTop (bandHeight);

    const int gap = 6;
    int pinnedW = gap;
    for (auto& p : pinned) pinnedW += (p->isMaster() ? masterWidth : stripWidth) + gap;
    pinnedArea.setBounds (r.removeFromRight (pinnedW + 4));
    int x = gap;
    for (auto& p : pinned)
    {
        const int w = p->isMaster() ? masterWidth : stripWidth;
        p->setBounds (x + 4, 0, w, pinnedArea.getHeight() - viewport.getScrollBarThickness() - 6);
        x += w + gap;
    }

    viewport.setBounds (r);
    const int h = r.getHeight() - viewport.getScrollBarThickness() - 6;
    x = gap;
    for (auto& s : strips)
    {
        s->setBounds (x, 0, stripWidth, h);
        x += stripWidth + gap;
    }
    content.setSize (juce::jmax (x, r.getWidth()), h);
}

void MixerPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (Pal::surface());
    g.fillRect (header);
    g.setColour (Pal::outline());
    g.fillRect (header.removeFromTop (1));
    g.setColour (Pal::text());
    g.setFont (font (13.0f, true));
    g.drawText ("Mixer", header.reduced (10, 0), juce::Justification::centredLeft);
    g.setColour (Pal::muted());
    g.setFont (font (11.0f));
    g.drawText (selected.isEmpty() ? "Click a strip's name to see and change its routing, double-click it to rename, drag it to reorder"
                                   : "Arrow: click = send at 0 dB, Ctrl-click = output, right-click = more. Cable end: click to change or remove it",
                header.reduced (64, 0).withTrimmedRight (260), juce::Justification::centredLeft, true);

    auto pa = pinnedArea.getBounds();
    g.setColour (juce::Colour (0xff0a0a0a));
    g.fillRect (pa.withTop (headerHeight));
    g.setColour (Pal::outline());
    g.fillRect (pa.getX(), headerHeight, 2, getHeight() - headerHeight);
}

int MixerPanel::stripCentreX (const juce::String& id) const
{
    for (auto& s : strips)
        if (s->trackId == id)
        {
            const int x = viewport.getX() + s->getBounds().getCentreX() - viewport.getViewPositionX();
            return juce::jlimit (viewport.getX() + 4, viewport.getRight() - 4, x);
        }
    for (auto& s : pinned)
        if (s->trackId == id)
            return pinnedArea.getX() + s->getBounds().getCentreX();
    return -1;
}

bool MixerPanel::isStripCentreVisible (const juce::String& id) const
{
    for (auto& s : strips)
        if (s->trackId == id)
            return viewport.getViewArea().getHorizontalRange().contains (s->getBounds().getCentreX());
    return stripCentreX (id) >= 0;   // the pinned strips never scroll
}

std::vector<MixerPanel::SidechainCross> MixerPanel::sidechainCrosses() const
{
    std::vector<SidechainCross> v;
    if (selected.isEmpty()) return v;
    auto as = arrows();
    for (auto& e : cableEnds()) as.push_back (e);
    const auto b = band();
    for (auto& c : cablesFor (state.getDocument().getSong(), selected))
    {
        if (c.kind != Cable::Kind::sidechain) continue;
        const auto other = c.incoming ? c.from : c.to;
        // Only on a strip in view: at the edge it would sit on other strips' arrows.
        if (! isStripCentreVisible (other)) continue;
        int x = stripCentreX (other);
        // A send arrow or another cable's end keeps its place; the x goes beside it.
        if (std::any_of (as.begin(), as.end(), [&] (auto& a) { return a.target == other; })) x += 24;
        v.push_back ({ c.from, c.to, other, { x - 7, b.getBottom() - 15, 14, 14 } });
    }
    return v;
}

std::vector<MixerPanel::Arrow> MixerPanel::cableEnds() const
{
    std::vector<Arrow> v;
    if (selected.isEmpty()) return v;
    auto song = state.getDocument().getSong();
    const auto b = band();
    const auto as = arrows();
    std::set<juce::String> done;
    for (auto& a : as) done.insert (a.target);
    for (auto& c : cablesFor (song, selected))
    {
        if (c.kind == Cable::Kind::sidechain) continue;   // has its orange x
        if (c.kind == Cable::Kind::send && ! std::isfinite (c.levelDb)) continue;
        const auto other = c.incoming ? c.from : c.to;
        if (! isStripCentreVisible (other) || routeOptions (song, selected, other).empty()) continue;
        if (done.insert (other).second)
            v.push_back ({ other, { stripCentreX (other) - 5, b.getBottom() - 10, 10, 10 }, false });
    }
    return v;
}

std::vector<MixerPanel::Arrow> MixerPanel::arrows() const
{
    std::vector<Arrow> v;
    if (selected.isEmpty()) return v;
    auto song = state.getDocument().getSong();
    const auto b = band();
    std::set<juce::String> sendable;
    for (auto& t : arrowTargets (song, selected))
    {
        sendable.insert (t.getId());
        const int x = stripCentreX (t.getId());
        if (x >= 0) v.push_back ({ t.getId(), { x - 8, b.getBottom() - 14, 16, 12 }, false });
    }
    // Strips that cannot take a send (tracks) can still take a sidechain: a hollow arrow.
    auto sel = song.findTrack (selected);
    for (auto& t : sidechainTargets (song, selected))
    {
        if (sendable.count (t.getId()) || t.isBus()) continue;
        bool already = false;
        for (auto& s : sel.getStrip().getSends()) already = already || s.getTarget() == t.getId();
        const int x = stripCentreX (t.getId());
        if (! already && x >= 0) v.push_back ({ t.getId(), { x - 8, b.getBottom() - 14, 16, 12 }, true });
    }
    return v;
}

void MixerPanel::dragStrip (const juce::String& trackId, int x)
{
    const auto view = viewport.getBounds();
    viewport.autoScroll (juce::jlimit (0, view.getWidth(), x - view.getX()), view.getHeight() / 2, 30, 16);
    movingStrip = trackId;
    // Before the first strip whose middle is right of the mouse, else after the last one.
    const int cx = x - view.getX() + viewport.getViewPositionX();
    dropTarget = {};
    for (auto& s : strips)
        if (cx < s->getBounds().getCentreX()) { dropTarget = s->trackId; dropAfter = false; dropX = s->getX() - 3; break; }
    if (dropTarget.isEmpty() && ! strips.empty())
    {
        dropTarget = strips.back()->trackId;
        dropAfter = true;
        dropX = strips.back()->getRight() + 3;
    }
    repaint();
}

void MixerPanel::dropStrip (const juce::String& trackId)
{
    const auto target = dropTarget;
    movingStrip = {};
    dropTarget = {};
    repaint();
    if (target.isNotEmpty()) SongEditor (doc()).moveTracks ({ trackId }, target, dropAfter);
}

void MixerPanel::paintOverChildren (juce::Graphics& g)
{
    if (movingStrip.isNotEmpty() && dropTarget.isNotEmpty())
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (viewport.getBounds());
        const int left = viewport.getX() - viewport.getViewPositionX();
        for (auto& s : strips)
            if (s->trackId == movingStrip || s->track().getGroupId() == movingStrip)   // a group takes its tracks along
            {
                g.setColour (Pal::bg().withAlpha (0.6f));
                g.fillRect (s->getBounds().translated (left, viewport.getY()));
            }
        g.setColour (Pal::yellow());
        g.fillRect (left + dropX - 1, viewport.getY(), 3, viewport.getHeight());
    }
    if (selected.isEmpty()) return;
    auto song = doc().getSong();
    const auto b = band();
    const int sx = stripCentreX (selected);
    if (sx < 0) return;
    const auto selColour = colourFromHex (song.findTrack (selected).getColour());
    g.saveState();
    g.reduceClipRegion (b.withBottom (b.getBottom() + 4));

    for (auto& c : cablesFor (song, selected))
    {
        if (c.kind == Cable::Kind::send && ! std::isfinite (c.levelDb)) continue;   // a knob at -inf sends nothing
        const int x1 = stripCentreX (c.from), x2 = stripCentreX (c.to);
        if (x1 < 0 || x2 < 0) continue;
        const float y = (float) b.getBottom() + 2.0f;
        const float lift = juce::jlimit (8.0f, (float) b.getHeight() - 4.0f, 6.0f + std::abs ((float) (x2 - x1)) * 0.05f);
        juce::Path p;
        p.startNewSubPath ((float) x1, y);
        p.cubicTo ((float) x1, y - lift * 1.3f, (float) x2, y - lift * 1.3f, (float) x2, y);
        float alpha = c.incoming ? 0.35f : 1.0f;
        if (c.kind != Cable::Kind::output)
            alpha *= 0.3f + 0.7f * (float) dbToFaderPos (c.levelDb);   // brighter when the level is higher
        const bool hot = c.sendId.isNotEmpty() && c.sendId == hoveredSend;
        const auto colour = c.incoming ? colourFromHex (song.findTrack (c.from).getColour()) : selColour;
        g.setColour (colour.withAlpha (hot ? 1.0f : alpha));
        const float thick = hot ? 3.0f : (c.kind == Cable::Kind::output ? 2.2f : 1.6f);
        if (c.kind == Cable::Kind::sidechain)
        {
            juce::Path dashed;
            const float dashes[] { 5.0f, 4.0f };
            juce::PathStrokeType (thick).createDashedStroke (dashed, p, dashes, 2);
            g.fillPath (dashed);
        }
        else
            g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse ((float) x2 - 3.0f, y - 3.0f, 6.0f, 6.0f);
    }

    for (auto& a : arrows())
    {
        auto r = a.area.toFloat();
        juce::Path tri;
        tri.addTriangle (r.getX(), r.getY(), r.getRight(), r.getY(), r.getCentreX(), r.getBottom());
        if (a.sidechainOnly)
        {
            g.setColour (Pal::tangerine().withAlpha (0.8f));
            g.strokePath (tri, juce::PathStrokeType (1.2f));
        }
        else
        {
            g.setColour (Pal::text().withAlpha (0.85f));
            g.fillPath (tri);
        }
    }

    for (auto& c : cableEnds())
    {
        g.setColour (Pal::bg());
        g.fillEllipse (c.area.toFloat());
        g.setColour (Pal::text());
        g.drawEllipse (c.area.toFloat().reduced (1.0f), 1.8f);
    }

    for (auto& c : sidechainCrosses())
    {
        auto r = c.area.toFloat();
        g.setColour (Pal::tangerine());
        g.fillEllipse (r);
        g.setColour (Pal::ink());
        auto x = r.reduced (4.5f);
        g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.8f);
        g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.8f);
    }
    g.restoreState();
}

void MixerPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! band().contains (e.getPosition())) return;
    for (auto& c : sidechainCrosses())
        if (c.area.expanded (3).contains (e.getPosition()))
        {
            if (e.mods.isPopupMenu()) showRouteMenu (c.strip, c.area);
            else unsidechain (c.from, c.to);
            return;
        }
    for (auto& c : cableEnds())
        if (c.area.expanded (5).contains (e.getPosition()))
        {
            showRouteMenu (c.target, c.area);
            return;
        }
    for (auto& a : arrows())
        if (a.area.expanded (4).contains (e.getPosition()))
        {
            arrowClicked (a, e);
            return;
        }
}

void MixerPanel::mouseMove (const juce::MouseEvent& e)
{
    bool overArrow = false;
    for (auto& a : arrows())
        if (a.area.expanded (4).contains (e.getPosition()))
            overArrow = true;
    const auto crosses = sidechainCrosses();
    const auto ends = cableEnds();
    for (auto& c : ends) overArrow = overArrow || c.area.expanded (5).contains (e.getPosition());
    for (auto& c : crosses) overArrow = overArrow || c.area.expanded (3).contains (e.getPosition());
    setMouseCursor (overArrow ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    juce::String tip;
    for (auto& a : arrows())
        if (a.area.expanded (4).contains (e.getPosition()))
        {
            const auto name = doc().getSong().findTrack (a.target).getName();
            tip = a.sidechainOnly ? "Right-click to sidechain to " + name
                                  : "Send to " + name + " at 0 dB. Ctrl+click routes the output there; right-click for more: route here only, sidechain";
        }
    for (auto& c : ends)
        if (c.area.expanded (5).contains (e.getPosition()))
            tip = "Routing between " + doc().getSong().findTrack (selected).getName() + " and " + doc().getSong().findTrack (c.target).getName()
                  + ": click to change or remove it";
    for (auto& c : crosses)
        if (c.area.expanded (3).contains (e.getPosition()))
        {
            auto song = doc().getSong();
            tip = "Remove the sidechain from " + song.findTrack (c.from).getName() + " to " + song.findTrack (c.to).getName() + " (right-click for more)";
        }
    setTooltip (tip);
}

void MixerPanel::mouseExit (const juce::MouseEvent&) { setMouseCursor (juce::MouseCursor::NormalCursor); }

void MixerPanel::unsidechain (const juce::String& fromId, const juce::String& toId)
{
    const auto done = removeSidechain (doc(), fromId, toId);
    if (done == SidechainRemoval::none) return;
    auto song = doc().getSong();
    const auto targetName = song.findTrack (toId).getName();
    auto text = song.findTrack (fromId).getName() + " no longer sidechains " + targetName + ".";
    if (done == SidechainRemoval::duckRemoved) text << " Its Duck is gone too.";
    if (done == SidechainRemoval::duckKept)    text << " Duck stays on " << targetName << " with your settings; it does nothing until something feeds it.";
    say (text);
}

void MixerPanel::showRouteMenu (const juce::String& otherId, juce::Rectangle<int> area)
{
    auto song = doc().getSong();
    const auto options = routeOptions (song, selected, otherId);
    if (options.empty()) return;
    juce::PopupMenu m;
    m.addSectionHeader (song.findTrack (selected).getName() + " and " + song.findTrack (otherId).getName());
    for (size_t i = 0; i < options.size(); ++i)
        m.addItem ((int) i + 1, routeOptionText (song, options[i], selected), ! options[i].ticked, options[i].ticked);
    auto sp = juce::Component::SafePointer<MixerPanel> (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (area)), [this, sp, options] (int r)
    {
        if (sp != nullptr && r > 0) applyRoute (options[(size_t) r - 1]);
    });
}

void MixerPanel::applyRoute (const RouteOption& o)
{
    auto song = doc().getSong();
    const auto from = song.findTrack (o.from).getName(), to = song.findTrack (o.to).getName();
    SongEditor ed (doc());
    switch (o.action)
    {
        case RouteAction::only:
        {
            auto r = routeOnlyTo (doc(), o.from, o.to);
            say (r.wasOk() ? from + " now goes only to " + to + ". Its FX sends and sidechains are unchanged." : r.getErrorMessage());
            break;
        }
        case RouteAction::send:
            say (addSendAt0dB (doc(), o.from, o.to).isEmpty() ? juce::String ("That send would make a loop.")
                                                              : "Send from " + from + " to " + to + " at 0 dB.");
            break;
        case RouteAction::removeOutput:
        {
            auto r = ed.setOutput (o.from, {});
            say (r.wasOk() ? from + " no longer goes to " + to + ". It has no output now, so only its sends are heard." : r.getErrorMessage());
            break;
        }
        case RouteAction::removeSend:
        {
            const auto kind = song.findTrack (o.to).getBusKind();
            const bool knob = kind == BusKind::fx || kind == BusKind::cue;   // every strip keeps its knob
            ScopedCommand cmd (doc(), "Remove send");
            for (auto& s : song.findTrack (o.from).getStrip().getSends())
            {
                if (s.isSidechainOnly() || s.getTarget() != o.to) continue;
                if (knob) ed.setSendLevel (o.from, s.getId(), -std::numeric_limits<double>::infinity());
                else ed.removeSend (o.from, s.getId());
            }
            say (from + " no longer sends to " + to + ".");
            break;
        }
        case RouteAction::sidechain:
        {
            if (sidechainTo (doc(), o.from, o.to).isEmpty()) { say ("That sidechain would make a loop."); break; }
            say (sidechainInserts (doc().getSong().findTrack (o.to)).empty()
                     ? from + " now feeds " + to + "'s sidechain; add a plug-in with a sidechain input to use it."
                     : from + " now ducks " + to + " (Duck). Open Duck to set how far, or click the orange x to remove it.");
            break;
        }
        case RouteAction::removeSidechain: unsidechain (o.from, o.to); break;
    }
}

void MixerPanel::arrowClicked (const Arrow& a, const juce::MouseEvent& e)
{
    auto song = doc().getSong();
    const auto targetName = song.findTrack (a.target).getName();
    const auto fromName = song.findTrack (selected).getName();
    if (e.mods.isPopupMenu()) { showRouteMenu (a.target, a.area); return; }
    if (a.sidechainOnly)
    {
        say (targetName + " is a track, so it takes no sends. Right-click the arrow to sidechain to it.");
        return;
    }
    if (e.mods.isCtrlDown())
    {
        auto r = SongEditor (doc()).setOutput (selected, a.target);
        say (r.wasOk() ? fromName + " now outputs to " + targetName + "." : r.getErrorMessage());
        return;
    }
    if (addSendAt0dB (doc(), selected, a.target).isEmpty())
        say ("That send would make a loop.");
    else
        say ("Send from " + fromName + " to " + targetName + " at 0 dB.");
}

// ---- menus --------------------------------------------------------------------------------------

void MixerPanel::showInsertMenu (const juce::String& trackId, int slot, juce::Component* anchor)
{
    // trackId may also be a clip or comp FX range with clip FX (Spec 17): same picker, 4 slots.
    auto owner = doc().getSong().findById (trackId);
    const bool clipFx = ! owner.hasType (NodeType::Track);
    auto ins = insertInSlot (owner, slot);
    juce::PopupMenu m, replace;
    auto types = builtinInsertTypes();
    if (clipFx) types.removeString (InsertType::duck); // Duck needs a strip's sidechain
    enum { searchEmpty = 2999, vstEmpty = 3000, searchReplace = 3999, vstReplace = 4000 };
    std::vector<PluginRef> vst3;
    auto addTypes = [&] (juce::PopupMenu& menu, int base, int vstBase, int searchId)
    {
        menu.addSectionHeader ("Built-in");
        for (int i = 0; i < types.size(); ++i)
            menu.addItem (base + i, builtinName (types[i]) + (types[i] == InsertType::duck ? " (sidechain compressor)" : ""));
        menu.addSeparator();
        menu.addSectionHeader ("VST3 effects");
        vst3 = pluginmenu::addVst3Items (menu, false, vstBase, searchId);
    };
    auto vstProc = ins.isValid() && audio != nullptr ? std::dynamic_pointer_cast<plugins::Vst3Insert> (audio->findProcessor (ins.getId())) : nullptr;
    if (! ins.isValid())
    {
        m.addSectionHeader ((clipFx ? "Clip FX " : "Insert ") + juce::String (slot + 1));
        addTypes (m, 100, vstEmpty, searchEmpty);
    }
    else
    {
        m.addSectionHeader (insertLabel (ins, nullptr));
        m.addItem (1, "Open");
        m.addItem (2, ins.isBypassed() ? "Turn on" : "Bypass");
        if (vstProc != nullptr && vstProc->hasBadOutput())
            m.addItem (4, "Turn back on (it was bypassed for bad output)");
        addTypes (replace, 200, vstReplace, searchReplace);
        m.addSubMenu ("Replace with", replace);
        if (ins.getType() == InsertType::duck && ! clipFx)
        {
            juce::PopupMenu sc;
            auto song = doc().getSong();
            int k = 0;
            for (auto& src : song.getTracks())
            {
                ++k;
                if (src.getId() == trackId || src.getType() == TrackType::master) continue;
                bool on = false;
                for (auto& s : src.getStrip().getSends()) on = on || (s.isSidechainOnly() && s.getTarget() == trackId);
                sc.addItem (1000 + k, src.getName(), on || ! routeWouldLoop (song, src.getId(), trackId), on);
            }
            m.addSubMenu ("Sidechain from", sc);   // Spec 10: the plug-in's picker lists every strip
        }
        m.addSeparator();
        m.addItem (3, "Remove");
    }
    auto sp = juce::Component::SafePointer<MixerPanel> (this);
    auto anchorSp = juce::Component::SafePointer<juce::Component> (anchor != nullptr ? anchor : this);
    m.showMenuAsync (juce::PopupMenu::Options(), [this, sp, anchorSp, trackId, slot, types, vst3, vstProc] (int r)
    {
        if (sp == nullptr) return;
        SongEditor ed (doc());
        auto putVst3 = [this, trackId, slot] (const PluginRef& ref)
        {
            pluginmenu::noteUsed (ref);
            openInsertWhenLoaded (trackId, slot, SongEditor (doc()).setInsertPlugin (trackId, slot, ref));
        };
        auto putBuiltin = [this, trackId, slot] (const juce::String& type)
        {
            openInsertWhenLoaded (trackId, slot, SongEditor (doc()).setInsert (trackId, slot, type));
        };
        if (r == 1) openInsert (trackId, slot);
        else if (r == 2)
        {
            auto now = insertInSlot (doc().getSong().findById (trackId), slot);
            ed.setInsertBypass (trackId, slot, ! now.isBypassed());
        }
        else if (r == 3) ed.removeInsert (trackId, slot);
        else if (r == 4 && vstProc != nullptr) { vstProc->turnBackOn(); repaint(); }
        else if (r >= 100 && r < 100 + types.size()) putBuiltin (types[r - 100]);
        else if (r >= 200 && r < 200 + types.size()) putBuiltin (types[r - 200]);
        else if (r >= vstEmpty && r < vstEmpty + (int) vst3.size()) putVst3 (vst3[(size_t) (r - vstEmpty)]);
        else if (r >= vstReplace && r < vstReplace + (int) vst3.size()) putVst3 (vst3[(size_t) (r - vstReplace)]);
        else if (r == searchEmpty || r == searchReplace)
        {
            std::vector<std::pair<juce::String, juce::String>> builtins;
            for (auto& ty : types) builtins.push_back ({ ty, builtinName (ty) });
            auto* at = anchorSp != nullptr ? anchorSp.getComponent() : static_cast<juce::Component*> (this);
            PluginPicker::show (*at, at->getLocalBounds().withSizeKeepingCentre (10, 10), builtins, false,
                                [putVst3, putBuiltin] (const PluginChoice& c)
            {
                if (c.vst3.classId.isNotEmpty()) putVst3 (c.vst3);
                else putBuiltin (c.builtinType);
            });
        }
        else if (r > 1000 && r < 2999)
        {
            auto song = doc().getSong();
            auto tracks = song.getTracks();
            const int k = r - 1001;
            if (! juce::isPositiveAndBelow (k, (int) tracks.size())) return;
            auto src = tracks[(size_t) k];
            for (auto& s : src.getStrip().getSends())
                if (s.isSidechainOnly() && s.getTarget() == trackId) { ed.removeSend (src.getId(), s.getId()); return; }
            if (ed.addSend (src.getId(), trackId, true).isEmpty()) say ("That sidechain would make a loop.");
        }
    });
}

void MixerPanel::showInstrumentMenu (const juce::String& trackId)
{
    auto t = doc().getSong().findTrack (trackId);
    auto inst = t.getInstrument();
    juce::PopupMenu m;
    m.addSectionHeader ("Instrument");
    if (inst.isValid()) m.addItem (1, "Open " + insertLabel (inst, nullptr));
    m.addSeparator();
    m.addItem (2, "Talent Show", true, inst.getType() == InsertType::talentShow);
    m.addItem (4, "808 (gliding bass)", true, inst.getType() == InsertType::bass808);
    m.addSeparator();
    m.addSectionHeader ("VST3 instruments");
    enum { searchId = 2999, vstBase = 3000 };
    auto vst3 = pluginmenu::addVst3Items (m, true, vstBase, searchId);
    auto sp = juce::Component::SafePointer<MixerPanel> (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [this, sp, trackId, vst3] (int r)
    {
        if (sp == nullptr) return;
        auto set = [this, trackId] (const PluginRef& ref)
        {
            auto now = doc().getSong().findTrack (trackId).getInstrument();
            if (ref.classId.isEmpty() && now.getType() == InsertType::talentShow) return;
            pluginmenu::noteUsed (ref);
            SongEditor (doc()).setInstrument (trackId, ref);
            if (onInstrumentChanged) onInstrumentChanged (trackId);
            if (ref.classId.isNotEmpty()) openInstrumentWhenLoaded (trackId);
        };
        if (r == 1) openInstrument (trackId);
        else if (r == 2) set ({});
        else if (r == 4)
        {
            SongEditor (doc()).setBuiltinInstrument (trackId, InsertType::bass808);
            if (onInstrumentChanged) onInstrumentChanged (trackId);
            openInstrumentWhenLoaded (trackId);
        }
        else if (r >= vstBase && r < vstBase + (int) vst3.size()) set (vst3[(size_t) (r - vstBase)]);
        else if (r == searchId)
        {
            PluginPicker::show (*this, getLocalBounds().withSizeKeepingCentre (10, 10), { { InsertType::talentShow, "Talent Show" } }, true,
                                [set] (const PluginChoice& c) { set (c.vst3); });
        }
    });
}

juce::String MixerPanel::insertLabel (const Insert& ins, juce::String* status) const
{
    if (status != nullptr) status->clear();
    if (ins.isBuiltIn()) return builtinName (ins.getType());
    const auto name = ins.getPluginName().isNotEmpty() ? ins.getPluginName() : juce::String ("VST3");
    if (status == nullptr) return name;
    auto* host = plugins::PluginHost::instance();
    if (host == nullptr) return name;   // no hosting in this window (screenshots)
    if (! host->getCatalog().find (ins.getClassId()).has_value()) { *status = "missing"; return name; }
    if (audio != nullptr)
    {
        auto proc = std::dynamic_pointer_cast<plugins::Vst3Insert> (audio->findProcessor (ins.getId()));
        if (proc == nullptr) *status = "not loaded";
        else if (proc->hasBadOutput()) *status = "bad output";
        else if (proc->getProblem().isNotEmpty()) *status = "can't use";
    }
    return name;
}

void MixerPanel::capturePluginStates()
{
    if (audio == nullptr) return;
    std::function<void (const juce::ValueTree&)> walk = [&] (const juce::ValueTree& v)
    {
        if ((v.hasType (NodeType::Insert) || v.hasType (NodeType::Instrument)) && v[P::type].toString() == InsertType::vst3)
            if (auto proc = std::dynamic_pointer_cast<plugins::Vst3Insert> (audio->findProcessor (v[P::id].toString())))
                SongEditor (doc()).setVst3State (v[P::id].toString(), proc->getState());
        for (auto c : v) walk (c);
    };
    walk (doc().getTree());
}

void MixerPanel::showOutputMenu (const juce::String& trackId)
{
    auto song = doc().getSong();
    auto t = song.findTrack (trackId);
    auto targets = outputTargets (song, trackId);
    juce::PopupMenu m;
    m.addSectionHeader ("Output");
    for (size_t i = 0; i < targets.size(); ++i)
        m.addItem ((int) i + 1, targets[i].getType() == TrackType::master ? juce::String ("Master") : targets[i].getName(),
                   true, targets[i].getId() == t.getOutput());
    enum { noOutput = 100000 };
    if (t.getBusKind() != BusKind::mix && t.getBusKind() != BusKind::cue)
    {
        m.addSeparator();
        m.addItem (noOutput, "None (only its sends are heard)", true, t.getOutput().isEmpty());
    }
    m.showMenuAsync (juce::PopupMenu::Options(), [this, trackId, targets] (int r)
    {
        if (r <= 0) return;
        auto res = SongEditor (doc()).setOutput (trackId, r == noOutput ? juce::String() : targets[(size_t) r - 1].getId());
        if (res.failed()) say (res.getErrorMessage());
    });
}

void MixerPanel::showSendMenu (const juce::String& trackId, const juce::String& sendId)
{
    auto song = doc().getSong();
    Send send;
    for (auto& s : song.findTrack (trackId).getStrip().getSends())
        if (s.getId() == sendId) send = s;
    if (! send.isValid()) return;
    // Every strip keeps its send to an FX bus, but a sidechain into one can go.
    const bool sidechain = send.isSidechainOnly();
    const bool fx = ! sidechain && song.findTrack (send.getTarget()).getBusKind() == BusKind::fx;
    juce::PopupMenu m;
    m.addSectionHeader (sendLabel (song, send));
    m.addItem (1, "Pre fader", true, send.isPreFader());
    m.addItem (2, "Set to 0 dB");
    m.addItem (3, "Set to -inf");
    m.addSeparator();
    m.addItem (4, fx ? "Remove (FX bus sends come back on new tracks)" : sidechain ? "Remove sidechain" : "Remove", ! fx);
    const ParamRef aref { trackId, autom::ParamId::sendPrefix + sendId, {} };
    m.addSeparator();
    addAutomationItems (m, aref);
    m.showMenuAsync (juce::PopupMenu::Options(), [this, trackId, sendId, pre = send.isPreFader(), aref, sidechain, target = send.getTarget()] (int r)
    {
        if (handleAutomationItem (r, aref)) return;
        SongEditor ed (doc());
        if (r == 1) ed.setSendPreFader (trackId, sendId, ! pre);
        if (r == 2) ed.setSendLevel (trackId, sendId, 0.0);
        if (r == 3) ed.setSendLevel (trackId, sendId, -std::numeric_limits<double>::infinity());
        if (r == 4)
        {
            if (sidechain) unsidechain (trackId, target);
            else ed.removeSend (trackId, sendId);
        }
    });
}

// ---- automation (Spec 18) -----------------------------------------------------------------------

void MixerPanel::addAutomationItems (juce::PopupMenu& m, const ParamRef& r)
{
    auto& aw = state.getAutomation();
    m.addItem (9001, "Show automation");
    m.addItem (9002, "Keep last move", aw.hasLastMove (r));
    auto lane = aw.laneFor (r);
    if (lane.isValid())
    {
        juce::PopupMenu modes;
        for (int i = 0; i < 5; ++i) modes.addItem (9010 + i, autom::modeName ((autom::Mode) i), true, (int) lane.getMode() == i);
        m.addSubMenu ("Automation mode", modes);
    }
}

bool MixerPanel::handleAutomationItem (int choice, const ParamRef& r)
{
    auto& aw = state.getAutomation();
    if (choice == 9001) { state.showAutomationFor (r); return true; }
    if (choice == 9002)
    {
        say (aw.keepLastMove (r) ? "Kept your last move as automation." : "No move to keep: move the control while the song plays first.");
        return true;
    }
    if (choice >= 9010 && choice < 9015)
    {
        if (auto lane = aw.laneFor (r); lane.isValid()) SongEditor (doc()).setAutoMode (lane.getId(), (autom::Mode) (choice - 9010));
        return true;
    }
    return false;
}

void MixerPanel::showAutomationMenu (const ParamRef& r)
{
    juce::PopupMenu m;
    m.addSectionHeader (state.paramName (r));
    addAutomationItems (m, r);
    m.showMenuAsync (juce::PopupMenu::Options(), [this, r] (int c) { handleAutomationItem (c, r); });
}

void MixerPanel::showTrackModeMenu (const juce::String& trackId, juce::Rectangle<int> screenArea)
{
    juce::PopupMenu m;
    const char* tips[] = { "Off: lanes are ignored", "Read: lanes play", "Touch: write while you hold a control",
                           "Latch: write from your first touch until stop", "Write: write the whole pass" };
    for (int i = 0; i < 5; ++i) m.addItem (1 + i, tips[i]);
    m.addSeparator();
    m.addItem (10, "Show automation lanes");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (screenArea), [this, trackId] (int c)
    {
        if (c >= 1 && c <= 5) SongEditor (doc()).setTrackAutoMode (trackId, (autom::Mode) (c - 1));
        if (c == 10) state.showAutomationFor ({ trackId, autom::ParamId::fader, {} });
    });
}

void MixerPanel::showStripMenu (const juce::String& trackId)
{
    auto t = doc().getSong().findTrack (trackId);
    juce::PopupMenu m;
    m.addSectionHeader (t.getName());
    m.addItem (6, "Rename", t.getType() != TrackType::master);
    m.addItem (1, "Show routing", true, selected == trackId);
    m.addItem (2, "Reset fader to 0 dB");
    m.addItem (3, "Delete " + juce::String (t.getType() == TrackType::group ? "group" : "bus"), isDeletable (t) && t.isBus());
    std::vector<Cable> sidechains;
    for (auto& c : cablesFor (doc().getSong(), trackId))
        if (c.kind == Cable::Kind::sidechain) sidechains.push_back (c);
    if (! sidechains.empty()) m.addSeparator();
    for (size_t i = 0; i < sidechains.size(); ++i)
        m.addItem (100 + (int) i, "Remove sidechain " + juce::String (sidechains[i].incoming ? "from " : "to ")
                                      + doc().getSong().findTrack (sidechains[i].incoming ? sidechains[i].from : sidechains[i].to).getName());
    m.addSeparator();
    juce::PopupMenu modes;
    for (int i = 0; i < 5; ++i) modes.addItem (40 + i, autom::modeName ((autom::Mode) i));
    m.addSubMenu ("Automation mode", modes, ! t.getAutomation().empty());
    m.addItem (5, "Show automation lanes");
    // Kit sounds on their own channels (format 9), as in the step grid's "Mixer channels".
    if (t.getType() == TrackType::instrument && t.getInstrument().getType() == InsertType::talentShow)
    {
        bool anyRouted = false;
        for (auto& r : t.getRows()) anyRouted = anyRouted || SongEditor::canTakeRowOutput (doc().getSong().findTrack (r.getOutput()));
        m.addSeparator();
        m.addItem (8, "Give every sound its own mixer channel");
        m.addItem (9, "Send every sound back to this channel", anyRouted);
    }
    m.showMenuAsync (juce::PopupMenu::Options(), [this, trackId, sidechains] (int r)
    {
        if (r >= 100 && r < 100 + (int) sidechains.size())
            unsidechain (sidechains[(size_t) (r - 100)].from, sidechains[(size_t) (r - 100)].to);
        if (r == 8)
        {
            const int made = SongEditor (doc()).splitKitToChannels (trackId);
            say (made == 0 ? juce::String ("Every sound in this kit already has its own channel.")
                           : juce::String (made) + " mixer channel" + (made == 1 ? "" : "s") + " made, one per sound. Ctrl+Z undoes it.");
        }
        if (r == 9) SongEditor (doc()).clearRowOutputs (trackId);
        if (r >= 40 && r < 45) SongEditor (doc()).setTrackAutoMode (trackId, (autom::Mode) (r - 40));
        if (r == 5) state.showAutomationFor ({ trackId, autom::ParamId::fader, {} });
        if (r == 6) for (auto& list : { &strips, &pinned })
                        for (auto& st : *list)
                            if (st->trackId == trackId) { st->rename(); return; }
        if (r == 1) selectStrip (selected == trackId ? juce::String() : trackId);
        if (r == 2) SongEditor (doc()).setFader (trackId, 0.0);
        if (r == 3) SongEditor (doc()).deleteTrack (trackId);
    });
}

// ---- plug-in windows ----------------------------------------------------------------------------

void MixerPanel::openInsert (const juce::String& trackId, int slot)
{
    auto song = doc().getSong();
    auto ins = insertInSlot (song.findById (trackId), slot); // a track, or a clip FX owner (Spec 17)
    if (! ins.isValid()) return;
    const auto ownerName = insertOwnerName (song, trackId);
    const auto insertId = ins.getId();
    if (clickAway.swallowReopen (insertId)) return;   // this click closed it: a click on the slot toggles
    if (auto it = windows.find (insertId); it != windows.end())
    {
        if (it->second->isVisible()) { it->second->toFront (true); return; }
        windows.erase (it);   // closed a moment ago, not deleted yet
    }
    if (openVst3Window (insertId, ownerName + ": " + insertLabel (ins, nullptr), ins)) return;
    auto proc = audio != nullptr ? audio->findProcessor (insertId) : nullptr;
    if (proc == nullptr && ins.getType() == InsertType::duck)
    {
        // No engine (screenshots): a stand-alone Duck that shows the saved settings.
        engine::InsertInfo info;
        info.params = ins.getParams();
        proc = std::make_shared<Ducker> (info.params);
    }
    if (proc == nullptr && findEffect (ins.getType()) != nullptr)
    {
        engine::InsertInfo info;
        info.type = ins.getType();
        info.params = ins.getParams();
        proc = makeBuiltinInsert (info);
    }
    if (proc == nullptr)
    {
        say (audio == nullptr ? "Plug-in windows open when the audio engine is running." : "That plug-in is still loading; try again in a moment.");
        return;
    }

    juce::Component* editor = nullptr;
    bool resizable = false;
    if (auto* pi = dynamic_cast<PluginInsert*> (proc.get()))
    {
        auto* ed = pi->getAudioProcessor().createEditorAndMakeActive();
        if (ed == nullptr) return;
        editor = ed;
        resizable = ed->isResizable();
        if (auto* shell = dynamic_cast<EffectEditor*> (ed))
        {
            // The window's On switch is the insert slot's bypass.
            shell->isBypassed = [this, insertId] { return Insert (doc().getSong().findById (insertId)).isBypassed(); };
            shell->setBypassed = [this, insertId] (bool b)
            {
                auto [tid, s] = locateInsert (doc().getSong(), insertId);
                if (tid.isNotEmpty()) SongEditor (doc()).setInsertBypass (tid, s, b);
            };
            shell->refresh();
        }
        pi->onUserChange = [this, insertId] (const juce::String& paramId, double v)
        {
            auto [tid, s] = locateInsert (doc().getSong(), insertId);
            if (tid.isEmpty()) return;
            // Spec 18: an automated parameter goes to its lane (only track inserts have lanes).
            const ParamRef r { tid, paramId, insertId };
            auto& aw = state.getAutomation();
            if (pluginGesture && heldParams.insert (r.key()).second) { heldRefs.push_back (r); aw.grab (r, v); }
            const bool taken = pluginGesture ? aw.move (r, v) : aw.set (r, v);
            if (! taken) SongEditor (doc()).setInsertParam (tid, s, paramId, v);
        };
        pi->onUserGesture = [this] (bool starting)
        {
            pluginGesture = starting;
            if (! starting) releaseHeldParams();
            if (starting && ! doc().isInGesture()) doc().beginGesture ("Plug-in");
            else if (! starting && doc().isInGesture()) doc().endGesture();
        };
    }
    else if (auto duck = std::dynamic_pointer_cast<Ducker> (proc))
        editor = new DuckEditor (*this, duck, insertId);
    if (editor == nullptr) return;

    openWindow (insertId, ownerName + ": " + builtinName (ins.getType()), proc, editor, resizable);
}

void MixerPanel::releaseHeldParams()
{
    for (auto& r : heldRefs) state.getAutomation().release (r);
    heldRefs.clear();
    heldParams.clear();
}

void MixerPanel::openWindow (const juce::String& insertId, const juce::String& title, std::shared_ptr<engine::Processor> proc,
                             juce::Component* editor, bool resizable)
{
    auto w = std::make_unique<PluginWindow> (title, proc, editor, resizable);
    if (auto it = windowPositions.find (insertId); it != windowPositions.end()) w->placeAt (it->second);
    auto* raw = w.get();
    w->onClose = [this, insertId] { closeWindow (insertId); };
    w->setPinned (pinnedWindows.count (insertId) > 0);
    w->onPinChanged = [this, insertId] (bool on) { if (on) pinnedWindows.insert (insertId); else pinnedWindows.erase (insertId); };
    w->showKeyTarget (keyTarget);
    w->onKeysClicked = [this]
    {
        setPluginKeyTarget (keyTarget == pluginwindow::KeyTarget::campus ? pluginwindow::KeyTarget::plugin : pluginwindow::KeyTarget::campus);
        say (keyTarget == pluginwindow::KeyTarget::campus ? "Plug-in windows: Campus shortcuts work (Space plays); other keys go to the plug-in."
                                                          : "Plug-in windows: every key goes to the plug-in.");
        if (onPluginKeyTargetChanged) onPluginKeyTargetChanged (keyTarget);
    };
    w->onKey = [this] (const juce::KeyPress& k)
    {
        return pluginwindow::campusTakesKey (keyTarget, true) && onPluginWindowKey != nullptr && onPluginWindowKey (k);
    };
    w->onKeyUp = [this] { if (onPluginWindowKeyUp) onPluginWindowKeyUp(); };
    juce::ignoreUnused (raw);
    windows[insertId] = std::move (w);
    if (clickAwayListener == nullptr) clickAwayListener = std::make_unique<ClickAwayListener> (*this);
    updateKeyHook();
}

void MixerPanel::closeWindow (const juce::String& insertId)
{
    auto it = windows.find (insertId);
    if (it == windows.end()) return;
    auto* raw = it->second.get();
    windowPositions[insertId] = raw->getPosition();
    if (auto v = std::dynamic_pointer_cast<plugins::Vst3Insert> (raw->processor))
        SongEditor (doc()).setVst3State (insertId, v->getState());
    raw->setVisible (false);
    // Deleted later: this may run inside the window's own close button or a mouse handler.
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MixerPanel> (this), insertId, raw]
    {
        if (! sp) return;
        if (auto i = sp->windows.find (insertId); i != sp->windows.end() && i->second.get() == raw)
        {
            sp->windows.erase (i);
            sp->updateKeyHook();
        }
    });
}

void MixerPanel::pressOnDesktop (const juce::MouseEvent& e)
{
    clickAway.beginPress();
    std::vector<juce::String> toClose;
    for (auto& [id, w] : windows)
    {
        const bool openedNow = std::exchange (w->openedByThisPress, false);
        if (! w->isVisible()) continue;
        if (pluginwindow::closesOnClickAway (w->isPinned(), openedNow)) toClose.push_back (id);
    }
    if (toClose.empty() || isCampusWindow == nullptr || e.eventComponent == nullptr) return;
    if (! isCampusWindow (e.eventComponent->getTopLevelComponent())) return;   // another plug-in window, a menu...
    for (auto& id : toClose)
    {
        clickAway.closedByPress (id);
        closeWindow (id);
    }
}

void MixerPanel::setPluginKeyTarget (pluginwindow::KeyTarget t)
{
    keyTarget = t;
    for (auto& [id, w] : windows) w->showKeyTarget (t);
    updateKeyHook();
}

void MixerPanel::updateKeyHook()
{
    const bool want = PluginKeyHook::isSupported() && keyTarget == pluginwindow::KeyTarget::campus && ! windows.empty();
    if (! want) { keyHook = nullptr; return; }
    if (keyHook != nullptr) return;
    PluginKeyHook::Callbacks cb;
    cb.isPluginWindow = [this] (void* handle)
    {
        for (auto& [id, w] : windows)
            if (auto* peer = w->getPeer(); peer != nullptr && peer->getNativeHandle() == handle) return true;
        return false;
    };
    cb.onKey = [this] (const juce::KeyPress& k) { return onPluginWindowKey != nullptr && onPluginWindowKey (k); };
    cb.onKeyUp = [this] { if (onPluginWindowKeyUp) onPluginWindowKeyUp(); };
    keyHook = std::make_unique<PluginKeyHook> (std::move (cb));
}

bool MixerPanel::openVst3Window (const juce::String& insertId, const juce::String& title, const Insert& ins)
{
    if (ins.getType() != InsertType::vst3) return false;
    juce::String status;
    insertLabel (ins, &status);
    if (status == "missing")
    {
        say (ins.getPluginName() + " is not installed on this PC (" + ins.getVendor() + "). Its slot and settings are kept; audio passes through.");
        return true;
    }
    auto proc = audio != nullptr ? std::dynamic_pointer_cast<plugins::Vst3Insert> (audio->findProcessor (insertId)) : nullptr;
    if (proc == nullptr) { say (ins.getPluginName() + " did not load; audio passes through."); return true; }
    if (proc->getProblem().isNotEmpty()) say (proc->getName() + " " + proc->getProblem() + ".");
    auto* ed = proc->getInstance().createEditorIfNeeded();
    if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (proc->getInstance());
    proc->onEdited = [this, insertId, w = std::weak_ptr<plugins::Vst3Insert> (proc)]
    {
        if (auto p = w.lock()) SongEditor (doc()).setVst3State (insertId, p->getState());
    };
    // Spec 18: the plug-in's own knobs write automation when their lane is writing.
    proc->onParamTouched = [this, insertId] (const juce::String& paramId, double v, int phase)
    {
        auto [tid, s] = locateInsert (doc().getSong(), insertId);
        juce::ignoreUnused (s);
        if (tid.isEmpty()) return;
        const ParamRef r { tid, paramId, insertId };
        auto& aw = state.getAutomation();
        if (phase == 0) { if (heldParams.insert (r.key()).second) heldRefs.push_back (r); aw.grab (r, v); }
        else if (phase == 1) aw.move (r, v);
        else releaseHeldParams();
    };
    openWindow (insertId, title, proc, ed, ed->isResizable());   // Spec 11: never resize what cannot be resized
    return true;
}

bool MixerPanel::canLoad (const Insert& ins)
{
    if (ins.isBuiltIn()) return true;
    auto* host = plugins::PluginHost::instance();
    return host != nullptr && host->getCatalog().find (ins.getClassId()).has_value();
}

void MixerPanel::openInsertWhenLoaded (const juce::String& ownerId, int slot, const juce::String& insertId, int triesLeft)
{
    if (audio == nullptr || insertId.isEmpty()) return;
    auto ins = insertInSlot (doc().getSong().findById (ownerId), slot);
    const bool inSlot = ins.isValid() && ins.getId() == insertId;
    switch (pluginwindow::afterLoad (inSlot, inSlot && canLoad (ins), audio->findProcessor (insertId) != nullptr, triesLeft))
    {
        case pluginwindow::AfterLoad::forget: return;
        case pluginwindow::AfterLoad::open: openInsert (ownerId, slot); return;
        case pluginwindow::AfterLoad::wait: break;
    }
    juce::Timer::callAfterDelay (100, [sp = juce::Component::SafePointer<MixerPanel> (this), ownerId, slot, insertId, triesLeft]
    {
        if (sp != nullptr) sp->openInsertWhenLoaded (ownerId, slot, insertId, triesLeft - 1);
    });
}

void MixerPanel::openInstrumentWhenLoaded (const juce::String& trackId, int triesLeft)
{
    // A newly chosen instrument loads when the engine takes the edit; its window opens once it has.
    auto inst = doc().getSong().findTrack (trackId).getInstrument();
    if (inst.getType() != InsertType::vst3 && inst.getType() != InsertType::bass808) { openInstrument (trackId); return; }
    if (audio == nullptr) return;
    if (pluginwindow::afterLoad (true, canLoad (inst), audio->findProcessor (inst.getId()) != nullptr, triesLeft) == pluginwindow::AfterLoad::open)
    {
        openInstrument (trackId);
        return;
    }
    auto sp = juce::Component::SafePointer<MixerPanel> (this);
    juce::Timer::callAfterDelay (100, [sp, trackId, triesLeft]
    {
        if (sp != nullptr) sp->openInstrumentWhenLoaded (trackId, triesLeft - 1);
    });
}

void MixerPanel::openInstrument (const juce::String& trackId)
{
    auto t = doc().getSong().findTrack (trackId);
    auto inst = t.getInstrument();
    if (! inst.isValid()) return;
    const auto id = inst.getId();
    if (clickAway.swallowReopen (id)) return;
    if (auto it = windows.find (id); it != windows.end())
    {
        if (it->second->isVisible()) { it->second->toFront (true); return; }
        windows.erase (it);
    }
    juce::String st;
    if (openVst3Window (id, t.getName() + ": " + insertLabel (inst, &st), inst)) return;
    if (inst.getType() == InsertType::bass808)
    {
        auto proc = std::dynamic_pointer_cast<Bass808> (audio != nullptr ? audio->findProcessor (id) : nullptr);
        if (proc == nullptr) proc = std::make_shared<Bass808> (inst.getParams());   // no engine (screenshots)
        openWindow (id, t.getName() + ": 808", proc, new Bass808Editor (*this, proc, trackId), false);
        return;
    }
    say ("Talent Show opens from the step grid's pads.");
}

juce::Component* MixerPanel::create808Panel (const juce::String& trackId)
{
    auto inst = doc().getSong().findTrack (trackId).getInstrument();
    if (inst.getType() != InsertType::bass808) return nullptr;
    auto proc = std::dynamic_pointer_cast<Bass808> (audio != nullptr ? audio->findProcessor (inst.getId()) : nullptr);
    if (proc == nullptr) proc = std::make_shared<Bass808> (inst.getParams());
    return new Bass808Editor (*this, proc, trackId);
}

void MixerPanel::closeStaleWindows()
{
    auto song = doc().getSong();
    for (auto it = windows.begin(); it != windows.end();)
    {
        const bool exists = song.findById (it->first).isValid();
        const bool sameProcessor = audio == nullptr || audio->findProcessor (it->first) == nullptr
                                || audio->findProcessor (it->first) == it->second->processor;
        it = exists && sameProcessor ? std::next (it) : windows.erase (it);
    }
    updateKeyHook();
}

// ---- meters -------------------------------------------------------------------------------------

void MixerPanel::timerCallback()
{
    updateMeters();
    updateLoudness();
    for (auto& s : strips) s->repaint();
    for (auto& s : pinned) s->repaint();
}

void MixerPanel::updateMeters()
{
    const auto now = juce::Time::getMillisecondCounter();
    auto apply = [&] (const juce::String& id, MixerAudio::Meter m)
    {
        auto& st = meters[id];
        const float in[2] { m.peakL, m.peakR }, rin[2] { m.rmsL, m.rmsR };
        for (int c = 0; c < 2; ++c)
        {
            st.peak[c] = juce::jmax (in[c], st.peak[c] * 0.84f);    // about 20 dB a second fall
            st.rms[c] = juce::jmax (rin[c], st.rms[c] * 0.88f);
            if (in[c] >= st.hold[c] || now - st.holdAt[c] > 2000)  // 2 s peak hold (Spec 10)
            {
                st.hold[c] = in[c];
                st.holdAt[c] = now;
            }
            if (in[c] >= 1.0f) st.clip = true;                     // clip light at 0 dBFS
        }
    };
    auto all = [this] { std::vector<juce::String> ids; for (auto& s : strips) ids.push_back (s->trackId); for (auto& s : pinned) ids.push_back (s->trackId); return ids; };
    if (demoMeters)
    {
        juce::Random r (42);
        for (auto& id : all())
        {
            const float base = 0.25f + 0.5f * r.nextFloat();
            apply (id, { base, base * 0.92f, base * 0.45f, base * 0.42f });
            meters[id].hold[0] = meters[id].hold[1] = juce::jmin (1.0f, base * 1.15f);
        }
        loud = { -9.8f, -10.6f, -11.2f, -1.2f };
        return;
    }
    if (audio == nullptr) return;
    for (auto& id : all())
        apply (id, audio->readMeter (id));
}

void MixerPanel::resetLoudness()
{
    loudnessRate = 0.0;   // re-prepared (which resets) on the next tick
    loud = {};
}

void MixerPanel::updateLoudness()
{
    if (audio == nullptr || demoMeters) return;
    const bool playing = audio->isPlaying();
    if (playing && ! wasPlaying) resetLoudness();   // each play measures afresh
    wasPlaying = playing;
    const double rate = audio->getSampleRate();
    if (! juce::exactlyEqual (rate, loudnessRate))
    {
        loudness.prepare (rate, 2);
        loudnessRate = rate;
    }
    for (int guard = 0; guard < 16; ++guard)
    {
        const int n = audio->readMasterTap (tapL.data(), tapR.data(), (int) tapL.size());
        if (n <= 0) break;
        float* chans[2] { tapL.data(), tapR.data() };
        loudness.process (juce::dsp::AudioBlock<const float> (chans, 2, (size_t) n));
    }
    loud = { loudness.getMomentary(), loudness.getShortTerm(), loudness.getIntegrated(), loudness.getTruePeak() };
}
} // namespace campus
