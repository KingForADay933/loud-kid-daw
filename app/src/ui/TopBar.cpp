// LKA Campus top bar. AGPLv3.
#include "TopBar.h"
#include "Keymap.h"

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
    help (boothButton, "Add a vocal track with VStrip ready to record (Spec 8). The full booth panel comes with recording.");

    stopButton.onClick = [this] { if (state.getTransport().isPlaying()) state.togglePlay(); else state.setPlayheadTick (0); };
    playButton.onClick = [this] { state.togglePlay(); };
    recordButton.onClick = [this] { state.playStartedAt = state.getTransport().getPositionSamples(); state.getTransport().record(); state.changed(); };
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

    for (auto* b : { &stopButton, &playButton, &recordButton, &loopButton, &patternButton, &songButton, &tempoButton,
                     &keyButton, &stayButton, &snapButton, &mixerButton, &boothButton })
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
    recordButton.setToggleState (t.isRecording(), juce::dontSendNotification);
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
    lcdArea = r.removeFromLeft (100).withSizeKeepingCentre (100, 36);
    r.removeFromLeft (8);
    place (patternButton, patternButton.idealWidth(), 30, 0);
    place (songButton, songButton.idealWidth(), 30);
    place (tempoButton, tempoButton.idealWidth(), 30);
    place (keyButton, keyButton.idealWidth(), 30, 14);
    place (stayButton, stayButton.idealWidth(), 30);
    place (snapButton, snapButton.idealWidth(), 30);

    auto right = r;
    boothButton.setBounds (right.removeFromRight (boothButton.idealWidth()).withSizeKeepingCentre (boothButton.idealWidth(), 34));
    right.removeFromRight (10);
    mixerButton.setBounds (right.removeFromRight (mixerButton.idealWidth()).withSizeKeepingCentre (mixerButton.idealWidth(), 30));
    right.removeFromRight (10);
    statusArea = right.removeFromRight (juce::jmin (150, right.getWidth())).withSizeKeepingCentre (juce::jmin (150, right.getWidth()), 34);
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
    tempoEditor->selectAll();
    tempoEditor->grabKeyboardFocus();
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
    tempoEditor->onReturnKey = [finish] { finish (true); };
    tempoEditor->onEscapeKey = [finish] { finish (false); };
    tempoEditor->onFocusLost = [finish] { finish (true); };
}

void TopBar::pickKey()
{
    static const char* roots[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    juce::PopupMenu menu, major, minor;
    for (int i = 0; i < 12; ++i)
    {
        major.addItem (1 + i, juce::String (roots[i]) + " major");
        minor.addItem (101 + i, juce::String (roots[i]) + " minor");
    }
    menu.addSubMenu ("Major", major);
    menu.addSubMenu ("Minor", minor);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyButton),
        [this] (int id)
        {
            if (id <= 0) return;
            const bool isMinor = id > 100;
            SongEditor (state.getDocument()).setKey (roots[(id - 1) % 100], isMinor ? "minor" : "major");
        });
}
} // namespace campus
