// LKA Campus top bar. AGPLv3.
#include "TopBar.h"
#include "NameBox.h"
#include "Keymap.h"
#include "PatternLogic.h"
#include "Tips.h"

namespace campus
{
namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }
}

TopBar::TopBar (TimelineState& s) : state (s)
{
    stopButton.setIcon (Icons::stop());
    playButton.setIcon (Icons::play());
    recordButton.setIcon (Icons::record());
    loopButton.setIcon (Icons::loop());
    tempoButton.setSmallText ("BPM");
    boothButton.setToggleState (true, juce::dontSendNotification); // always drawn filled pink (the call to action)

    help (stopButton, "Stop. Space stops too, and returns to where playback started (N stays where stopped).");
    help (playButton, "Play from the playhead. Space");
    help (recordButton, "Record. Ctrl+Space, F12 or numpad 3. Records the armed tracks (or the selected one) into the song's folder.");
    help (loopButton, "Loop the loop range in the ruler's top half. L loops the selection. Ctrl+L");
    help (patternButton, "Pattern mode: Space plays the open pattern (with the step grid, coming next).");
    help (songButton, "Song mode: Space plays the timeline.");
    help (tempoButton, "Tempo. Click to type a new one.");
    help (keyButton, "Song key. Click to pick one.");
    help (stayButton, "Stay where stopped: Space stops without going back to where playback started. N");
    help (snapButton, "Snap to the grid. The grid follows zoom, from bars down to 1/16. Hold Alt to drag without snap.");
    help (boothButton, "Add vocal booth: a vocal track with VStrip, the mic input, monitoring and buffer size in one step (Spec 8). Ctrl+Shift+B");
    help (rollButton, "Pre-roll | post-roll in bars. Pre-roll plays before every recording; post-roll plays after a selection or punch range ends. Ctrl+K turns both off and on.");
    help (punchButton, "Punch markers: Ctrl+Space records between the pink flags in the ruler (Shift-drag there to set them). Ctrl+Shift+P");
    help (loopRecButton, "Loop record: with the loop on, each cycle becomes a take; the last full one wins the comp. Alt+L");
    help (clickButton, "Metronome: plays in playback and recording when on, never recorded. Numpad 7");

    stopButton.onClick = [this] { if (state.getTransport().isPlaying()) state.togglePlay(); else state.setPlayheadTick (0); };
    playButton.onClick = [this] { state.togglePlay(); };
    recordButton.onClick = [this] { if (onCommand) onCommand (Command::record); };
    rollButton.onClick = [this] { pickRoll(); };
    punchButton.onClick = [this] { if (onCommand) onCommand (Command::togglePunch); };
    loopRecButton.onClick = [this] { if (onCommand) onCommand (Command::toggleLoopRecord); };
    midiButton.onClick = [this] { pickMidi(); };
    help (midiButton, "MIDI keyboard recording (Spec 16): overdub or replace, quantize as you play, and which keyboards Campus hears.");
    clickButton.onClick = [this] { if (onCommand) onCommand (Command::toggleMetronome); };
    autoButton.onClick = [this] { if (onCommand) onCommand (Command::suspendAutomation); };
    help (autoButton, "Automation (Spec 18): on, every lane plays. Click to suspend all of it and hear the song without automation.");
    captureButton.onClick = [this] { if (onCommand) onCommand (Command::capture); };
    help (captureButton, "Capture (Ctrl+Shift+C, Spec 19): playing, everything since play started becomes a take on the armed tracks "
                         "(or notes on an armed instrument); stopped, the last phrase goes to Captures in the browser. "
                         "The dot is lit while an armed input is being kept.");
    loopButton.onClick = [this]
    {
        auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
        const auto bar = state.map().ticksPerBar();
        const juce::int64 start = loop.isValid() ? (juce::int64) loop[P::start] : 0;
        const juce::int64 end = loop.isValid() ? (juce::int64) loop[P::end] : bar * 4;
        SongEditor (state.getDocument()).setLoop (start, end, ! (loop.isValid() && (bool) loop[P::enabled]));
    };
    patternButton.onClick = [this] { SongEditor (state.getDocument()).setPlayMode (PlayMode::pattern); };
    songButton.onClick = [this] { SongEditor (state.getDocument()).setPlayMode (PlayMode::song); };
    tempoButton.onClick = [this] { editTempo(); };
    keyButton.onClick = [this] { pickKey(); };
    stayButton.onClick = [this] { state.stayWhereStopped = ! state.stayWhereStopped; state.changed(); };
    snapButton.onClick = [this] { state.snap.enabled = ! state.snap.enabled; state.changed(); };
    boothButton.onClick = [this] { if (onAddVocalBooth) onAddVocalBooth(); };
    mixerButton.onClick = [this] { if (onToggleMixer) onToggleMixer(); };
    help (mixerButton, "Show or hide the mixer (F9): strips, inserts, sends and routing (Spec 10).");

    // Hover tips: the short name and keys (the help strip has the long version).
    using tips::withKeys;
    stopButton.setTooltip (withKeys ("Stop", Command::playStop) + ". When stopped, click to go back to the song start");
    playButton.setTooltip (withKeys ("Play from the playhead", Command::playStop));
    recordButton.setTooltip (withKeys ("Record the armed tracks", Command::record));
    loopButton.setTooltip (withKeys ("Loop on / off", Command::toggleLoop));
    captureButton.setTooltip (withKeys ("Capture what you just played, even if you weren't recording", Command::capture));
    patternButton.setTooltip ("Pattern mode: Space plays the open pattern");
    songButton.setTooltip ("Song mode: Space plays the timeline");
    tempoButton.setTooltip ("Tempo in BPM: click to type a new one");
    keyButton.setTooltip ("Song key: click to pick one (the piano roll and chords follow it)");
    stayButton.setTooltip (withKeys ("Stay where stopped instead of going back", Command::stayWhereStopped));
    snapButton.setTooltip (withKeys ("Snap to the grid on / off (hold Alt to drag without it)", Command::toggleSnap));
    rollButton.setTooltip (withKeys ("Pre- and post-roll in bars: click to choose", Command::togglePrePostRoll));
    punchButton.setTooltip (withKeys ("Punch markers: record only between the pink flags", Command::togglePunch));
    loopRecButton.setTooltip (withKeys ("Loop record: each loop becomes a new take", Command::toggleLoopRecord));
    midiButton.setTooltip ("MIDI keyboard recording: overdub or replace, quantize, and which keyboards Campus hears");
    clickButton.setTooltip (withKeys ("Metronome on / off", Command::toggleMetronome));
    autoButton.setTooltip ("Automation on / off for the whole song: click to hear it without automation");
    mixerButton.setTooltip (withKeys ("Show or hide the mixer", Command::toggleMixer));
    boothButton.setTooltip (withKeys ("Add vocal booth: a vocal track with mic, monitoring and VStrip set up in one step", Command::addVocalBooth));

    for (auto* b : { &stopButton, &playButton, &recordButton, &loopButton, &patternButton, &songButton, &tempoButton,
                     &keyButton, &stayButton, &snapButton, &mixerButton, &boothButton,
                     &rollButton, &punchButton, &loopRecButton, &midiButton, &clickButton, &autoButton, &captureButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    refresh();
}

void TopBar::refresh()
{
    auto song = state.getDocument().getSong();
    auto& t = state.getTransport();
    playButton.setToggleState (t.isPlaying() && ! t.isRecording(), juce::dontSendNotification);
    auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
    loopButton.setToggleState (loop.isValid() && (bool) loop[P::enabled], juce::dontSendNotification);
    const bool songMode = song.getPlayMode() == PlayMode::song;
    patternButton.setToggleState (! songMode, juce::dontSendNotification);
    songButton.setToggleState (songMode, juce::dontSendNotification);
    tempoButton.setButtonText (juce::String (song.getBpm(), juce::approximatelyEqual (song.getBpm(), std::floor (song.getBpm())) ? 0 : 2));
    const auto scale = song.getKeyScale();
    keyButton.setButtonText (song.getKeyRoot() + " " + scale);
    stayButton.setToggleState (state.stayWhereStopped, juce::dontSendNotification);
    snapButton.setToggleState (state.snap.enabled, juce::dontSendNotification);
    snapButton.setFilledWhenOn (false);
    stayButton.setFilledWhenOn (false);
    snapButton.setButtonText ("Snap " + gridName (state.gridTicks(), state.map().ticksPerBar()));
    auto barsText = [] (double b) { return juce::String (b, juce::approximatelyEqual (b, std::floor (b)) ? 0 : 1); };
    {
        // While a roll plays the chip says so, filled; otherwise it shows the lengths.
        using Phase = Transport::RollPhase;
        const auto phase = state.rollPhase();
        rollButton.setButtonText (phase == Phase::countIn ? juce::String ("Count-in")
                                  : phase == Phase::preRoll ? juce::String ("Pre-roll")
                                  : phase == Phase::postRoll ? juce::String ("Post-roll")
                                  : "Roll " + barsText (state.roll.prerollBars) + "|" + barsText (state.roll.postrollBars));
        rollButton.setToggleState (state.roll.enabled || phase != Phase::none, juce::dontSendNotification);
        rollButton.setFilledWhenOn (phase != Phase::none);
    }
    auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
    punchButton.setToggleState (punch.isValid() && (bool) punch[P::enabled], juce::dontSendNotification);
    loopRecButton.setToggleState (state.loopRecord, juce::dontSendNotification);
    clickButton.setToggleState (t.getMetronome(), juce::dontSendNotification);
    clickButton.setFilledWhenOn (false);
    {
        const bool suspended = state.getDocument().getSong().isAutomationSuspended();
        autoButton.setToggleState (! suspended, juce::dontSendNotification);
        autoButton.setFilledWhenOn (false);
        autoButton.setButtonText (suspended ? "Auto off" : "Auto");
    }
    {
        // The "Capture on" light (Spec 19): an armed input is being written to the capture buffer.
        const bool on = state.captureOn;
        captureButton.setToggleState (on, juce::dontSendNotification);
        captureButton.setFilledWhenOn (false);
        captureButton.setButtonText (on ? juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f Capture")) : juce::String ("Capture"));
    }
    // While punched in, the record button blinks pink (QuickPunch, R2).
    midiButton.setButtonText (juce::String (state.midiReplace ? "MIDI: replace" : "MIDI: overdub") + (state.midiQuantize ? ", Q" : "") + juce::String (juce::CharPointer_UTF8 (" \xe2\x96\xbe")));
    recordButton.setToggleState ((t.isRecording() || state.midiRecording) && (t.isPunchedIn() || (juce::Time::getMillisecondCounter() / 400) % 2 == 0),
                                 juce::dontSendNotification);
    resized();
    repaint (lcdArea);
    repaint (statusArea);
}

void TopBar::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (0, getHeight() - 1, getWidth(), 1);

    drawLogoTile (g, { 12.0f, 13.0f, 30.0f, 30.0f });
    g.setColour (lkc::T().wordmark);
    g.setFont (lkc::Fonts::display (17.0f));
    g.drawText ("Campus", 50, 11, 150, 20, juce::Justification::centredLeft);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (11.0f));
    g.drawText (title + ".campus" + (dirty ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa2")) : juce::String()),
                50, 30, 150, 14, juce::Justification::centredLeft, true);

    // separators
    g.setColour (Pal::outline());
    g.fillRect (stopButton.getX() - 8, 14, 1, 28);
    g.fillRect (stayButton.getX() - 8, 14, 1, 28);
    g.fillRect (rollButton.getX() - 8, 14, 1, 28);

    // position display
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (lcdArea.toFloat(), 7.0f);
    g.setColour (Pal::outline());
    g.drawRoundedRectangle (lcdArea.toFloat().reduced (0.5f), 7.0f, 1.0f);
    const auto samples = state.getTransport().getPositionSamples();
    const auto map = state.map();
    g.setColour (Pal::yellow());
    g.setFont (lkc::Fonts::body (15.0f, true));
    g.drawText (formatBarsBeats (map.samplesToTicks (samples), map), lcdArea.reduced (10, 2).withTrimmedBottom (14), juce::Justification::centredLeft);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (10.0f));
    g.drawText (formatTime (samples, map.getSampleRate()), lcdArea.reduced (10, 3).withTrimmedTop (18), juce::Justification::centredLeft);

    // engine status
    g.setFont (lkc::Fonts::body (11.0f));
    g.setColour (Pal::muted());
    g.drawFittedText (state.getTransport().getStatusText(), statusArea, juce::Justification::centredRight, 2);
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (12, 0);
    r.removeFromLeft (200);
    auto place = [&] (juce::Component& c, int w, int h, int gap = 6)
    {
        c.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, h));
        r.removeFromLeft (gap);
    };
    place (stopButton, 34, 34);
    place (playButton, 34, 34);
    place (recordButton, 34, 34);
    place (loopButton, 34, 34);
    place (captureButton, captureButton.idealWidth(), 30);
    lcdArea = r.removeFromLeft (100).withSizeKeepingCentre (100, 36);
    r.removeFromLeft (8);
    place (patternButton, patternButton.idealWidth(), 30, 0);
    place (songButton, songButton.idealWidth(), 30);
    place (tempoButton, tempoButton.idealWidth(), 30);
    place (keyButton, keyButton.idealWidth(), 30, 14);
    place (stayButton, stayButton.idealWidth(), 30);
    place (snapButton, snapButton.idealWidth(), 30, 14);
    place (rollButton, rollButton.idealWidth(), 30);
    place (punchButton, punchButton.idealWidth(), 30);
    place (loopRecButton, loopRecButton.idealWidth(), 30);
    place (midiButton, midiButton.idealWidth(), 30);
    place (clickButton, clickButton.idealWidth(), 30);
    place (autoButton, autoButton.idealWidth(), 30);

    auto right = r;
    boothButton.setBounds (right.removeFromRight (boothButton.idealWidth()).withSizeKeepingCentre (boothButton.idealWidth(), 34));
    right.removeFromRight (10);
    mixerButton.setBounds (right.removeFromRight (mixerButton.idealWidth()).withSizeKeepingCentre (mixerButton.idealWidth(), 30));
    right.removeFromRight (10);
    const int statusW = juce::jmax (0, juce::jmin (150, right.getWidth()));
    statusArea = right.removeFromRight (statusW).withSizeKeepingCentre (statusW, 34);
}

void TopBar::editTempo()
{
    tempoEditor = std::make_unique<juce::TextEditor>();
    tempoEditor->setFont (lkc::Fonts::body (13.0f, true));
    tempoEditor->setText (tempoButton.getButtonText(), false);
    tempoEditor->setInputRestrictions (6, "0123456789.");
    tempoEditor->setJustification (juce::Justification::centredLeft);
    tempoEditor->setBounds (tempoButton.getBounds());
    addAndMakeVisible (*tempoEditor);
    namebox::focusAndSelectAll (*tempoEditor);
    auto finish = [this] (bool commit)
    {
        if (tempoEditor == nullptr) return;
        if (commit)
        {
            auto r = SongEditor (state.getDocument()).setTempo (tempoEditor->getText().getDoubleValue());
            if (r.failed()) { state.transientMessage = r.getErrorMessage(); state.changed(); }
        }
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TopBar> (this)] { if (sp) sp->tempoEditor.reset(); });
    };
    namebox::wireCommitCancel (*tempoEditor, finish);
}

void TopBar::pickRoll()
{
    juce::PopupMenu m, pre, post;
    const double choices[] { 0, 0.5, 1, 2, 4 };
    for (int i = 0; i < 5; ++i)
    {
        const auto label = choices[i] == 0 ? juce::String ("None") : juce::String (choices[i], choices[i] < 1 ? 1 : 0) + (choices[i] == 1 ? " bar" : " bars");
        pre.addItem (10 + i, label, true, juce::approximatelyEqual (state.roll.prerollBars, choices[i]));
        post.addItem (20 + i, label, true, juce::approximatelyEqual (state.roll.postrollBars, choices[i]));
    }
    m.addItem (1, "Pre- and post-roll on", true, state.roll.enabled);
    m.addSeparator();
    m.addSubMenu ("Pre-roll", pre);
    m.addSubMenu ("Post-roll", post);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (rollButton), [this, choices] (int id)
    {
        if (id == 1) { if (onCommand) onCommand (Command::togglePrePostRoll); return; }
        if (id >= 10 && id < 15) state.roll.prerollBars = choices[id - 10];
        else if (id >= 20 && id < 25) state.roll.postrollBars = choices[id - 20];
        else return;
        state.roll.enabled = true;
        state.pushRecordSettings();
        state.changed();
    });
}

void TopBar::pickKey()
{
    // Spec 15: nine scales, each a submenu of the 12 roots; the current key is ticked.
    static const char* roots[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto current = patterns::SongKey::of (state.getDocument().getSong());
    const auto& all = patterns::scales();
    juce::PopupMenu menu;
    for (size_t si = 0; si < all.size(); ++si)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 12; ++i)
            sub.addItem ((int) si * 100 + i + 1, juce::String (roots[i]) + " " + all[si].id, true,
                         current.scale == all[si].scale && current.root == i);
        if (si == 2 || si == 6) menu.addSeparator();   // major/minor, then the modes, then pentatonics and blues
        menu.addSubMenu (juce::String (all[si].id).substring (0, 1).toUpperCase() + juce::String (all[si].id).substring (1),
                         sub, true, nullptr, current.scale == all[si].scale);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyButton),
        [this] (int id)
        {
            if (id <= 0) return;
            const auto& list = patterns::scales();
            const auto si = (size_t) ((id - 1) / 100);
            if (si >= list.size()) return;
            SongEditor (state.getDocument()).setKey (roots[(id - 1) % 100], list[si].id);
        });
}
void TopBar::pickMidi()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Recording a MIDI keyboard");
    menu.addItem (1, "Overdub: each loop adds notes", true, ! state.midiReplace);
    menu.addItem (2, "Replace: each loop clears the row first", true, state.midiReplace);
    menu.addSeparator();
    menu.addItem (3, "Quantize as I play (to the piano roll's snap)", true, state.midiQuantize);
    menu.addSeparator();
    const auto inputs = state.getTransport().getMidiInputNames();
    menu.addSectionHeader (inputs.isEmpty() ? "No MIDI keyboard found" : "Listening to");
    for (auto& name : inputs) menu.addItem (-1, name, false);
    menu.addItem (-1, "Arm an instrument track (R) and press Ctrl+Space", false);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (midiButton), [this] (int id)
    {
        if (id == 1) state.midiReplace = false;
        else if (id == 2) state.midiReplace = true;
        else if (id == 3) state.midiQuantize = ! state.midiQuantize;
        else return;
        state.changed();
    });
}
} // namespace campus
