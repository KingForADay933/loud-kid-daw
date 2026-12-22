// LKA Campus: the window of Reverb, Delay and the single-module effects after them. AGPLv3.
#include "EffectEditor.h"
#include "Model.h"
#include "NameBox.h"

namespace campus
{
namespace
{
constexpr int editorWidth = 700, margin = 14, knobRow = 122, perRow = 5;

struct ControlText { const char *name, *caption, *tip; };

const char* captionAndTip (const juce::String& type, const juce::String& name, juce::String& tip)
{
    static const ControlText reverb[] {
        { "decay",    "Decay",     "How long the reverb rings after the voice stops." },
        { "size",     "Size",      "How big the space sounds, from a small box to a wide open one." },
        { "predelay", "Pre-delay", "A gap between the voice and its reverb. A little keeps the words clear." },
        { "lowcut",   "Low cut",   "Takes the low end out of the reverb so it doesn't get muddy." },
        { "highcut",  "High cut",  "Takes the top off the reverb. Lower is darker." },
        { "duck",     "Duck",      "Turns the reverb down while the voice is going, so it blooms in the gaps." },
        { "width",    "Width",     "How wide the reverb spreads, from the middle to the full sides." },
        { "mix",      "Mix",       "How much reverb is added to the voice. With Wet only on, the send knobs set it instead." },
    };
    static const ControlText delay[] {
        { "sync",     "Sync",      "The echo's timing in notes, following the song's tempo. Off uses the Time knob." },
        { "time",     "Time",      "The gap between echoes in milliseconds. Used when Sync is Off." },
        { "feedback", "Feedback",  "How many times the echo repeats. In Dub mode, past 85 % it builds up on itself." },
        { "throw",    "Throw",     "Echoes the last word of each phrase more than the rest. At 100 % only phrase ends echo; at 0 % everything does." },
        { "mix",      "Mix",       "How much echo is added to the voice. With Wet only on, the send knobs set it instead." },
        { "lowcut",   "Low cut",   "Takes the low end out of the echoes." },
        { "highcut",  "High cut",  "Takes the top off the echoes. Lower is darker." },
        { "drive",    "Drive",     "Adds grit to the echoes." },
        { "duck",     "Duck",      "Turns the echoes down while the voice is going." },
        { "width",    "Width",     "How far the echoes spread to the sides." },
    };
    auto look = [&] (const auto& list) -> const char*
    {
        for (auto& c : list) if (name == c.name) { tip = c.tip; return c.caption; }
        jassertfalse;
        return "";
    };
    return type == InsertType::delay ? look (delay) : look (reverb);
}

juce::String modeTip (const juce::String& type, const juce::String& mode)
{
    static const std::map<juce::String, juce::String> reverb {
        { "Plate", "Bright and dense: the classic vocal reverb." },
        { "Hall", "Large and slow, for long notes and ballads." },
        { "Room", "Short and natural, like a real room." },
        { "Spring", "Boingy and lo-fi, like a guitar amp's reverb." },
        { "Chamber", "Smooth and warm, thick without the plate's shine." },
        { "Ambience", "Very short: puts the voice in a space without a tail you notice." },
        { "Vintage Digital", "Grainy and dark, like early digital units." } };
    static const std::map<juce::String, juce::String> delay {
        { "Digital", "Clean, exact repeats." },
        { "Tape", "Warm, with a slight wobble." },
        { "Lo-Fi", "Narrow and crunchy, like a cheap speaker." },
        { "Ping-Pong", "Echoes bounce from side to side." },
        { "Analog", "Every repeat gets darker and softer." },
        { "Dub", "Filtered repeats that can build up on themselves past 85 % Feedback." },
        { "Reverse", "Plays each echo backwards." } };
    auto& map = type == InsertType::delay ? delay : reverb;
    auto it = map.find (mode);
    return it != map.end() ? mode + ": " + it->second : mode;
}
} // namespace

juce::AudioProcessorEditor* ModuleEffect::createEditor() { return new EffectEditor (*this); }

EffectEditor::EffectEditor (ModuleEffect& e)
    : juce::AudioProcessorEditor (e), fx (e), mode (*e.getValueTreeState().getParameter (e.id ("type"))),
      wetAttachment (e.getValueTreeState(), e.id ("wet_only"), wetOnly)
{
    look.applyTheme();
    setLookAndFeel (&look);
    const auto& def = fx.getDef();

    title.setText (def.info.displayName, juce::dontSendNotification);
    title.getProperties().set ("display", true);
    title.setFont (juce::FontOptions (22.0f));
    title.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (title);

    on.setTooltip ("Turns this effect on or off. The same as the switch on its slot in the mixer.");
    on.setClickingTogglesState (false);
    on.onClick = [this] { if (setBypassed && isBypassed) { setBypassed (! isBypassed()); refresh(); } };
    addAndMakeVisible (on);

    preset.setTooltip ("Presets: Campus's own for each mode, then yours.");
    preset.onClick = [this] { showPresetMenu(); };
    saveButton.setTooltip ("Saves this sound as one of your presets.");
    saveButton.onClick = [this] { askToSave(); };
    slotA.setTooltip ("A and B hold two versions of the sound. Click to flip between them.");
    slotB.setTooltip (slotA.getTooltip());
    slotA.onClick = [this] { fx.setSlot (0); refresh(); };
    slotB.onClick = [this] { fx.setSlot (1); refresh(); };
    compare.setTooltip ("Plays the preset as it was before your changes. Click again to go back to them.");
    compare.onClick = [this] { fx.setComparing (! fx.isComparing()); refresh(); };
    view.setTooltip ("Simple shows the main knobs. Advanced shows every control.");
    view.onClick = [this] { setAdvanced (! fx.advancedView); };
    for (auto* b : { &preset, &saveButton, &slotA, &slotB, &compare, &view }) addAndMakeVisible (*b);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&mode))
        for (int i = 0; i < choice->choices.size(); ++i)
        {
            auto b = std::make_unique<juce::TextButton> (choice->choices[i]);
            b->setTooltip (modeTip (def.type, choice->choices[i]));
            b->onClick = [this, i]
            {
                mode.beginChangeGesture();
                mode.setValueNotifyingHost (mode.convertTo0to1 ((float) i));
                mode.endChangeGesture();
                refresh();
            };
            addAndMakeVisible (*b);
            modes.push_back (std::move (b));
        }

    for (auto* name : def.advanced)
    {
        juce::String tip;
        const auto* caption = captionAndTip (def.type, name, tip);
        auto c = std::make_unique<lkc::ParamControl> (fx.getValueTreeState(), fx.id (name), caption, lkc::T().accent);
        c->setTooltip (tip);
        addChildComponent (*c);
        controls.push_back ({ name, std::move (c) });
    }

    wetOnly.setTooltip ("Takes the voice out and leaves only the effect. On for an FX bus, where the sends set the level; off when the effect sits on the voice's own strip.");
    addAndMakeVisible (wetOnly);
    addAndMakeVisible (left);
    addAndMakeVisible (right);

    fx.refreshPresets();
    refresh();
    setAdvanced (fx.advancedView);
    startTimerHz (30);
}

EffectEditor::~EffectEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

std::vector<EffectEditor::Control*> EffectEditor::shownControls()
{
    std::vector<Control*> shown;
    for (auto* name : fx.advancedView ? fx.getDef().advanced : fx.getDef().simple)
        for (auto& c : controls)
            if (c.name == name) shown.push_back (&c);
    return shown;
}

int EffectEditor::heightFor (bool advanced) const
{
    const int n = (int) (advanced ? fx.getDef().advanced : fx.getDef().simple).size();
    return 132 + knobRow * ((n + perRow - 1) / perRow) + margin;
}

void EffectEditor::setAdvanced (bool a)
{
    fx.advancedView = a;
    view.setButtonText (a ? "Advanced" : "Simple");
    view.setToggleState (a, juce::dontSendNotification);
    for (auto& c : controls) c.view->setVisible (false);
    for (auto* c : shownControls()) c->view->setVisible (true);
    if (getWidth() == editorWidth && getHeight() == heightFor (a)) resized();
    else setSize (editorWidth, heightFor (a));
}

void EffectEditor::refresh()
{
    fx.updatePresetTitle();
    if (const auto t = fx.getPresetTitle(); t != preset.getButtonText()) preset.setButtonText (t);
    const int current = juce::roundToInt (mode.convertFrom0to1 (mode.getValue()));
    for (int i = 0; i < (int) modes.size(); ++i) modes[(size_t) i]->setToggleState (i == current, juce::dontSendNotification);
    slotA.setToggleState (fx.getSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (fx.getSlot() == 1, juce::dontSendNotification);
    compare.setToggleState (fx.isComparing(), juce::dontSendNotification);
    compare.setEnabled (fx.isEdited() || fx.isComparing());
    on.setVisible (isBypassed != nullptr);
    on.setToggleState (isBypassed == nullptr || ! isBypassed(), juce::dontSendNotification);

    auto& state = fx.getValueTreeState();
    const bool wet = state.getRawParameterValue (fx.id ("wet_only"))->load() >= 0.5f;
    auto* sync = state.getRawParameterValue (fx.id ("sync"));
    const bool synced = sync != nullptr && sync->load() >= 0.5f;
    for (auto& c : controls)
    {
        // A control that does nothing right now is dimmed, but can still be set.
        const bool idle = (c.name == "mix" && wet) || (c.name == "time" && synced);
        c.view->setAlpha (idle ? 0.35f : 1.0f);
    }
}

void EffectEditor::timerCallback()
{
    refresh();
    left.push (fx.takePeak (0));
    right.push (fx.takePeak (1));
}

void EffectEditor::showPresetMenu()
{
    fx.refreshPresets();
    juce::PopupMenu m;
    const auto& list = fx.getPresets();
    const auto title_ = fx.getPresetTitle();
    juce::String heading;
    bool any = false;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& p = list[(size_t) i];
        const bool mine = p.file != juce::File();
        if (const auto h = mine ? juce::String ("My presets") : p.mode; h != heading) m.addSectionHeader (heading = h);
        any = any || mine;
        m.addItem (100 + i, p.name, true, p.name == title_);
    }
    if (! any)
    {
        m.addSectionHeader ("My presets");
        m.addItem (1, "Save makes your own", false);
    }
    m.addSeparator();
    m.addItem (2, "Open my presets folder");
    m.setLookAndFeel (&look);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (preset).withMinimumWidth (preset.getWidth()),
                     [sp = juce::Component::SafePointer<EffectEditor> (this)] (int r)
    {
        if (sp == nullptr || r == 0) return;
        auto& effect = sp->fx;
        if (r == 2)
        {
            effect.getPresetFolder().createDirectory();
            effect.getPresetFolder().startAsProcess();
        }
        else if (r >= 100 && r - 100 < (int) effect.getPresets().size())
            effect.loadPreset (ModuleEffect::Preset (effect.getPresets()[(size_t) (r - 100)]));
        sp->refresh();
    });
}

void EffectEditor::askToSave()
{
    auto* w = new juce::AlertWindow ("Save preset", "Saved to your " + juce::String (fx.getDef().info.displayName) + " presets, for every song.", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", fx.getPresetTitle().upToFirstOccurrenceOf (" (edited)", false, false), "Name");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setAlwaysOnTop (true);   // plug-in windows float, so this has to as well
    w->enterModalState (true, juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<EffectEditor> (this), w] (int r)
    {
        if (r != 1 || sp == nullptr) return;
        const auto name = w->getTextEditorContents ("name").trim();
        const auto file = sp->fx.presetFile (name);
        if (! file.existsAsFile()) { sp->save (name); return; }
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Replace preset?")
                                          .withMessage ("You already have a preset called \"" + file.getFileNameWithoutExtension() + "\".")
                                          .withButton ("Replace", 1).withButton ("Cancel", 0).withAssociatedComponent (sp.getComponent()),
                                      [sp, name] (int answer) { if (answer == 1 && sp != nullptr) sp->save (name); });
    }), true);
    namebox::focusAndSelectAll (*w, "name");
}

void EffectEditor::save (const juce::String& name)
{
    if (auto r = fx.savePreset (name); r.failed())
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Save preset").withMessage (r.getErrorMessage())
                                          .withButton ("OK", 0).withAssociatedComponent (this), nullptr);
    refresh();
}

void EffectEditor::paint (juce::Graphics& g)
{
    const auto& t = lkc::T();
    g.fillAll (t.background);
    auto panel = getLocalBounds().reduced (margin).withTop (124).toFloat();
    g.setColour (t.surface);
    g.fillRoundedRectangle (panel, 8.0f);
}

void EffectEditor::resized()
{
    auto r = getLocalBounds().reduced (margin);
    auto top = r.removeFromTop (30);
    title.setBounds (top.removeFromLeft (92));
    on.setBounds (top.removeFromLeft (52));
    top.removeFromLeft (6);
    view.setBounds (top.removeFromRight (84));
    top.removeFromRight (10);
    compare.setBounds (top.removeFromRight (76));
    top.removeFromRight (6);
    slotB.setBounds (top.removeFromRight (28));
    top.removeFromRight (2);
    slotA.setBounds (top.removeFromRight (28));
    top.removeFromRight (10);
    saveButton.setBounds (top.removeFromRight (54));
    top.removeFromRight (6);
    preset.setBounds (top);

    r.removeFromTop (12);
    auto row = r.removeFromTop (30);
    // Widths follow the names, so "Vintage Digital" fits beside "Hall".
    const auto f = lkc::Fonts::body (13.5f, true);
    std::vector<float> widths;
    float total = 0.0f;
    for (auto& b : modes) { widths.push_back (juce::GlyphArrangement::getStringWidth (f, b->getButtonText()) + 20.0f); total += widths.back(); }
    const float space = (float) (row.getWidth() - 4 * ((int) modes.size() - 1));
    float x = (float) row.getX();
    for (size_t i = 0; i < modes.size(); ++i)
    {
        const float w = widths[i] * space / total;
        modes[i]->setBounds (juce::Rectangle<float> (x, (float) row.getY(), w, (float) row.getHeight()).toNearestInt());
        x += w + 4.0f;
    }

    r.removeFromTop (8);
    wetOnly.setBounds (r.removeFromTop (22).removeFromRight (92));
    r.removeFromTop (8);
    r = r.reduced (8, 0);
    auto meters = r.removeFromRight (56).reduced (0, 8);
    left.setBounds (meters.removeFromLeft (26));
    right.setBounds (meters.removeFromRight (26));
    r.removeFromRight (8);
    const auto shown = shownControls();
    const int cell = r.getWidth() / perRow;
    for (size_t i = 0; i < shown.size(); ++i)
    {
        auto c = juce::Rectangle<int> (r.getX() + (int) i % perRow * cell, r.getY() + (int) i / perRow * knobRow, cell, knobRow).reduced (4, 6);
        if (shown[i]->view->isChoice()) c = c.withSizeKeepingCentre (c.getWidth(), 46);
        shown[i]->view->setBounds (c);
    }
}
} // namespace campus
