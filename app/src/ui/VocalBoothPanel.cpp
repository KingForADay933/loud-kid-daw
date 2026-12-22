// LKA Campus "Add vocal booth" panel. AGPLv3.
#include "VocalBoothPanel.h"
#include "NameBox.h"
#include "VStrip/Source/FactoryPresets.h"

namespace campus
{
namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }
constexpr int presetDefault = 1, presetOff = 2, presetFirst = 10;
} // namespace

const std::vector<VStripPresetInfo>& vstripPresets()
{
    static const auto list = []
    {
        std::vector<VStripPresetInfo> out;
        for (auto& p : vstrip::getFactoryPresets())
        {
            auto* obj = new juce::DynamicObject();
            for (auto& [id, value] : p.values) obj->setProperty (id, (double) value);
            out.push_back ({ p.name, p.category, juce::var (obj) });
        }
        return out;
    }();
    return list;
}

VocalBoothPanel::VocalBoothPanel (TimelineState& s) : state (s)
{
    auto setLabel = [this] (juce::Label& l, const juce::String& text, bool small = false)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (small ? lkc::Fonts::body (11.0f) : lkc::Fonts::body (12.0f, true));
        l.setColour (juce::Label::textColourId, small ? Pal::muted() : Pal::text());
        addAndMakeVisible (l);
    };
    setLabel (title, "Add vocal booth");
    title.setFont (lkc::Fonts::display (18.0f));
    setLabel (nameLabel, "Track name");
    setLabel (inputLabel, "Mic input");
    setLabel (phonesLabel, "Headphones");
    setLabel (phonesNote, "Headphones play the main mix on this interface.", true);
    setLabel (presetLabel, "VStrip preset");
    setLabel (bufferLabel, "Buffer size");
    setLabel (latency, {}, true);
    setLabel (monitorNote, {}, true);
    setLabel (boothNote, {}, true);

    name.setFont (lkc::Fonts::body (13.0f));
    name.setEscapeAndReturnKeysConsumed (false);   // Enter adds the track, Esc closes, as anywhere in the panel
    for (auto* c : { &input, &phones, &preset, &buffer }) addAndMakeVisible (*c);
    addAndMakeVisible (name);
    for (auto* t : { &directMonitor, &armNow, &reuseBooth, &vpitchBox })
    {
        t->setColour (juce::ToggleButton::textColourId, Pal::text());
        t->setColour (juce::ToggleButton::tickColourId, Pal::yellow());
        addAndMakeVisible (*t);
    }
    addAndMakeVisible (createButton);
    addAndMakeVisible (cancelButton);
    createButton.setToggleState (true, juce::dontSendNotification);

    help (input, "The interface input the mic is plugged into. Mono for one mic; a stereo pair records both inputs into one take.");
    help (directMonitor, "Tick this if your interface's direct monitor knob or switch is on: Campus then sets monitoring Off, so you do not hear yourself twice.");
    help (preset, "VStrip, the built-in vocal chain. Off keeps it in place, bypassed.");
    help (vpitchBox, "Adds VPitch before VStrip for the hard-tune sound while tracking. To fix notes after recording, use the Pitch tab instead (Ctrl+Shift+T).");
    help (buffer, "The audio device's buffer for the whole app. Smaller = less delay in the singer's headphones, more work for the computer.");
    help (reuseBooth, "Doubles and ad-libs: a new vocal track on the same input, preset and headphones.");

    // Hover tips: the short version of the help strip's text.
    name.setTooltip ("The new vocal track's name");
    input.setTooltip ("The interface input your mic is plugged into");
    phones.setTooltip ("The interface outputs the singer's headphones are on");
    directMonitor.setTooltip ("Tick if your interface's direct monitor is on, so you don't hear yourself twice");
    preset.setTooltip ("VStrip preset: the built-in vocal chain (Off keeps it, bypassed)");
    vpitchBox.setTooltip ("Add VPitch before VStrip for the hard-tune sound while you track");
    buffer.setTooltip ("Smaller = less delay in the headphones, more work for the computer (whole app)");
    armNow.setTooltip ("Arm the new track so Ctrl+Space records into it straight away");
    reuseBooth.setTooltip ("For doubles and ad-libs: a new vocal track with the same input, preset and headphones");
    createButton.setTooltip ("Add the vocal track (Enter)");
    cancelButton.setTooltip ("Close without adding a track (Esc)");

    directMonitor.onClick = [this] { updateLatency(); };
    reuseBooth.onClick = [this] { reuseBoothChanged(); };
    buffer.onChange = [this]
    {
        const int i = buffer.getSelectedItemIndex();
        if (i >= 0 && i < bufferSizes.size() && bufferSizes[i] != state.getTransport().getBufferSize())
            state.getTransport().setBufferSize (bufferSizes[i]);
        updateLatency();
    };
    createButton.onClick = [this] { create(); };
    cancelButton.onClick = [this] { if (onClose) onClose ({}); };
    setWantsKeyboardFocus (true);
}

VocalBoothPanel::~VocalBoothPanel() { stopTimer(); }

void VocalBoothPanel::prepare()
{
    auto& t = state.getTransport();
    auto song = state.getDocument().getSong();

    juce::StringArray labels;
    inputIds = vocal::inputChoices (t.getInputChannelNames(), &labels);
    input.clear (juce::dontSendNotification);
    for (int i = 0; i < labels.size(); ++i) input.addItem (labels[i], i + 1);
    input.setSelectedItemIndex (0, juce::dontSendNotification);

    // Headphones: only offered when the interface has a second output pair (Spec 8).
    const int pairs = t.getNumOutputPairs();
    hasCuePair = pairs >= 2;
    phones.clear (juce::dontSendNotification);
    for (int p = 1; p < pairs; ++p)
        phones.addItem ("Out " + juce::String (p * 2 + 1) + "+" + juce::String (p * 2 + 2), p);
    phones.setSelectedItemIndex (0, juce::dontSendNotification);
    phones.setVisible (hasCuePair);
    phonesNote.setVisible (! hasCuePair);

    preset.clear (juce::dontSendNotification);
    preset.addItem ("VStrip's default chain", presetDefault);
    juce::String category;
    int id = presetFirst;
    for (auto& p : vstripPresets())
    {
        if (p.category != category) { preset.addSectionHeading (p.category); category = p.category; }
        preset.addItem (p.name, id++);
    }
    preset.addSeparator();
    preset.addItem ("Off", presetOff);
    preset.setSelectedId (presetDefault, juce::dontSendNotification);

    bufferSizes = t.getBufferSizes();
    buffer.clear (juce::dontSendNotification);
    const int current = t.getBufferSize();
    for (int i = 0; i < bufferSizes.size(); ++i)
    {
        buffer.addItem (juce::String (bufferSizes[i]) + " samples", i + 1);
        if (bufferSizes[i] == current) buffer.setSelectedItemIndex (i, juce::dontSendNotification);
    }
    buffer.setEnabled (! bufferSizes.isEmpty());

    name.setText (vocal::nextVocalName (song), false);
    directMonitor.setToggleState (false, juce::dontSendNotification);
    armNow.setToggleState (true, juce::dontSendNotification);

    auto booth = vocal::existingBooth (song);
    existingBoothId = booth.isValid() ? booth.getId() : juce::String();
    reuseBooth.setVisible (booth.isValid());
    reuseBooth.setToggleState (booth.isValid(), juce::dontSendNotification);
    reuseBoothChanged();
    updateLatency();
    startTimerHz (4);
    resized();
}

void VocalBoothPanel::reuseBoothChanged()
{
    auto booth = state.getDocument().getSong().findTrack (existingBoothId);
    const bool reuse = booth.isValid() && reuseBooth.getToggleState();
    if (reuse)
    {
        const auto idx = inputIds.indexOf (booth.state[P::input].toString());
        if (idx >= 0) input.setSelectedItemIndex (idx, juce::dontSendNotification);
        directMonitor.setToggleState (booth.state[P::monitor].toString() == "off", juce::dontSendNotification);
        // VStrip is on insert 1, or insert 2 when the booth has VPitch in front of it.
        auto vs = booth.getStrip().getInsertInSlot (0);
        for (int slot = 0; slot < insertSlotsPerStrip; ++slot)
            if (auto ins = booth.getStrip().getInsertInSlot (slot); ins.isValid() && ins.getType() == InsertType::vstrip)
            {
                vs = ins;
                break;
            }
        const auto presetName = vs.getExtra().getProperty ("preset", {}).toString();
        preset.setSelectedId (vs.isBypassed() ? presetOff : presetDefault, juce::dontSendNotification);
        int id = presetFirst;
        for (auto& p : vstripPresets())
        {
            if (p.name == presetName) preset.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }
        boothNote.setText ("Same input, headphones and VStrip preset as " + booth.getName() + ". No second cue mix.", juce::dontSendNotification);
    }
    else
        boothNote.setText ({}, juce::dontSendNotification);
    input.setEnabled (! reuse);
}

void VocalBoothPanel::updateLatency()
{
    auto& t = state.getTransport();
    double ms = t.getRoundTripMs();
    const bool estimated = ms <= 0.0;
    if (estimated) ms = vocal::estimatedRoundTripMs (t.getBufferSize(), t.getDeviceSampleRate());
    juce::String text = (estimated ? "About " : "") + juce::String (ms, 1) + " ms round trip in the singer's headphones.";
    if (ms > vocal::latencyWarningMs) text << " That is a lot: try a smaller buffer size.";
    latency.setText (text, juce::dontSendNotification);
    latency.setColour (juce::Label::textColourId, ms > vocal::latencyWarningMs ? Pal::tangerine() : Pal::muted());
    monitorNote.setText (directMonitor.getToggleState()
                             ? "Monitoring will be Off: you hear yourself from the interface, not twice."
                             : "Monitoring will be Auto: you hear your voice through VStrip when armed.",
                         juce::dontSendNotification);
}

void VocalBoothPanel::timerCallback()
{
    if (isShowing()) updateLatency();
}

void VocalBoothPanel::create()
{
    BoothOptions o;
    o.name = name.getText().trim();
    if (o.name.isEmpty()) o.name = vocal::nextVocalName (state.getDocument().getSong());
    const int i = input.getSelectedItemIndex();
    o.input = i >= 0 && i < inputIds.size() ? inputIds[i] : "in1";
    o.withCueBus = hasCuePair && ! reuseBooth.getToggleState();
    o.directMonitoring = directMonitor.getToggleState();
    o.arm = armNow.getToggleState();
    o.vpitch = vpitchBox.getToggleState();
    const int pid = preset.getSelectedId();
    if (pid == presetOff) { o.vstripOff = true; o.vstripPreset = "Off"; }
    else if (pid >= presetFirst && pid - presetFirst < (int) vstripPresets().size())
    {
        const auto& p = vstripPresets()[(size_t) (pid - presetFirst)];
        o.vstripPreset = p.name;
        o.vstripParams = p.params;
    }
    // One armed vocal at a time for a booth: arming the new one disarms the others on that input.
    if (o.arm)
        for (auto& t : state.getDocument().getSong().getTracks())
            if (t.isArmed() && t.state[P::input].toString() == o.input)
                SongEditor (state.getDocument()).setArmed (t.getId(), false);
    const auto id = SongEditor (state.getDocument()).addVocalBooth (o);
    stopTimer();
    if (onClose) onClose (id);
}

void VocalBoothPanel::focusName()
{
    namebox::focusAndSelectAll (name);
}

bool VocalBoothPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose ({}); return true; }
    if (k == juce::KeyPress::returnKey) { create(); return true; }
    return true; // the booth panel keeps keys while it is open
}

void VocalBoothPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r.translated (0, 4), 12.0f);
    g.setColour (Pal::surface());
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (Pal::outline());
    g.drawRoundedRectangle (r, 12.0f, 1.0f);
    g.setColour (Pal::pink());
    g.fillRoundedRectangle (r.getX() + 20, r.getY() + 16, 4, 22, 2);
}

void VocalBoothPanel::resized()
{
    auto r = getLocalBounds().reduced (24, 16);
    title.setBounds (r.removeFromTop (28).withTrimmedLeft (8));
    r.removeFromTop (4);
    if (reuseBooth.isVisible()) { reuseBooth.setBounds (r.removeFromTop (24)); r.removeFromTop (2); }
    boothNote.setVisible (boothNote.getText().isNotEmpty());
    if (boothNote.isVisible()) boothNote.setBounds (r.removeFromTop (16));
    r.removeFromTop (6);
    auto row = [&] (juce::Label& l, juce::Component& c)
    {
        auto line = r.removeFromTop (28);
        l.setBounds (line.removeFromLeft (120));
        c.setBounds (line);
        r.removeFromTop (8);
    };
    row (nameLabel, name);
    row (inputLabel, input);
    {
        auto line = r.removeFromTop (28);
        phonesLabel.setBounds (line.removeFromLeft (120));
        phones.setBounds (line);
        phonesNote.setBounds (line);
        r.removeFromTop (8);
    }
    directMonitor.setBounds (r.removeFromTop (24));
    monitorNote.setBounds (r.removeFromTop (16).withTrimmedLeft (26));
    r.removeFromTop (10);
    row (presetLabel, preset);
    vpitchBox.setBounds (r.removeFromTop (24).withTrimmedLeft (120));
    r.removeFromTop (8);
    row (bufferLabel, buffer);
    latency.setBounds (r.removeFromTop (18).withTrimmedLeft (120));
    r.removeFromTop (8);
    armNow.setBounds (r.removeFromTop (24));
    auto buttons = getLocalBounds().reduced (24, 18).removeFromBottom (34);
    createButton.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (10);
    cancelButton.setBounds (buttons.removeFromRight (90));
}
} // namespace campus
