// LKA Campus main component. AGPLv3.
#include "MainComponent.h"
#include "ClipFxStrip.h"
#include "ClipGain.h"
#include "ExportPanel.h"
#include "AudioImport.h"
#include "PluginsWindow.h"
#include "Vst3Insert.h"
#include "Snapshot.h"
#include "EngineTransport.h"
#include "StarterKit.h"

namespace campus
{
namespace
{
enum MenuIds
{
    fileMenuBase = 100, editMenuBase = 200, viewMenuBase = 300, trackMenuBase = 400,
    followPage = 900, followSmooth, addInstrument, addAudio, addVocal, addBus, addFxBus, add808,
    captureLength1, captureLength5, captureLength15
};

juce::String withKey (Command c) { return bindingFor (c).keyText.upToFirstOccurrenceOf (",", false, false).upToFirstOccurrenceOf (" (", false, false); }
} // namespace

MainComponent::MainComponent (std::unique_ptr<Transport> t)
    : transport (std::move (t)), state (session.getDocument(), *transport),
      topBar (state), browser (state), timeline (state, waveforms),
      mixer (state, dynamic_cast<MixerAudio*> (transport.get()))
{
    refresher.fn = [this]
    {
        // Mid-drag on the lanes only the timeline has to keep up with the mouse. The other panels
        // catch up when the button is let go (timerCallback makes sure of it).
        if (timeline.getCanvas().isDragging())
        {
            refreshAfterDrag = true;
            refreshView();
            timeline.getHeaders().repaint();
        }
        else refreshAll();
    };
    viewRefresher.fn = [this] { refreshView(); };
    juce::LookAndFeel::setDefaultLookAndFeel (&look.laf);
    setLookAndFeel (&look.laf);
    setWantsKeyboardFocus (true);
    setOpaque (true);

    addAndMakeVisible (topBar);
    addAndMakeVisible (browser);
    addAndMakeVisible (timeline);
    addAndMakeVisible (bottom);
    addChildComponent (edgeStrip);

    // The step grid and piano roll, docked under the timeline (Specs 6, 13).
    bottom.addTab ("Step grid", grid, "Step grid (F6): left-click steps on, right-click off, drag to paint, scroll for velocity. Ctrl+D clones, Ctrl+Shift+D doubles.");
    bottom.addTab ("Piano roll", piano, "Piano roll (F7): P draws, drag to move, right edge stretches, right-click deletes. Up / Down move in key. Q quantizes.");
    bottom.onLayoutChanged = [this] { resized(); };
    patternUi.onOpenPianoRoll = [this] { bottom.showTab (1); piano.frameNotes(); piano.grabKeyboardFocus(); };
    patternUi.onOpenGrid = [this] { bottom.showTab (0); grid.grabKeyboardFocus(); };
    patternUi.onShowInMixer = [this] (const juce::String& trackId) { setMixerOpen (true, bottom.isMaximised()); mixer.selectStrip (trackId); };
    piano.onToggleMaximise = [this] { bottom.setMaximised (! bottom.isMaximised()); };
    bottom.addTab ("Mixer", mixer, "Mixer (F9): click a strip's name for its routing, double-click to rename, drag to reorder. Inserts: click to open, dot to bypass. Faders: double-click for 0 dB.");
    bottom.addTab ("Pitch", pitchPanel, "Pitch (Ctrl+Shift+T): drag a note to move it (Alt: free), double-click corrects it, Alt-click splits, J joins, Ctrl+T tunes the selection, Delete resets.");
    pitchPanel.onToggleMaximise = [this] { bottom.setMaximised (! bottom.isMaximised()); };
    pitchPanel.onMessage = [this] (const juce::String& text)
    {
        state.transientMessage = text;
        messageShownAt = 0;
        repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
    };
    analyses.onAnalysed = [this]
    {
        // A take's notes are ready: the editor shows them, and clips waiting for them start tuning.
        if (auto* et = dynamic_cast<EngineTransport*> (transport.get())) et->clipProcessorsChanged();
        pitchPanel.analysesChanged();
        piano.refresh();   // Vocal ghosts (Spec 15)
    };
    patternUi.analyses = &analyses;
    if (auto* et = dynamic_cast<EngineTransport*> (transport.get())) et->setClipProcessorSource (tunedClips.source());
    mixer.onMessage = [this] (const juce::String& text)
    {
        state.transientMessage = text;
        messageShownAt = 0;
        repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
    };
    // Plug-in windows (Spec 11 addendum): a press on this window closes unpinned ones, and with
    // "Keys: Campus" the shortcuts work while a plug-in window has focus.
    mixer.isCampusWindow = [this] (juce::Component* top) { return top != nullptr && top == getTopLevelComponent(); };
    mixer.onPluginWindowKey = [this] (const juce::KeyPress& k) { return keyFromPluginWindow (k); };
    mixer.onPluginWindowKeyUp = [this] { keyStateChanged (false); };
    juce::Desktop::getInstance().addFocusChangeListener (this);
    topBar.onToggleMixer = [this] { perform (Command::toggleMixer); };
    bottom.onTabChanged = [this] (int tab)
    {
        // The mixer's strips need more height than the grid: grow the panel when it shows.
        if (tab == mixerTab && ! bottom.isCollapsed() && bottom.getPanelHeight() < MixerPanel::defaultHeight + BottomPanel::tabHeight)
        {
            bottom.setPanelHeight (MixerPanel::defaultHeight + BottomPanel::tabHeight);
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp) sp->resized(); });
        }
        if (tab != mixerTab && tab != pitchTab) lastPatternTab = tab;
        topBar.setMixerOpen (isTabShowing (mixerTab));
        if (bottom.isCollapsed()) grabKeyboardFocus();
    };

    state.onChanged = [this] { refresher.triggerAsyncUpdate(); };
    state.onViewChanged = [this] { viewRefresher.triggerAsyncUpdate(); };
    session.onSongReplaced = [this] { songReplaced(); };
    session.onSongClosing = [this] { saveViewSizes(); importJob.reset(); transport->setSong (nullptr); };
    session.onNotice = [this] (const juce::String& text)
    {
        state.transientMessage = text;
        messageShownAt = 0;
        state.changed();
    };
    session.onTitleChanged = [this] { saveViewSizes(); refreshAll(); };
    session.isRecording = [this] { return transport->isRecording(); };
    session.onBeforeSave = [this] { mixer.capturePluginStates(); saveViewSizes(); };
    transport->songFolder = [this]
    {
        if (auto* f = session.getFolder()) return f->getFolder();
        return juce::File();
    };
    transport->onProblem = [this] (const juce::String& text)
    {
        state.transientMessage = text;
        messageShownAt = 0;
        state.changed();
    };
    transport->onRecordingFinished = [this]
    {
        // Spec 14 default 3: a vocal pass is analysed as soon as it ends.
        syncPitchFolder();
        state.changed();
    };
    waveforms.onReady = [this] { timeline.getCanvas().repaint(); };

    auto& canvas = timeline.getCanvas();
    canvas.resolveAudio = [this] (const AudioFile& a)
    {
        if (auto* f = session.getFolder()) return f->resolve (a.getFile());
        return juce::File();
    };
    canvas.onFilesDropped = [this] (const juce::StringArray& files, juce::String lane, juce::int64 tick) { importFiles (files, lane, tick); };
    canvas.onOpenPattern = [this] (const juce::String& patternId) { openPattern (patternId); };
    canvas.onOpenPitch = [this] (const juce::String& track, const juce::String& take, const juce::String& clip) { openPitch (track, take, clip); };
    canvas.onOpenClipFx = [this] (const juce::String& ownerId, juce::Rectangle<int> area) { ClipFxStrip::show (mixer, ownerId, area); };
    timeline.getHeaders().onTune = [this] (const juce::String& track) { openPitch (track, {}, {}); };
    // Spec 18: showing a lane scrolls the timeline to it.
    state.onRevealLane = [this] (const juce::String& laneId)
    {
        for (auto& r : state.layoutRows())
            for (auto& l : r.autoLanes)
                if (l.laneId == laneId)
                {
                    const int viewH = juce::jmax (100, timeline.getCanvas().getHeight());
                    if (l.y < state.verticalScroll || l.y + l.height > state.verticalScroll + viewH)
                        state.verticalScroll = juce::jmax (0, l.y + l.height - viewH + 20);
                    state.changed();
                    return;
                }
    };
    browser.onImportAudio = [this] { importWithChooser(); };
    browser.onToggleAutoHide = [this] { perform (Command::toggleBrowserAutoHide); };
    edgeStrip.onPress = [this] { showBrowser (false); };
    edgeStrip.setTooltip (tips::withKeys ("Sound browser", Command::toggleBrowser));
    edgeStrip.getProperties().set ("help", "Sound browser: rest the mouse here to open it. F8 opens it too, Shift+F8 or its pin keeps it open.");
    openLibrary();
    topBar.onAddVocalBooth = [this] { showBoothPanel(); };
    topBar.onCommand = [this] (Command c) { perform (c); };
    state.onAddVocalBooth = [this] { showBoothPanel(); };
    state.onOpenInstrument = [this] (const juce::String& id) { mixer.openInstrumentWhenLoaded (id); };
    state.onChangeInstrument = [this] (const juce::String& id) { mixer.showInstrumentMenu (id); };
    state.onRender = [this] (const render::Request& r, bool consolidate) { requestRender (r, consolidate); };
    state.onCancelRender = [this] (const juce::String& trackId) { cancelRender (trackId); };
    addChildComponent (booth);
    booth.onClose = [this] (const juce::String& id)
    {
        booth.setVisible (false);
        if (id.isNotEmpty())
        {
            state.selectedTracks = { id };
            auto t = session.getDocument().getSong().findTrack (id);
            state.transientMessage = t.getName() + " is ready" + (t.isArmed() ? " and armed" : "")
                                   + ". Select a range and press Ctrl+Space to record, or Ctrl+Space while the beat plays to punch in.";
        }
        grabKeyboardFocus();
        state.changed();
    };
    timeline.getHeaders().onRevealAudio = [this] (const juce::String& audioId)
    {
        auto a = session.getDocument().getSong().findAudioFile (audioId);
        if (auto* f = session.getFolder(); f != nullptr && a.isValid()) f->resolve (a.getFile()).revealToUser();
    };
    state.pushRecordSettings();

    songReplaced();
    startTimerHz (60);
    setSize (1440, 880);
}

MainComponent::~MainComponent()
{
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    stopTimer();
    importJob.reset();                 // stops the conversion; the half-written WAV is removed
    libraryScanner.reset();            // its worker stops before the index it writes to goes
    libraryIndex.onChanged = nullptr;
    if (auto* et = dynamic_cast<EngineTransport*> (transport.get())) et->setClipProcessorSource (nullptr);
    analyses.onAnalysed = nullptr;
    transport->setSong (nullptr);
    session.getDocument().onStructureChanged = nullptr;
    session.getDocument().onParameterChanged = nullptr;
    setLookAndFeel (nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainComponent::syncPitchFolder()
{
    juce::File folder;
    if (auto* f = session.getFolder()) folder = f->getFolder();
    analyses.setSongFolder (folder);
    if (folder != juce::File()) analyses.queueVocalTakes (session.getDocument().getSong(), folder);
}

void MainComponent::openPitch (const juce::String& trackId, const juce::String& takeId, const juce::String& clipId)
{
    syncPitchFolder();
    if (clipId.isNotEmpty()) pitchPanel.openClip (clipId);
    else pitchPanel.openTrack (trackId, takeId);
    bottom.showTab (pitchTab);
    pitchPanel.grabKeyboardFocus();
    state.changed();
}

void MainComponent::openPitchForScene (const juce::String& trackId)
{
    openPitch (trackId, {}, {});
    analyses.waitUntilIdle (10000);
    pitchPanel.analysesChanged();
    // Tune the first half of the notes so the picture shows tuned and as-sung notes side by side.
    std::vector<PitchPanel::NoteRef> all;
    for (auto& p : pitchPanel.getPieces())
        for (auto& n : p.notes) all.push_back ({ p.clipId, n.start });
    pitchPanel.selection.clear();
    for (size_t i = 0; i < all.size() / 2; ++i) pitchPanel.selection.insert (all[i]);
    pitchPanel.tuneSelected();
    pitchPanel.selection.clear();
    if (all.size() > 2) pitchPanel.selection.insert (all[all.size() / 2 + 1]);
    pitchPanel.refresh();
}

void MainComponent::songReplaced()
{
    // A render of the old song has nowhere to go (Spec 21).
    if (renderer != nullptr) renderer->cancel();
    renderer.reset();
    renderQueue.clear();
    state.rendering.clear();
    auto& doc = session.getDocument();
    doc.onStructureChanged = [this] { refresher.triggerAsyncUpdate(); };
    doc.onParameterChanged = [this] (const juce::ValueTree&, const juce::Identifier&) { refresher.triggerAsyncUpdate(); };
    waveforms.clear();
    clipboard = {};
    state.setDocument (doc);
    loadViewSizes();
    mixer.songReplaced();
    pushCurrentPatterns();
    if (bypassPluginOnOpen.isNotEmpty())
    {
        // Crash recovery (Spec 11): the plug-in Campus died in opens bypassed, so the song opens.
        int n = 0;
        for (auto& t : doc.getSong().getTracks())
            for (auto& ins : t.getStrip().getInserts())
                if (ins.getType() == InsertType::vst3 && ins.getPluginName() == bypassPluginOnOpen && ! ins.isBypassed())
                {
                    SongEditor (doc).setInsertBypass (t.getId(), ins.getSlot(), true);
                    ++n;
                }
        if (n > 0) state.transientMessage = bypassPluginOnOpen + " is bypassed after the crash. Click its dot to turn it back on.";
    }
    refreshAll();
}

juce::File MainComponent::viewSizesFile() const
{
    auto* f = session.getFolder();
    return f != nullptr ? f->getSubfolder ("Cache").getChildFile ("view-sizes.json") : juce::File();
}

void MainComponent::loadViewSizes()
{
    const auto file = viewSizesFile();
    if (file.existsAsFile()) state.trackSizes = sizes::Sizes::fromJson (file.loadFileAsString());
}

void MainComponent::saveViewSizes()
{
    // Best effort: a file that can't be written only means default sizes on the next open.
    const auto file = viewSizesFile();
    if (file == juce::File()) return;
    const auto text = state.trackSizes.toJson();
    if (file.existsAsFile() ? file.loadFileAsString() == text : text == sizes::Sizes().toJson()) return;
    file.getParentDirectory().createDirectory();
    writeFileAtomically (file, text);
}

void MainComponent::showExport()
{
    auto& doc = session.getDocument();
    const auto map = doc.getSong().getTempoMap();
    ExportPanel::Context c;
    c.doc = &doc;
    if (auto* f = session.getFolder()) c.songFolder = f->getFolder();
    c.songName = session.getSongName();
    c.factory = renderFactory;
    const auto loop = doc.getTree().getChildWithName (NodeType::Loop);
    if (loop.isValid() && (juce::int64) loop[P::end] > (juce::int64) loop[P::start])
        c.loop = { map.ticksToSamples ((juce::int64) loop[P::start]), map.ticksToSamples ((juce::int64) loop[P::end]) };
    if (! state.range.isEmpty())
        c.selection = { map.ticksToSamples (state.range.start), map.ticksToSamples (state.range.end) };
    engine::SnapshotOptions opts;
    opts.clipProcessor = tunedClips.source();   // also queues any tuned clip's analysis that is missing
    c.contentEnd = engine::makeSnapshot (doc.getSong(), c.songFolder, opts).contentEnd;
    c.clipProcessor = tunedClips.source();
    c.beforeRender = [this]
    {
        if (transport->isPlaying()) transport->stop();
        analyses.waitUntilIdle (120000);   // tuned clips export tuned, never as sung (Spec 14)
        mixer.capturePluginStates();   // the export loads each VST3 with what the user hears now
    };
    ExportPanel::show (std::move (c));
}

void MainComponent::openLibrary()
{
    // Spec 20: Documents/Loud Kid Audio/Campus/Library, shared by all songs. If it can't open,
    // the browser still lists this song, patterns and plug-ins.
    libraryRefresher.fn = [this] { browser.libraryChanged(); };
    const auto dbFile = library::LibraryIndex::defaultFolder().getChildFile ("Library.db");
    if (auto r = libraryIndex.open (dbFile); r.failed())
    {
        state.transientMessage = r.getErrorMessage();
        browser.setLibrary (nullptr, nullptr);
        return;
    }
    // The starter kit and Captures are always places; a kit found somewhere new (another build)
    // replaces the old one.
    const auto kitDir = kit::folder();
    for (auto& p : libraryIndex.places())
        if (p.kind == "kit" && juce::File (p.path) != kitDir) libraryIndex.removePlace (p.path);
    if (kitDir != juce::File()) libraryIndex.addPlace (kitDir, "kit");
    libraryIndex.addPlace (BrowserPanel::capturesFolder(), "captures");
    // Called from the scanner's thread: AsyncUpdater brings it to the message thread, coalesced.
    libraryIndex.onChanged = [this] { libraryRefresher.triggerAsyncUpdate(); };
    libraryScanner = std::make_unique<library::LibraryScanner> (libraryIndex);
    libraryScanner->onProgress = [this] { libraryRefresher.triggerAsyncUpdate(); };
    libraryScanner->rescanAll();
    browser.setLibrary (&libraryIndex, libraryScanner.get());
    setBrowserAutoHide (libraryIndex.pref ("browser.autoHide") == "1");
    browser.selectedRowNote = [this] { return grid.selectedRowNote(); };
    patternUi.library = &libraryIndex;
    patternUi.padFileFor = [this] (const juce::File& f, juce::String& error) { return padFileFor (f, error); };
}

juce::String MainComponent::padFileFor (const juce::File& f, juce::String& error)
{
    if (f.getParentDirectory() == kit::folder()) return "starter:" + f.getFileName();
    auto* folder = session.getFolder();
    // An unsaved song has no Audio/ yet: the pad plays the library file where it is.
    if (folder == nullptr) return f.getFullPathName();
    // Already copied into this song for another pad: use that copy again.
    for (auto& t : session.getDocument().getSong().getTracks())
        if (auto* pads = t.getInstrument().getExtra().getProperty ("pads", {}).getDynamicObject())
            for (auto& p : pads->getProperties())
            {
                const auto file = p.value.getProperty ("file", {}).toString();
                if (p.value.getProperty ("source", {}).toString() == f.getFullPathName() && file.startsWith ("song:")
                    && kit::resolve (file).existsAsFile())
                    return file;
            }
    // Spec 2's import rule: a WAV at the song's rate, copied into Audio/.
    audioimport::Imported imported;
    if (auto r = audioimport::importInto (f, folder->getSubfolder ("Audio"), session.getDocument().getSong().getSampleRate(), imported); r.failed())
    {
        error = r.getErrorMessage();
        return {};
    }
    return "song:" + folder->relativePathOf (imported.file);
}

void MainComponent::pushCurrentPatterns()
{
    // Pattern mode (Spec 6) plays each instrument track's current pattern: the one last picked
    // in the browser or placed on the track.
    for (auto& t : session.getDocument().getSong().getTracks())
        if (t.getType() == TrackType::instrument)
            transport->setCurrentPattern (t.getId(), state.sourceForTrack (t));
}

void MainComponent::refreshAll()
{
    refreshAfterDrag = false;
    pushCurrentPatterns();
    topBar.setSongTitle (session.getSongName(), session.getDocument().isDirty());
    topBar.refresh();
    browser.refresh();
    timeline.refresh();
    grid.refresh();
    piano.refresh();
    mixer.refresh();
    syncPitchFolder();
    pitchPanel.refresh();
    topBar.setMixerOpen (isTabShowing (mixerTab));
    if (onTitleChanged)
        onTitleChanged (session.getSongName() + (session.getDocument().isDirty() ? " *" : "") + " - Campus");
    menuItemsChanged();
    repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
}

void MainComponent::refreshView()
{
    if (timeline.refreshView()) topBar.refresh();   // zoomed: the Snap button names the grid
    repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
}

// ---- Layout and painting -----------------------------------------------------------------------

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    if (! state.helpStripOn) return;
    auto r = getLocalBounds().removeFromBottom (helpHeight);
    g.setColour (Pal::surface());
    g.fillRect (r);
    g.setColour (Pal::outline());
    g.fillRect (r.removeFromTop (1));
    const bool isMessage = state.transientMessage.isNotEmpty();
    g.setColour (isMessage ? Pal::yellow() : Pal::muted());
    g.setFont (lkc::Fonts::body (12.0f, isMessage));
    g.drawText (isMessage ? state.transientMessage : lastHelp, r.reduced (12, 0), juce::Justification::centredLeft, true);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    if (state.helpStripOn) r.removeFromBottom (helpHeight);
    topBar.setBounds (r.removeFromTop (topHeight));
    // Maximise gives the bottom panel the whole window below the transport bar (Specs 6, 13).
    const bool maxed = bottom.isMaximised();
    layoutBrowser (r);
    timeline.setVisible (! maxed);
    if (maxed) { bottom.setBounds (r); return; }
    const int h = bottom.isCollapsed() ? BottomPanel::tabHeight : juce::jlimit (BottomPanel::minHeight, juce::jmax (BottomPanel::minHeight, r.getHeight() - 160), bottom.getPanelHeight());
    bottom.setBounds (r.removeFromBottom (h));
    timeline.setBounds (r);
    if (booth.isVisible())
        booth.setBounds (juce::Rectangle<int> (VocalBoothPanel::panelWidth, VocalBoothPanel::panelHeight)
                             .withCentre (getLocalBounds().getCentre()).withY (topHeight + 40));
}

void MainComponent::layoutBrowser (juce::Rectangle<int>& r)
{
    edgeStrip.setVisible (browserAutoHide);
    if (! browserAutoHide)
    {
        // Docked: a column of its own, except under a maximised bottom panel.
        const bool show = browserOpen && ! bottom.isMaximised();
        browser.setVisible (show);
        if (show) browser.setBounds (r.removeFromLeft (browserWidth));
        return;
    }
    // Auto-hide: only the strip takes room; the open browser lies over what is beside it, also
    // over a maximised step grid, so sounds can be dragged onto its rows.
    browser.setBounds (r.withWidth (browserWidth).withX (browserOpen ? r.getX() : r.getX() - browserWidth));
    edgeStrip.setBounds (r.removeFromLeft (edgeWidth));
    // A sound being dragged comes from the browser, so it moves out of the window but stays
    // visible until the drop.
    browser.setVisible (browserOpen || isDragAndDropActive());
    if (browserOpen)
    {
        browser.toFront (false);
        if (booth.isVisible()) booth.toFront (false);
    }
}

void MainComponent::setBrowserAutoHide (bool on)
{
    if (on != browserAutoHide)
    {
        browserAutoHide = on;
        libraryIndex.setPref ("browser.autoHide", on ? "1" : "0");
        browser.setAutoHide (on);
        // Turned on from its own pin, the mouse is on it: it goes when the mouse does.
        if (on && browser.isMouseOver (true)) browserEdge.show (false);
        else browserEdge.hide();
        browserOpen = on ? browserEdge.isOpen() : true;
    }
    resized();
}

void MainComponent::showBrowser (bool stay)
{
    if (browserAutoHide) browserEdge.show (stay);
    if (! browserOpen) { browserOpen = true; resized(); }
}

void MainComponent::hideBrowser()
{
    browserEdge.hide();
    if (browser.hasKeyboardFocus (true)) grabKeyboardFocus();   // shortcuts keep working
    browserOpen = false;
    resized();
}

void MainComponent::updateBrowserEdge()
{
    if (! browserAutoHide) return;
    if (! browserOpen && browser.isVisible() && ! isDragAndDropActive()) resized();   // the drop is done
    EdgePanel::Input in;
    in.overEdge = edgeStrip.isMouseOver();
    in.dragging = isDragAndDropActive();
    // During a drag the mouse belongs to the browser wherever it is, so ask where it is.
    in.overPanel = browserOpen && (in.dragging ? browser.getLocalBounds().contains (browser.getMouseXYRelative()) : browser.isMouseOver (true));
    in.mouseDown = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown();
    in.clicks = juce::Desktop::getInstance().getMouseButtonClickCounter();
    in.menuOpen = juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0;
    in.typing = browser.isTyping();
    in.nowMs = juce::Time::getMillisecondCounter();
    if (! browserEdge.update (in)) return;
    if (browserEdge.isOpen()) showBrowser (false);
    else hideBrowser();
}

void MainComponent::EdgeStrip::paint (juce::Graphics& g)
{
    const bool over = isMouseOver();
    g.fillAll (over ? Pal::raised() : Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
    // An arrow half way down says something opens here.
    const auto c = getLocalBounds().toFloat().getCentre().translated (-0.5f, 0.0f);
    juce::Path arrow;
    arrow.startNewSubPath (c.x - 1.5f, c.y - 5.0f);
    arrow.lineTo (c.x + 1.5f, c.y);
    arrow.lineTo (c.x - 1.5f, c.y + 5.0f);
    g.setColour (over ? Pal::yellow() : Pal::muted());
    g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void MainComponent::showBoothPanel()
{
    booth.prepare();
    booth.setVisible (true);
    booth.toFront (true);
    resized();
    booth.focusName();
}

void MainComponent::startRecording()
{
    auto& doc = session.getDocument();
    auto song = doc.getSong();
    auto& t = *transport;

    // Spec 16: an armed instrument track records the MIDI keyboard. Pattern mode records only
    // that; Song mode can run beside an audio pass.
    Track armedInstrument;
    bool audioArmed = false;
    for (auto& tr : song.getTracks())
    {
        if (! tr.isArmed()) continue;
        if (tr.getType() == TrackType::instrument && ! armedInstrument.isValid()) armedInstrument = tr;
        if (tr.getType() == TrackType::vocal || tr.getType() == TrackType::audio) audioArmed = true;
    }
    if (! vocal::anyArmed (song) && ! state.selectedTracks.isEmpty())
        if (auto sel = song.findTrack (state.selectedTracks[0]); sel.getType() == TrackType::instrument)
        {
            SongEditor (doc).setArmed (sel.getId(), true);   // R1 for instrument tracks
            armedInstrument = doc.getSong().findTrack (sel.getId());
        }
    if (armedInstrument.isValid() && midiSession == nullptr)
    {
        const bool patternMode = song.getPlayMode() == PlayMode::pattern;
        if (! startMidiRecording (armedInstrument, audioArmed && ! patternMode)) return;
        if (patternMode || ! audioArmed) { state.changed(); return; }
    }
    else if (midiSession != nullptr && ! audioArmed)
    {
        return;   // already recording MIDI; Space stops
    }

    if (t.isPlaying())
    {
        // QuickPunch without a mode (R2): punch in, and on the next press out; Space stops.
        t.record();
        state.changed();
        return;
    }
    // R1: nothing armed: arm the selected Vocal or Audio track, else open the booth panel.
    if (! vocal::anyArmed (song))
    {
        const auto id = vocal::trackToArm (song, state.selectedTracks.isEmpty() ? juce::String() : state.selectedTracks[0]);
        if (id.isEmpty()) { showBoothPanel(); return; }
        SongEditor (doc).setArmed (id, true);
    }
    state.playStartedAt = t.getPositionSamples();
    state.pushRecordSettings();
    // Punch markers win, then the selection (it stays after the pass, R3), else from the playhead.
    const auto map = state.map();
    auto range = vocal::recordRange (song, { state.range.start, state.range.end });
    const auto plan = vocal::rollPlan (range, map.samplesToTicks (t.getPositionSamples()), state.roll, map.ticksPerBar());
    const auto loop = doc.getTree().getChildWithName (NodeType::Loop);
    const bool looping = state.loopRecord && loop.isValid() && (bool) loop[P::enabled]
                      && (! range || (range->start == (juce::int64) loop[P::start] && range->end == (juce::int64) loop[P::end]));
    if (song.getPlayMode() == PlayMode::song)
    {
        // Say and show what is about to happen: the song starting early is easy to miss. Set first,
        // so a problem starting the pass replaces the message.
        state.beginRoll (looping ? vocal::rollPlan (std::nullopt, (juce::int64) loop[P::start], state.roll, map.ticksPerBar()) : plan);
        if (const auto text = vocal::describeRoll (*state.activeRoll, map); text.isNotEmpty())
        {
            state.transientMessage = text;
            messageShownAt = 0;
        }
    }
    if (range) t.recordRange (std::make_pair (map.ticksToSamples (range->start), map.ticksToSamples (range->end)));
    else t.record();
    state.changed();
}

bool MainComponent::startMidiRecording (const Track& track, bool audioToo)
{
    auto& doc = session.getDocument();
    auto song = doc.getSong();
    auto& t = *transport;
    const auto map = state.map();
    patterns::MidiRecordSession::Options options;
    options.replace = state.midiReplace;
    options.quantize = state.midiQuantize;
    options.quantizeTicks = patternUi.snapTicks;
    if (t.getMidiInputNames().isEmpty())
        state.transientMessage = "No MIDI keyboard found. Plug one in (Campus listens to every keyboard), or draw notes in the piano roll.";

    if (song.getPlayMode() == PlayMode::pattern)
    {
        // Into the track's current pattern, looping from its start after a 1-bar count-in.
        patternUi.selectTrack (track.getId());
        auto pattern = patternUi.patternFor (track);
        if (! pattern.isValid())
        {
            const auto id = SongEditor (doc).addPattern (track.getId());
            patternUi.setCurrentPattern (track.getId(), id);
            pattern = doc.getSong().findPattern (id);
        }
        midiSession = patterns::MidiRecordSession::forPattern (doc, track.getId(), pattern.getId(), options);
        if (midiSession == nullptr) return false;
        if (t.isPlaying()) t.stop();
        t.setPositionSamples (0);
        state.playStartedAt = 0;
        t.setMidiCapture (true);
        t.playWithCountIn (map.ticksToSamples (map.ticksPerBar()));
        state.transientMessage = "Recording " + pattern.getName() + ": 1 bar count-in, then every loop "
                               + (options.replace ? "replaces" : "adds to") + " the notes. Ctrl+Z takes off the last loop; Space stops.";
    }
    else
    {
        // Song mode: a new pattern over what is played (selection or punch markers keep only their range).
        std::optional<std::pair<juce::int64, juce::int64>> range;
        if (auto r = vocal::recordRange (song, { state.range.start, state.range.end })) range = std::make_pair (r->start, r->end);
        const auto here = map.samplesToTicks (t.getPositionSamples());
        midiSession = patterns::MidiRecordSession::forSong (doc, track.getId(), range ? range->first : here, range, options);
        t.setMidiCapture (true);
        midiStopAtTick = -1;
        if (! audioToo && ! t.isPlaying())
        {
            // No audio pass to drive the transport: pre-roll and post-roll as an audio pass would.
            state.pushRecordSettings();
            std::optional<vocal::Range> r;
            if (range) r = vocal::Range { range->first, range->second };
            const auto plan = vocal::rollPlan (r, here, state.roll, map.ticksPerBar());
            midiStopAtTick = plan.stop;
            state.playStartedAt = t.getPositionSamples();
            auto samples = [&] (juce::int64 ticks) { return ticks >= 0 ? map.ticksToSamples (ticks) : -1; };
            t.playRoll ({ samples (plan.start), samples (plan.in), samples (plan.out), samples (plan.stop), samples (plan.countIn) });
            state.beginRoll (plan);
        }
        const auto rollText = state.activeRoll ? vocal::describeRoll (*state.activeRoll, map) : juce::String();
        state.transientMessage = "Recording " + track.getName() + " into a new pattern. " + rollText + (rollText.isNotEmpty() ? " " : "") + "Space stops.";
    }
    state.midiRecording = true;
    midiLastTick = 0;
    return true;
}

void MainComponent::midiTick()
{
    if (midiSession == nullptr) return;
    auto& t = *transport;
    const auto map = state.map();
    auto toTicks = [&] (juce::int64 s) { return s >= 0 ? map.samplesToTicks (s) : -map.samplesToTicks (-s); };
    const auto row = patternUi.pianoRow;
    for (auto& m : t.takeCapturedMidi())
    {
        const auto tick = toTicks (m.sample);
        midiSession->add (m.message, tick, row);
        if (tick >= 0) midiLastTick = tick;
    }
    if (! t.isPlaying()) { finishMidiRecording(); return; }
    if (t.isCountingIn()) return;
    const auto now = toTicks (t.getPositionSamples());
    midiLastTick = now;
    midiSession->advance (now);
    if (midiStopAtTick >= 0 && now >= midiStopAtTick)
    {
        state.togglePlay();
        finishMidiRecording();
    }
}

void MainComponent::finishMidiRecording()
{
    if (midiSession == nullptr) return;
    auto& t = *transport;
    const auto map = state.map();
    for (auto& m : t.takeCapturedMidi())
        midiSession->add (m.message, m.sample >= 0 ? map.samplesToTicks (m.sample) : -map.samplesToTicks (-m.sample), patternUi.pianoRow);
    t.setMidiCapture (false);
    const auto text = midiSession->finish (midiLastTick);
    if (! midiSession->isPatternMode() && midiSession->getPatternId().isNotEmpty())
        patternUi.setCurrentPattern (midiSession->getTrackId(), midiSession->getPatternId());
    midiSession.reset();
    midiStopAtTick = -1;
    state.midiRecording = false;
    state.transientMessage = text;
    messageShownAt = 0;
    state.changed();
}

void MainComponent::updateCapture()
{
    // Spec 19: when play started (for MIDI capture), the keyboard history while an Instrument
    // track is armed, and the "Capture on" light.
    const bool playing = transport->isPlaying();
    if (playing && ! wasPlaying) playStartMs = juce::Time::getMillisecondCounterHiRes();
    wasPlaying = playing;
    auto song = session.getDocument().getSong();
    bool instrumentArmed = false;
    for (auto& tr : song.getTracks())
        instrumentArmed = instrumentArmed || (tr.isArmed() && tr.getType() == TrackType::instrument);
    const bool keepMidi = instrumentArmed && transport->getCaptureEnabled();
    if (keepMidi != midiHistoryOn)
    {
        midiHistoryOn = keepMidi;
        transport->setMidiHistory (keepMidi, transport->getCaptureMinutes() * 60.0);
    }
    const bool on = transport->isCaptureOn() || keepMidi;
    if (on != state.captureOn)
    {
        state.captureOn = on;
        topBar.refresh();
    }
}

// ---- Render in place (Spec 21) ------------------------------------------------------------------

void MainComponent::renderSelection (bool consolidate)
{
    const auto r = state.renderRequest();
    if (r.trackId.isEmpty())
    {
        state.transientMessage = consolidate ? "Select audio clips or a range to consolidate."
                                             : "Select clips, a range or a track header to render in place.";
        messageShownAt = 0;
        state.changed();
        return;
    }
    requestRender (r, consolidate);
}

void MainComponent::requestRender (const render::Request& req, bool consolidate)
{
    auto& doc = session.getDocument();
    auto say = [&] (const juce::String& s) { state.transientMessage = s; messageShownAt = 0; state.changed(); };
    if (renderFactory == nullptr) { say ("Render in place needs the audio engine, which is off in this window."); return; }
    if (session.getFolder() == nullptr) { say ("Save the song first: renders are written to its Audio folder."); return; }
    if (doc.isReadOnly()) { say ("This song is read-only."); return; }
    auto r = req;
    r.consolidate = consolidate;
    if (consolidate)
    {
        queueRender (r, render::Scope::clipOnly);
        return;
    }
    std::vector<render::Plan> plans;
    const auto scope = render::defaultScope (doc.getSong(), r);
    if (auto res = render::plan (doc.getSong(), r, scope, plans); res.failed()) { say (res.getErrorMessage()); return; }

    // The panel's one question (Spec 21): How much of the track. The default is ticked.
    juce::PopupMenu m;
    m.addSectionHeader ("Render in place: " + plans.front().describe);
    m.addSectionHeader ("How much of the track?");
    m.addItem (1, "Clip only: everything on the clip, the track's effects stay live", true, scope == render::Scope::clipOnly);
    m.addItem (2, "With inserts: the track's effects too, before the fader", true, scope == render::Scope::withInserts);
    auto sp = juce::Component::SafePointer<MainComponent> (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [sp, r] (int choice)
    {
        if (sp == nullptr || choice == 0) return;
        sp->queueRender (r, choice == 1 ? render::Scope::clipOnly : render::Scope::withInserts);
    });
}

void MainComponent::queueRender (const render::Request& r, render::Scope scope)
{
    auto& doc = session.getDocument();
    std::vector<render::Plan> plans;
    if (auto res = render::plan (doc.getSong(), r, scope, plans); res.failed())
    {
        state.transientMessage = res.getErrorMessage();
        messageShownAt = 0;
        state.changed();
        return;
    }
    for (auto& p : plans)
    {
        renderQueue.push_back (p);
        state.rendering[p.trackId] = 0.0;
    }
    state.changed();
}

void MainComponent::pumpRender()
{
    if (renderer == nullptr)
    {
        if (renderQueue.empty()) return;
        auto plan = renderQueue.front();
        renderQueue.pop_front();
        // As export does: tuned clips render tuned, and each VST3 loads with what is heard now.
        analyses.waitUntilIdle (120000);
        mixer.capturePluginStates();
        Renderer::Job job;
        job.doc = &session.getDocument();
        job.songFolder = session.getFolder()->getFolder();
        job.factory = renderFactory;
        job.clipProcessor = tunedClips.source();
        job.plan = plan;
        renderer = std::make_unique<Renderer> (job);
        if (auto r = renderer->begin(); r.failed())
        {
            renderer.reset();
            state.rendering.erase (plan.trackId);
            state.transientMessage = r.getErrorMessage();
            messageShownAt = 0;
            state.changed();
            return;
        }
    }
    // About a fifth of the message thread, so the window stays smooth while it renders.
    const bool more = renderer->renderSome (8);
    state.rendering[renderer->getPlan().trackId] = renderer->getProgress();
    timeline.getHeaders().repaint();
    if (! more) finishRender();
}

void MainComponent::finishRender()
{
    auto done = std::move (renderer);
    const auto plan = done->getPlan();
    bool stillQueued = false;
    for (auto& p : renderQueue) stillQueued = stillQueued || p.trackId == plan.trackId;
    if (! stillQueued) state.rendering.erase (plan.trackId);
    auto say = [&] (const juce::String& s) { state.transientMessage = s; messageShownAt = 0; state.changed(); };
    if (done->getResult().failed())
    {
        if (done->getResult().getErrorMessage() != "Render cancelled.") say (done->getResult().getErrorMessage());
        return;
    }
    auto& doc = session.getDocument();
    juce::String newTrack, newTake;
    if (auto r = render::apply (doc, plan, done->getRendered(), &newTrack, &newTake); r.failed())
    {
        // The file stays in Audio/ (Clean up unused audio removes it), nothing in the song changed.
        say (r.getErrorMessage());
        return;
    }
    const auto file = done->getRendered().file.file.fromLastOccurrenceOf ("/", false, false);
    if (newTrack.isNotEmpty())
    {
        if (plan.wholeTrack) state.trackSizes.setTrackHeight (plan.trackId, sizes::minHeight);   // muted and folded
        state.selectedTracks = { newTrack };
        say ("Rendered " + plan.describe + " to a new track (" + file + "). Right-click its name for Unrender.");
    }
    else if (newTake.isNotEmpty())
        say ((plan.consolidate ? "Consolidated " : "Rendered ") + plan.describe + " to a new take, swiped into the comp. The old takes are all still there.");
    else
        say ((plan.consolidate ? "Consolidated " : "Rendered ") + plan.describe + " (" + file + "). Undo puts the original back.");
}

void MainComponent::cancelRender (const juce::String& trackId)
{
    for (auto it = renderQueue.begin(); it != renderQueue.end();)
        it = it->trackId == trackId ? renderQueue.erase (it) : it + 1;
    if (renderer != nullptr && renderer->getPlan().trackId == trackId)
    {
        renderer->cancel();
        renderer.reset();
    }
    state.rendering.erase (trackId);
    state.transientMessage = "Render cancelled.";
    messageShownAt = 0;
    state.changed();
}

void MainComponent::captureNow()
{
    auto& doc = session.getDocument();
    auto song = doc.getSong();
    auto& t = *transport;
    auto say = [&] (const juce::String& s) { state.transientMessage = s; messageShownAt = 0; state.changed(); };
    if (state.midiRecording || t.isPunchedIn())
    {
        say ("Already recording: this pass is being recorded, so there is nothing to capture.");
        return;
    }
    Track instrument;
    bool audioArmed = false;
    for (auto& tr : song.getTracks())
    {
        if (! tr.isArmed()) continue;
        if (tr.getType() == TrackType::instrument && ! instrument.isValid()) instrument = tr;
        if (tr.getType() == TrackType::vocal || tr.getType() == TrackType::audio) audioArmed = true;
    }
    if (! audioArmed && ! instrument.isValid())
    {
        say ("Arm a track first: Capture keeps what armed tracks hear and what is played on an armed instrument.");
        return;
    }
    if (! t.getCaptureEnabled())
    {
        say ("The capture buffer is off. Options > Keep a capture buffer while armed turns it on.");
        return;
    }

    juce::StringArray said;
    if (audioArmed)
    {
        const auto o = t.captureAudio (BrowserPanel::capturesFolder());
        const auto secs = juce::String (o.seconds, o.seconds < 10.0 ? 1 : 0) + " s";
        if (! o.ok) said.add (o.message);
        else if (o.toTimeline)
            said.add ("Captured " + secs + " since play started as " + juce::String (o.takes) + (o.takes == 1 ? " new take" : " new takes")
                      + " where it was heard. Ctrl+Z takes it off.");
        else
        {
            said.add ("Captured the last phrase (" + secs + ") to Captures in the browser: drag it onto the timeline.");
            if (libraryScanner != nullptr) libraryScanner->scan (BrowserPanel::capturesFolder());
            browser.refresh();
        }
    }
    if (instrument.isValid())
    {
        const auto history = t.recentMidi();
        patterns::CaptureMidiResult r;
        const auto map = state.map();
        if (t.isPlaying())
        {
            const bool patternMode = song.getPlayMode() == PlayMode::pattern;
            juce::String patternId;
            if (patternMode)
            {
                auto pattern = patternUi.patternFor (instrument);
                if (! pattern.isValid())
                {
                    patternId = SongEditor (doc).addPattern (instrument.getId());
                    patternUi.setCurrentPattern (instrument.getId(), patternId);
                }
                else patternId = pattern.getId();
            }
            r = patterns::capturePlayed (doc, instrument.getId(), patterns::playedSince (history, playStartMs), patternMode, patternId,
                                         map.samplesToTicks (std::max<juce::int64> (0, state.playStartedAt)),
                                         map.samplesToTicks (t.getPositionSamples()), patternUi.pianoRow);
        }
        else
        {
            r = patterns::capturePhrase (doc, instrument.getId(), patterns::lastPhrase (history), patternUi.pianoRow);
        }
        if (r.ok && r.patternId.isNotEmpty())
            patternUi.setCurrentPattern (instrument.getId(), r.patternId);
        said.add (r.message);
    }
    say (said.joinIntoString (" "));
}

void MainComponent::updateMidiTarget()
{
    auto song = session.getDocument().getSong();
    Track target;
    for (auto& tr : song.getTracks())
        if (tr.isArmed() && tr.getType() == TrackType::instrument) { target = tr; break; }
    if (! target.isValid()) target = patternUi.track();
    transport->setLiveMidiTarget (target.isValid() ? target.getId() : juce::String(),
                                  target.isValid() ? patterns::liveChannelFor (target, patternUi.pianoRow) : 0);
}

void MainComponent::stepCompTake (int dir)
{
    auto& doc = session.getDocument();
    auto track = doc.getSong().findTrack (state.selectedTakeTrack);
    if (! track.isValid())
    {
        // No comp segment picked: the vocal track under the selection, at the playhead.
        for (auto& id : state.selectedTracks)
            if (doc.getSong().findTrack (id).getType() == TrackType::vocal) track = doc.getSong().findTrack (id);
        if (! track.isValid()) return;
        state.selectedTakeTrack = track.getId();
        state.selectedCompSegment = -1;
    }
    auto comp = track.getComp();
    int seg = state.selectedCompSegment;
    if (seg < 0 || seg >= (int) comp.size())
        seg = Comp::segmentAt (comp, transport->getPositionSamples());
    if (seg < 0) { state.transientMessage = "Click a comp segment first (or put the playhead over one)."; state.changed(); return; }
    const auto next = vocal::neighbourTake (track, seg, dir, state.filterFor (track.getId()));
    if (next.isEmpty()) { state.transientMessage = dir < 0 ? "No take above covers this segment." : "No take below covers this segment."; state.changed(); return; }
    const auto s = comp[(size_t) seg];
    SongEditor (doc).swipeComp (track.getId(), s.start, s.length, next);
    state.selectedCompSegment = Comp::segmentAt (doc.getSong().findTrack (track.getId()).getComp(), s.start);
    state.selectedTake = next;
    state.transientMessage = "Comp segment now plays " + vocal::takeName (track, Take (doc.getSong().findById (next))) + ".";
    state.changed();
}

void MainComponent::openPattern (const juce::String& patternId)
{
    auto p = session.getDocument().getSong().findPattern (patternId);
    if (! p.isValid()) return;
    patternUi.selectTrack (p.getTrackId());
    patternUi.setCurrentPattern (p.getTrackId(), patternId);
    bottom.showTab (0);
    grid.grabKeyboardFocus();
    state.changed();
}

void MainComponent::openPianoRoll (const juce::String& patternId, const juce::String& rowId)
{
    auto p = session.getDocument().getSong().findPattern (patternId);
    if (! p.isValid()) return;
    patternUi.selectTrack (p.getTrackId());
    patternUi.setCurrentPattern (p.getTrackId(), patternId);
    patternUi.pianoRow = rowId;
    if (patternUi.onOpenPianoRoll) patternUi.onOpenPianoRoll();
    state.changed();
}

void MainComponent::setMixerOpen (bool open, bool maximise)
{
    // The mixer is the bottom panel's third tab (beside Step grid and Piano roll, as in the
    // mockups). It needs more height than the grid, so the panel grows to fit when it opens.
    if (! open)
    {
        if (isTabShowing (mixerTab)) closeBottomTab();
        return;
    }
    bottom.showTab (mixerTab);
    if (mixer.getSelectedStrip().isEmpty() && ! state.selectedTracks.isEmpty())
        mixer.selectStrip (state.selectedTracks[0]);
    bottom.setMaximised (maximise);
    topBar.setMixerOpen (true);
    resized();
}

bool MainComponent::secondPressCloses (int tab) const
{
    if (! isTabShowing (tab)) return false;
    return bottom.isMaximised() || bottom.getPanelHeight() > BottomPanel::defaultHeight
        || bottom.getCurrentContent()->hasKeyboardFocus (true);
}

void MainComponent::closeBottomTab()
{
    bottom.showTab (lastPatternTab);   // also turns the top bar's Mixer button off
    bottom.shrinkToDefault (getHeight() - topHeight - (state.helpStripOn ? helpHeight : 0));
    grabKeyboardFocus();
}

juce::String MainComponent::helpText() const
{
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    while (c != nullptr && c != this)
    {
        if (c->getProperties().contains ("help")) return c->getProperties()["help"].toString();
        c = c->getParentComponent();
    }
    return "Campus. Space plays, Ctrl+Space records. Tools: P B C S T D E Y W. F1 hides this strip.";
}

// ---- Timer: playhead, follow, help strip -------------------------------------------------------

void MainComponent::timerCallback()
{
    if (refreshAfterDrag && ! timeline.getCanvas().isDragging()) refreshAll();
    pumpRender();
    pumpImport();
    updateMidiTarget();
    updateCapture();
    updateBrowserEdge();
    midiTick();
    // Spec 18: writes automation passes and saves them when playback stops.
    state.getAutomation().tick();
    watchSlowPlugins();
    if (auto m = state.getAutomation().takeMessage(); m.isNotEmpty())
    {
        state.transientMessage = m;
        messageShownAt = 0;
        repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
    }
    if (state.rollEnded()) state.changed();   // the pass stopped, by itself or by hand
    if (transport->isPlaying())
    {
        followPlayhead();
        topBar.refresh();
        timeline.refreshView (true);
    }
    grid.playheadMoved();
    piano.playheadMoved();
    if (bottom.getCurrentTab() == pitchTab) pitchPanel.playheadMoved();
    if (state.helpStripOn)
    {
        const auto h = helpText();
        if (state.transientMessage.isNotEmpty() && messageShownAt == 0) messageShownAt = juce::Time::getMillisecondCounter();
        if (messageShownAt != 0 && juce::Time::getMillisecondCounter() - messageShownAt > 6000)
        {
            state.transientMessage.clear();
            messageShownAt = 0;
            repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
        }
        if (h != lastHelp)
        {
            lastHelp = h;
            repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
        }
    }
}

void MainComponent::watchSlowPlugins()
{
    // Four times a second (the timer runs at 60 Hz). Late blocks are blamed on the VST3 that
    // was slowest since the last look (Spec 11: a hint, nothing automatic).
    if (++slowPluginTick < 15) return;
    slowPluginTick = 0;
    const auto late = transport->takeLateBlocks();
    std::vector<mixer::SlowPluginWatch::Sample> samples;
    for (auto& p : plugins::Vst3Insert::live())
        samples.push_back ({ p->getName(), p->takePeakBlockMs() });
    if (auto hint = slowPlugins.update (juce::Time::getMillisecondCounterHiRes() / 1000.0, late, samples))
    {
        state.transientMessage = *hint;
        messageShownAt = 0;
        repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
    }
}

void MainComponent::followPlayhead()
{
    if (state.followPaused) return;
    auto& view = state.view;
    const auto x = view.tickToX ((double) state.playheadTick());
    if (state.follow == FollowMode::smooth)
        view.setScrollTick ((double) state.playheadTick() - (view.getWidth() * 0.5) / view.getPixelsPerTick());
    else if (x > view.getWidth() - 4 || x < 0)
        view.setScrollTick ((double) state.playheadTick() - (view.getWidth() * 0.02) / view.getPixelsPerTick());
}

// ---- Keys --------------------------------------------------------------------------------------

void MainComponent::globalFocusChanged (juce::Component* focused)
{
    if (focused != nullptr && (focused == this || isParentOf (focused))) lastFocus = focused;
}

bool MainComponent::keyFromPluginWindow (const juce::KeyPress& key)
{
    // As if this window had focus: the panel that had it (piano roll, step grid...) first, then
    // up to here. Never a text box, or "Keys: Campus" would type into it.
    juce::Component* c = this;
    if (auto* f = lastFocus.getComponent(); f != nullptr && (f == this || isParentOf (f)) && dynamic_cast<juce::TextEditor*> (f) == nullptr)
        c = f;
    for (; c != nullptr; c = c->getParentComponent())
    {
        if (c->keyPressed (key)) return true;
        if (c == this) break;
    }
    return false;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    // Numpad period, number, period: go to marker (Pro Tools memory locations).
    if (key.getKeyCode() == juce::KeyPress::numberPadDecimalPoint)
    {
        if (markerEntry && markerDigits.isNotEmpty())
        {
            const int number = markerDigits.getIntValue();
            for (auto mk : session.getDocument().getTree().getChildWithName (P::markers))
                if ((int) mk[P::number] == number) state.setPlayheadTick (mk[P::tick]);
            markerEntry = false;
        }
        else
        {
            markerEntry = true;
        }
        markerDigits.clear();
        return true;
    }
    if (key == juce::KeyPress::escapeKey && browserAutoHide && browserOpen && browser.hasKeyboardFocus (true))
    {
        hideBrowser();
        return true;
    }
    if (markerEntry)
    {
        const int code = key.getKeyCode();
        if (code >= juce::KeyPress::numberPad0 && code <= juce::KeyPress::numberPad9)
        {
            markerDigits << (code - juce::KeyPress::numberPad0);
            return true;
        }
        markerEntry = false;
    }

    const auto mods = key.getModifiers();
    // 1 to 5 rate the selected take (Spec 8); the same number again clears it.
    if (! mods.isAnyModifierKeyDown() && state.selectedTake.isNotEmpty() && key.getKeyCode() >= '1' && key.getKeyCode() <= '5')
    {
        auto take = Take (session.getDocument().getSong().findById (state.selectedTake));
        if (take.isValid())
        {
            const int n = key.getKeyCode() - '0';
            SongEditor (session.getDocument()).rateTake (state.selectedTake, take.getRating() == n ? 0 : n);
            return true;
        }
    }

    // FL letters pick tools: tap to switch, hold to borrow.
    if (! mods.isCommandDown() && ! mods.isAltDown() && ! mods.isShiftDown())
        if (auto tool = toolForKey (key.getKeyCode()))
        {
            state.tools.keyDown (*tool, juce::Time::getMillisecondCounter());
            state.changed();
            return true;
        }

    if (auto cmd = commandForKey (key))
    {
        perform (*cmd);
        return true;
    }
    return false;
}

bool MainComponent::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown && state.tools.isHolding())
    {
        const auto held = state.tools.getActive();
        if (! juce::KeyPress::isKeyCurrentlyDown (keyFor (held)) && ! juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) keyFor (held))))
        {
            state.tools.keyUp (held, juce::Time::getMillisecondCounter());
            state.changed();
        }
    }
    return false;
}

// ---- Commands ----------------------------------------------------------------------------------

void MainComponent::zoomTo (juce::int64 start, juce::int64 end)
{
    if (end <= start) return;
    state.pushZoom();
    state.view.showRange (start, end);
    state.followPaused = true;
    state.changed();
}

void MainComponent::perform (Command c)
{
    auto& doc = session.getDocument();
    auto& edits = state.getEdits();
    SongEditor editor (doc);
    const auto map = state.map();
    const auto sel = state.selectedClipArray();
    const auto playhead = state.playheadTick();
    auto allTracks = [&]
    {
        juce::StringArray ids;
        for (auto& r : state.layoutRows()) if (! r.noClips()) ids.add (r.track.getId());
        return ids;
    };
    auto say = [&] (const juce::String& s) { state.transientMessage = s; messageShownAt = 0; };

    switch (c)
    {
        case Command::playStop:
        {
            // Spec 6: play with the grid focused and an empty timeline plays the pattern.
            const bool panelFocused = bottom.isParentOf (juce::Component::getCurrentlyFocusedComponent());
            if (! transport->isPlaying() && panelFocused && doc.getSong().getPlayMode() == PlayMode::song && edits.songEndTick() == 0)
            {
                editor.setPlayMode (PlayMode::pattern);
                say ("The timeline is empty, so Space plays the pattern (Pattern mode).");
            }
            state.togglePlay();
            break;
        }
        case Command::record:
            startRecording();
            if (transport->getStatusText().startsWith ("No audio engine")) say ("This window runs without the audio engine, so nothing is recorded.");
            break;
        case Command::discardPass:
            if (midiSession != nullptr)
            {
                transport->setMidiCapture (false);
                midiSession->discard();
                midiSession.reset();
                state.midiRecording = false;
                if (transport->isPlaying()) state.togglePlay();
                say ("MIDI pass discarded: its notes are gone.");
            }
            if (transport->isRecording())
            {
                transport->discardPass();
                say ("Pass discarded. Its audio is kept as an unused take (Ctrl+Z to undo).");
            }
            break;
        case Command::togglePrePostRoll:
            state.roll.enabled = ! state.roll.enabled;
            state.pushRecordSettings();
        {
            auto bars = [] (double b) { return juce::String (b, juce::approximatelyEqual (b, std::floor (b)) ? 0 : 1); };
            say (state.roll.enabled ? "Pre- and post-roll on: the song plays " + bars (state.roll.prerollBars) + " bars before recording starts, and "
                                          + bars (state.roll.postrollBars) + " after a selection or punch range ends."
                                    : "Pre- and post-roll off: recording starts and stops exactly on the range.");
        }
            break;
        case Command::toggleLoopRecord:
            state.loopRecord = ! state.loopRecord;
            state.pushRecordSettings();
            say (state.loopRecord ? "Loop record on: turn the loop on and press Ctrl+Space; each cycle becomes a take, the last full one wins the comp."
                                  : "Loop record off.");
            break;
        case Command::togglePunch:
        {
            auto punch = doc.getTree().getChildWithName (NodeType::Punch);
            if (punch.isValid())
                editor.setPunch (punch[P::start], punch[P::end], ! (bool) punch[P::enabled]);
            else if (! state.range.isEmpty())
                editor.setPunch (state.range.start, state.range.end, true);
            else
                editor.setPunch (state.snapTick (playhead, false), state.snapTick (playhead, false) + map.ticksPerBar(), true);
            punch = doc.getTree().getChildWithName (NodeType::Punch);
            say ((bool) punch[P::enabled] ? "Punch markers on: Ctrl+Space records between the pink flags (drag them in the ruler)."
                                          : "Punch markers off: Ctrl+Space uses the selection again.");
            break;
        }
        case Command::addVocalBooth: showBoothPanel(); break;
        case Command::compTakeUp: stepCompTake (-1); break;
        case Command::compTakeDown: stepCompTake (1); break;
        case Command::toggleMetronome:
            transport->setMetronome (! transport->getMetronome());
            say (transport->getMetronome() ? "Metronome on (plays in playback and recording)." : "Metronome off.");
            break;
        case Command::audioSettings:
            if (onShowAudioSettings) onShowAudioSettings();
            break;
        case Command::stayWhereStopped:
            state.stayWhereStopped = ! state.stayWhereStopped;
            say (state.stayWhereStopped ? "Stay where stopped: on. Space stops where it is." : "Stay where stopped: off. Space returns to where playback started.");
            break;
        case Command::goToStart: state.setPlayheadTick (0); state.view.setScrollTick (0); break;
        case Command::loopSelection:
        {
            juce::int64 s = state.range.start, e = state.range.end;
            if (state.range.isEmpty() && ! sel.isEmpty())
            {
                s = std::numeric_limits<juce::int64>::max(); e = 0;
                for (auto& id : sel)
                    if (Clip cl (edits.findClip (id)); cl.isValid()) { auto sp = spanOf (cl, map); s = juce::jmin (s, sp.start); e = juce::jmax (e, sp.end); }
            }
            if (e > s) editor.setLoop (s, e, true);
            else say ("Select a range (Ctrl-drag) or some clips first, then L loops them.");
            break;
        }
        case Command::toggleLoop:
        {
            auto loop = doc.getTree().getChildWithName (NodeType::Loop);
            editor.setLoop (loop.isValid() ? (juce::int64) loop[P::start] : 0,
                            loop.isValid() ? (juce::int64) loop[P::end] : map.ticksPerBar() * 4,
                            ! (loop.isValid() && (bool) loop[P::enabled]));
            break;
        }
        case Command::newSong: checkUnsavedThen ([this] { session.newSong(); }); break;
        case Command::openSong: checkUnsavedThen ([this] { openWithChooser(); }); break;
        case Command::saveSong: save(); break;
        case Command::saveSongAs: saveAs(); break;
        case Command::importAudio: importWithChooser(); break;
        case Command::exportSong: showExport(); break;
        case Command::pluginSettings: PluginsPanel::show(); break;
        case Command::undo: if (! doc.undoLast()) say ("Nothing to undo."); state.selectedClips.clear(); break;
        case Command::redo: if (! doc.redoLast()) say ("Nothing to redo."); break;
        case Command::split:
            if (! state.range.isEmpty()) edits.splitRange (state.range);
            else if (! sel.isEmpty()) edits.splitClipsAt (sel, playhead);
            else edits.splitTracksAt (state.selectedTracks.isEmpty() ? allTracks() : state.selectedTracks, playhead);
            break;
        case Command::heal:
        {
            auto ids = sel;
            if (! state.range.isEmpty()) for (auto& cl : edits.clipsOverlapping (state.range)) ids.addIfNotAlreadyThere (cl.getId());
            if (edits.heal (ids) == 0) say ("Heal joins pieces of one split clip that still line up. Select both pieces first.");
            break;
        }
        case Command::deleteSelection:
            if (state.autoSel.clipId.isNotEmpty() && sel.isEmpty() && state.range.isEmpty())
            {
                SongEditor (doc).removeAutoClip (state.autoSel.clipId);
                state.autoSel = {};
            }
            else if (state.autoSel.hasRange() && sel.isEmpty() && state.range.isEmpty())
            {
                // Spec 18: Delete clears the selected stretch of a lane (it holds the value across).
                for (auto& t : doc.getSong().getTracks())
                    for (auto& lane : t.getAutomation())
                        if (lane.getId() == state.autoSel.laneId)
                        {
                            const auto range = state.rangeOf ({ t.getId(), lane.getParam(), lane.getInsertId() });
                            auto pts = lane.getPoints();
                            autom::clearRange (pts, (double) state.autoSel.start, (double) state.autoSel.end, range.isToggle());
                            SongEditor (doc).setAutoPoints (lane.getId(), pts, "Clear automation");
                        }
            }
            else if (! state.range.isEmpty()) edits.deleteRange (state.range);
            else if (! sel.isEmpty()) { edits.deleteClips (sel); state.selectedClips.clear(); }
            break;
        case Command::duplicate:
            if (state.autoSel.clipId.isNotEmpty() && sel.isEmpty() && state.range.isEmpty())
            {
                auto c = AutoClip (doc.getSong().findById (state.autoSel.clipId));
                if (c.isValid())
                {
                    const auto id = SongEditor (doc).duplicateAutoClip (c.getId(), c.getEnd());
                    if (id.isNotEmpty()) state.autoSel.clipId = id;
                }
            }
            else if (! state.range.isEmpty())
            {
                edits.duplicateRange (state.range);
                const auto len = state.range.length();
                state.range.start += len;
                state.range.end += len;
            }
            else if (! sel.isEmpty())
            {
                auto made = edits.duplicate (sel);
                state.selectedClips.clear();
                for (auto& id : made) state.selectedClips.insert (id);
            }
            break;
        case Command::copy:
        case Command::cut:
        {
            auto ids = sel;
            if (ids.isEmpty() && ! state.range.isEmpty())
            {
                // A range copies the clips inside it (split at its ends first only for Cut).
                if (c == Command::cut) edits.splitRange (state.range);
                for (auto& cl : edits.clipsOverlapping (state.range)) ids.add (cl.getId());
            }
            clipboard = edits.copyToClipboard (ids);
            if (c == Command::cut)
            {
                if (! state.range.isEmpty() && sel.isEmpty()) edits.deleteRange (state.range);
                else edits.deleteClips (ids);
                state.selectedClips.clear();
            }
            break;
        }
        case Command::paste:
        {
            if (clipboard.isEmpty()) { say ("Nothing to paste yet. Copy clips with Ctrl+C."); break; }
            auto made = edits.paste (clipboard, state.focusTrack(), playhead);
            state.selectedClips.clear();
            for (auto& id : made) state.selectedClips.insert (id);
            break;
        }
        case Command::muteClips:
            if (! sel.isEmpty()) edits.setMuted (sel, ! Clip (edits.findClip (sel[0])).isMuted());
            break;
        case Command::muteTrack:
            for (auto& id : state.selectedTracks)
                editor.setMute (id, ! doc.getSong().findTrack (id).isMuted());
            break;
        case Command::nudgeLeft:  edits.nudge (sel, -state.gridTicks()); break;
        case Command::nudgeRight: edits.nudge (sel, state.gridTicks()); break;
        case Command::crossfade:
            if (state.range.isEmpty() || edits.crossfadeRange (state.range) == 0)
                say ("Crossfade (F): Ctrl-drag a range across the joint where two audio clips touch. Overlapping clips crossfade on their own.");
            break;
        case Command::insertTime:
        {
            const auto len = state.range.isEmpty() ? map.ticksPerBar() : state.range.length();
            const auto at = state.range.isEmpty() ? playhead : state.range.start;
            edits.insertTime (at, len);
            say ("Inserted " + juce::String ((double) len / (double) map.ticksPerBar(), 2) + " bars at " + formatBarsBeats (at, map) + ".");
            break;
        }
        case Command::deleteTime:
            if (state.range.isEmpty()) say ("Delete time: Ctrl-drag the range to remove from the song first.");
            else { edits.deleteTime (state.range.start, state.range.end); state.range = {}; }
            break;
        case Command::addMarker: editor.addMarker (playhead); break;
        case Command::groupTracks:
        {
            if (state.selectedTracks.isEmpty()) { say ("Select the tracks to group first (click their headers, Ctrl-click adds)."); break; }
            int n = 1;
            for (auto& tr : doc.getSong().getTracks()) if (tr.getType() == TrackType::group) ++n;
            auto id = editor.groupTracks (state.selectedTracks, "Group " + juce::String (n));
            if (id.isNotEmpty()) state.selectedTracks = { id };
            break;
        }
        case Command::selectAll:
            state.selectedClips.clear();
            for (auto& r : state.layoutRows())
                if (! r.isGroup)
                    for (auto& cl : Lane (doc.getSong().findById (r.laneId)).getClips()) state.selectedClips.insert (cl.getId());
            break;
        case Command::zoomIn:  state.pushZoom(); state.view.zoomAround (1.5, state.view.tickToX ((double) playhead)); state.followPaused = true; break;
        case Command::zoomOut: state.pushZoom(); state.view.zoomAround (1.0 / 1.5, state.view.tickToX ((double) playhead)); state.followPaused = true; break;
        case Command::zoom1:
        case Command::zoom2:
        case Command::zoom3:
            state.pushZoom();
            state.view.showBars (quickZoomBars[c == Command::zoom1 ? 0 : c == Command::zoom2 ? 1 : 2], map.ticksPerBar(), playhead);
            break;
        case Command::zoomSong: zoomTo (0, edits.songEndTick()); break;
        case Command::zoomSelection:
            if (! state.range.isEmpty()) zoomTo (state.range.start, state.range.end);
            else if (! sel.isEmpty())
            {
                juce::int64 s = std::numeric_limits<juce::int64>::max(), e = 0;
                for (auto& id : sel)
                    if (Clip cl (edits.findClip (id)); cl.isValid()) { auto sp = spanOf (cl, map); s = juce::jmin (s, sp.start); e = juce::jmax (e, sp.end); }
                zoomTo (s, e);
            }
            break;
        case Command::toggleBrowser: if (browserOpen) hideBrowser(); else showBrowser(); break;
        case Command::toggleBrowserAutoHide:
            setBrowserAutoHide (! browserAutoHide);
            say (browserAutoHide ? "The browser now hides at the left edge: rest the mouse there, or press F8, to open it."
                                 : "The browser stays open.");
            break;
        case Command::toggleHelp: state.helpStripOn = ! state.helpStripOn; resized(); repaint(); break;
        case Command::toggleMixer: setMixerOpen (! isTabShowing (mixerTab), bottom.isMaximised()); break;
        case Command::toggleSnap: state.snap.enabled = ! state.snap.enabled; break;
        case Command::insertPattern:
        {
            // Insert drops the current pattern at the playhead on the selected instrument track.
            auto t = patternUi.track();
            auto p = patternUi.pattern();
            if (! p.isValid()) { say ("No pattern to insert yet. Make one in the step grid (F6)."); break; }
            auto clip = edits.placeClip (edits.firstLaneOf (t.getId()), p.getId(), playhead);
            if (clip.isEmpty()) say ("Couldn't place " + p.getName() + " there.");
            else { state.selectedClips = { clip }; say (p.getName() + " placed at " + formatBarsBeats (playhead, map) + "."); }
            break;
        }
        case Command::showStepGrid:
            if (secondPressCloses (0)) { closeBottomTab(); break; }
            bottom.showTab (0); grid.grabKeyboardFocus(); break;
        case Command::showPianoRoll:
            if (secondPressCloses (1)) { closeBottomTab(); break; }
            bottom.showTab (1); piano.frameNotes(); piano.grabKeyboardFocus(); break;
        case Command::collapsePanel: bottom.setCollapsed (! bottom.isCollapsed()); break;
        case Command::maximisePanel: bottom.setMaximised (! bottom.isMaximised()); break;
        case Command::showAutomationLane:
        {
            const auto r = state.getAutomation().getLastTouched();
            if (! r.isValid()) say ("Move a mixer control or a plug-in knob first; Ctrl+Alt+A then shows its automation lane.");
            else state.showAutomationFor (r);
            break;
        }
        case Command::keepLastMove:
        {
            const auto r = state.getAutomation().getLastTouched();
            if (r.isValid() && state.getAutomation().keepLastMove (r)) say ("Kept your last move on " + state.paramName (r) + " as automation.");
            else say ("Nothing to keep: move a control while the song plays, then press Ctrl+Alt+K.");
            break;
        }
        case Command::toggleAutomationFollowsEdits:
        {
            const bool on = ! doc.getSong().automationFollowsEdits();
            SongEditor (doc).setAutomationFollowsEdits (on);
            say (on ? "Automation follows edits: moving, copying or deleting clips takes their automation along."
                    : "Automation stays put when you move, copy or delete clips.");
            break;
        }
        case Command::capture: captureNow(); break;
        case Command::renderInPlace: renderSelection (false); break;
        case Command::consolidate: renderSelection (true); break;
        case Command::findSound:
            showBrowser();
            browser.focusSearch();
            break;
        case Command::soundAlikeNext: grid.swapRowSound (1); break;
        case Command::soundAlikePrevious: grid.swapRowSound (-1); break;
        case Command::toggleCaptureBuffer:
        {
            const bool on = ! transport->getCaptureEnabled();
            transport->setCaptureSettings (on, transport->getCaptureMinutes());
            updateCapture();
            say (on ? "Capture buffer on: while a track is armed, Campus keeps the last " + juce::String (juce::roundToInt (transport->getCaptureMinutes())) + " minutes of it."
                    : "Capture buffer off: nothing is kept until you press record.");
            break;
        }
        case Command::suspendAutomation:
        {
            const bool suspend = ! doc.getSong().isAutomationSuspended();
            SongEditor (doc).setAutomationSuspended (suspend);
            say (suspend ? "Automation suspended: the song plays at its mixer settings. Click Auto to turn it back on."
                         : "Automation on.");
            break;
        }
        case Command::waveTaller:
        case Command::waveShorter:
        case Command::waveReset:
        {
            const auto id = state.lastSelectedTrack();
            const auto track = doc.getSong().findTrack (id);
            if (id.isEmpty()) say ("Click a track's name first: the waveform height keys work on the last track you selected.");
            else if (! TimelineState::hasWaveforms (track)) say (track.getName() + " has no waveforms. Click an audio or vocal track's name first.");
            else
            {
                messageShownAt = 0;
                state.setWaveSteps (id, c == Command::waveReset ? 0 : state.waveStepsFor (id) + (c == Command::waveTaller ? 1 : -1));
            }
            break;
        }
        case Command::toggleGainLine:
            state.showGainLine = ! state.showGainLine;
            say (state.showGainLine ? "Clip gain line on: the upper half of an audio clip edits it (Draw and Smart tools)."
                                    : "Clip gain line off.");
            break;
        case Command::clipGainUp:
        case Command::clipGainDown:
        {
            const double d = c == Command::clipGainUp ? 1.0 : -1.0;
            int n = 0;
            if (! state.range.isEmpty())
                n = clipgain::nudgeRange (doc, state.range, d, (juce::int64) (0.01 * doc.getSong().getSampleRate()));
            else
                n = clipgain::nudgeClips (doc, sel, d);
            if (n == 0) say ("Select audio clips, or Ctrl-drag a range, then Ctrl+Shift+Up / Down changes their gain.");
            else if (state.range.isEmpty() && n == 1)
                say ("Clip gain " + clipgain::readout (Clip (doc.getSong().findById (sel[0])).getGainDb()));
            break;
        }
        case Command::showPitch:
            // Ctrl+Shift+T again closes it (back to the grid or piano roll, small).
            if (isTabShowing (pitchTab)) { closeBottomTab(); break; }
            syncPitchFolder();
            if (! pitchPanel.openSelection() && pitchPanel.getPieces().empty())
                say ("Record a vocal take first, or select an audio clip, then press Ctrl+Shift+T to tune it.");
            bottom.showTab (pitchTab);
            pitchPanel.grabKeyboardFocus();
            break;
    }
    state.changed();
}

// ---- Files -------------------------------------------------------------------------------------

void MainComponent::showMessage (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon)
                                      .withTitle (title).withMessage (text).withButton ("OK", 1).withAssociatedComponent (this),
                                  nullptr);
}

void MainComponent::checkUnsavedThen (std::function<void()> then)
{
    if (! session.getDocument().isDirty()) { then(); return; }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Save changes to " + session.getSongName() + "?")
                                      .withMessage ("Your changes are lost if you don't save them.")
                                      .withButton ("Save", 1).withButton ("Don't save", 2).withButton ("Cancel", 0)
                                      .withAssociatedComponent (this),
        [this, then] (int result)
        {
            if (result == 1) save (then);
            else if (result == 2) then();
        });
}

void MainComponent::save (std::function<void()> then)
{
    if (! session.hasFolder()) { saveAs (then); return; }
    auto r = session.save();
    if (r.failed()) { showMessage ("Couldn't save", r.getErrorMessage()); return; }
    refreshAll();
    if (then) then();
}

void MainComponent::saveAs (std::function<void()> then)
{
    auto songs = SongFolder::defaultSongsDirectory();
    songs.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save the song as (Campus makes a folder with this name)",
                                                   songs.getChildFile (session.getSongName()), "*.campus");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this, then] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            auto r = session.saveAs (f.getParentDirectory(), f.getFileNameWithoutExtension());
            if (r.failed()) { showMessage ("Couldn't save", r.getErrorMessage()); return; }
            transport->songFolderChanged();
            refreshAll();
            if (then) then();
        });
}

void MainComponent::openWithChooser()
{
    auto songs = SongFolder::defaultSongsDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open a song", songs.exists() ? songs : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.campus");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) openFile (fc.getResult()); });
}

void MainComponent::openFile (const juce::File& file)
{
    SongFolder folder (file.getParentDirectory());
    auto load = [this, file]
    {
        auto r = session.open (file);
        if (r.result.failed()) { showMessage ("Couldn't open " + file.getFileName(), r.result.getErrorMessage()); return; }
        juce::StringArray notes;
        if (r.readOnly) notes.add ("This song was saved by a newer Campus, so it opens read-only.");
        if (! r.missingAudio.isEmpty()) notes.add (juce::String (r.missingAudio.size()) + " audio file(s) are missing; their clips show as missing.");
        notes.addArray (r.warnings);
        if (! notes.isEmpty()) showMessage ("Opened " + session.getSongName(), notes.joinIntoString ("\n"));
    };
    // Crash recovery (Spec 2): offer the newest autosave when the song did not close cleanly.
    auto choices = folder.wasLeftOpen() ? folder.getRecoveryChoices() : std::vector<SongFolder::RecoveryChoice>();
    if (choices.size() < 2) { load(); return; }
    const auto autosave = choices.back();
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (file.getFileNameWithoutExtension() + " did not close cleanly")
                                      .withMessage ("Open the last save, or the newest autosave from " + autosave.time.toString (true, true, false) + "?")
                                      .withButton ("Last save", 1).withButton ("Newest autosave", 2).withButton ("Cancel", 0)
                                      .withAssociatedComponent (this),
        [this, load, autosave, file] (int result)
        {
            if (result == 1) load();
            if (result == 2)
            {
                const auto hash = SongFolder::hashFile (autosave.file);
                auto r = SongFolder::loadFile (autosave.file);
                if (r.result.failed() || r.doc == nullptr) { showMessage ("Couldn't open the autosave", r.result.getErrorMessage()); return; }
                r.doc->markDirty(); // it still has to be saved over the song
                session.adopt (std::move (r.doc), SongFolder (file.getParentDirectory()));
                // The undo steps up to that autosave come back too (undo journal).
                if (session.restoreUndoFor (hash)) { state.transientMessage = "Opened the newest autosave, with its undo history."; messageShownAt = 0; state.changed(); }
            }
        });
}

void MainComponent::importWithChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Import audio", juce::File::getSpecialLocation (juce::File::userMusicDirectory), audioimport::chooserPattern());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
        [this] (const juce::FileChooser& fc)
        {
            juce::StringArray files;
            for (auto& f : fc.getResults()) files.add (f.getFullPathName());
            if (! files.isEmpty()) importFiles (files, {}, state.playheadTick());
        });
}

void MainComponent::importFiles (const juce::StringArray& files, juce::String laneId, juce::int64 tick)
{
    if (! session.hasFolder())
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("Save the song first")
                                          .withMessage ("Imported audio is copied into the song's folder, so the song needs a folder first.")
                                          .withButton ("Save as...", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
            [this, files, laneId, tick] (int r) { if (r == 1) saveAs ([this, files, laneId, tick] { importFiles (files, laneId, tick); }); });
        return;
    }
    if (importJob != nullptr)
    {
        showMessage ("Still importing", "Campus is still converting " + importJob->currentName() + ". Drop the next files when it's done.");
        return;
    }
    // MP3s and files at another rate are converted to WAV on a worker thread (a few seconds for
    // a long beat), so the window keeps working. The song itself changes in finishImport().
    importJob = std::make_unique<audioimport::BackgroundImport> (files, session.getFolder()->getSubfolder ("Audio"),
                                                                 session.getDocument().getSong().getSampleRate());
    importLane = laneId;
    importTick = tick;
    importFolder = session.getFolder()->getFolder();
    importDoc = &session.getDocument();
    importJob->start();
}

void MainComponent::pumpImport()
{
    if (importJob == nullptr) return;
    if (! importJob->isDone())
    {
        const auto pct = juce::roundToInt (importJob->getProgress() * 100.0);
        state.transientMessage = "Importing " + importJob->currentName()
                               + (importJob->getNumFiles() > 1 ? " (" + juce::String (importJob->getNumFiles()) + " files)" : juce::String())
                               + ": " + juce::String (pct) + "%";
        messageShownAt = 0;
        repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
        return;
    }
    auto results = importJob->takeResults();
    importJob.reset();
    state.transientMessage.clear();
    repaint (0, getHeight() - helpHeight, getWidth(), helpHeight);
    finishImport (results);
}

void MainComponent::finishImport (std::vector<audioimport::BackgroundImport::Item>& results)
{
    // Another song, or the same song saved somewhere else, while the files were converting: the
    // WAVs are in the old folder, so they don't belong to what is open now.
    if (importDoc != &session.getDocument() || ! session.hasFolder() || session.getFolder()->getFolder() != importFolder)
    {
        showMessage ("Import stopped", "The song changed while the files were converting, so nothing was added. Import them again.");
        return;
    }
    juce::StringArray failed;
    std::vector<audioimport::Imported> ok;
    for (auto& r : results)
    {
        if (r.result.failed()) failed.add (r.result.getErrorMessage());
        else ok.push_back (r.imported);
    }
    if (! ok.empty())
    {
        auto& doc = session.getDocument();
        ScopedCommand cmd (doc, "Import audio");
        auto laneId = importLane;
        // The lane it was dropped on may have gone while converting: then it lands as if no lane was given.
        if (laneId.isNotEmpty() && ! doc.getSong().findById (laneId).isValid()) laneId.clear();
        if (laneId.isEmpty())
        {
            // The selected audio or vocal track, else a new audio track.
            for (auto& id : state.selectedTracks)
            {
                auto t = doc.getSong().findTrack (id);
                if ((t.getType() == TrackType::audio || t.getType() == TrackType::vocal) && ! t.getLanes().empty())
                {
                    laneId = t.getLanes().front().getId();
                    break;
                }
            }
            if (laneId.isEmpty())
            {
                auto id = SongEditor (doc).addTrack (TrackType::audio, results.front().source.getFileNameWithoutExtension());
                laneId = state.getEdits().firstLaneOf (id);
            }
        }
        auto at = importTick;
        auto lane = doc.getSong().findById (laneId);
        const auto trackId = lane.getParent().getParent()[P::id].toString();
        for (auto& imp : ok)
        {
            const auto audioId = session.addImportedAudio (imp);
            if (audioId.isEmpty()) { failed.add ("The song is read-only."); break; }
            auto clip = state.getEdits().placeClip (laneId, audioId, at);
            state.noteSourceUsed (trackId, audioId);
            if (auto c = state.getEdits().findClip (clip); c.isValid()) at = spanOf (Clip (c), state.map()).end;
        }
    }
    if (! failed.isEmpty()) showMessage ("Some files weren't imported", failed.joinIntoString ("\n"));
    state.changed();
}

// ---- Menus -------------------------------------------------------------------------------------

juce::StringArray MainComponent::getMenuBarNames() { return { "File", "Edit", "View", "Track", "Options" }; }

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    auto item = [&] (Command c, bool enabled = true, bool ticked = false)
    {
        juce::PopupMenu::Item it (bindingFor (c).name);
        it.itemID = 1000 + (int) c;
        it.isEnabled = enabled;
        it.isTicked = ticked;
        it.shortcutKeyDescription = withKey (c);
        m.addItem (it);
    };
    const bool hasRange = ! state.range.isEmpty(), hasClips = ! state.selectedClips.empty();
    auto& doc = session.getDocument();
    switch (index)
    {
        case 0:
            item (Command::newSong); item (Command::openSong); m.addSeparator();
            item (Command::saveSong); item (Command::saveSongAs); m.addSeparator();
            item (Command::importAudio); item (Command::exportSong); m.addSeparator();
            m.addItem (99, "Quit");
            break;
        case 1:
            item (Command::undo, doc.getUndoManager().canUndo()); item (Command::redo, doc.getUndoManager().canRedo()); m.addSeparator();
            item (Command::cut, hasClips || hasRange); item (Command::copy, hasClips || hasRange); item (Command::paste, ! clipboard.isEmpty());
            item (Command::duplicate, hasClips || hasRange); item (Command::deleteSelection, hasClips || hasRange); m.addSeparator();
            item (Command::split); item (Command::heal, hasClips || hasRange); item (Command::crossfade, hasRange);
            item (Command::muteClips, hasClips); item (Command::nudgeLeft, hasClips); item (Command::nudgeRight, hasClips);
            item (Command::clipGainUp, hasClips || hasRange); item (Command::clipGainDown, hasClips || hasRange); m.addSeparator();
            item (Command::insertTime); item (Command::deleteTime, hasRange); m.addSeparator();
            item (Command::renderInPlace, hasClips || hasRange || ! state.selectedTracks.isEmpty());
            item (Command::consolidate, hasClips || hasRange); m.addSeparator();
            item (Command::addMarker); item (Command::loopSelection, hasClips || hasRange); item (Command::selectAll); m.addSeparator();
            item (Command::toggleAutomationFollowsEdits, true, doc.getSong().automationFollowsEdits());
            item (Command::keepLastMove); item (Command::showAutomationLane);
            break;
        case 2:
            item (Command::zoomIn); item (Command::zoomOut); item (Command::zoom1); item (Command::zoom2); item (Command::zoom3);
            item (Command::zoomSong); item (Command::zoomSelection, hasClips || hasRange); m.addSeparator();
            {
                const auto last = doc.getSong().findTrack (state.lastSelectedTrack());
                const bool waves = last.isValid() && TimelineState::hasWaveforms (last);
                const int steps = waves ? state.waveStepsFor (last.getId()) : 0;
                item (Command::waveTaller, waves && steps < wavezoom::maxSteps);
                item (Command::waveShorter, waves && steps > wavezoom::minSteps);
                item (Command::waveReset, waves && steps != 0); m.addSeparator();
            }
            m.addItem (followPage, "Follow: Page", true, state.follow == FollowMode::page);
            m.addItem (followSmooth, "Follow: Smooth", true, state.follow == FollowMode::smooth);
            item (Command::stayWhereStopped, true, state.stayWhereStopped); m.addSeparator();
            item (Command::toggleSnap, true, state.snap.enabled);
            item (Command::toggleGainLine, true, state.showGainLine);
            item (Command::toggleBrowserAutoHide, true, browserAutoHide);
            item (Command::toggleBrowser, true, browserOpen);
            item (Command::showStepGrid, true, isTabShowing (0));
            item (Command::showPianoRoll, true, isTabShowing (1));
            item (Command::showPitch, true, isTabShowing (pitchTab));
            item (Command::maximisePanel, true, bottom.isMaximised());
            item (Command::collapsePanel, true, bottom.isCollapsed());
            item (Command::toggleMixer, true, isTabShowing (mixerTab));
            item (Command::toggleHelp, true, state.helpStripOn);
            break;
        case 3:
            m.addItem (addInstrument, "Add instrument track");
            m.addItem (add808, "Add 808 track");
            m.addItem (addAudio, "Add audio track");
            m.addItem (addVocal, "Add vocal booth");
            m.addItem (addBus, "Add bus");
            m.addItem (addFxBus, "Add FX bus");
            m.addSeparator();
            item (Command::insertPattern);
            item (Command::groupTracks, ! state.selectedTracks.isEmpty());
            item (Command::muteTrack, ! state.selectedTracks.isEmpty());
            break;
        case 4:
            item (Command::addVocalBooth);
            item (Command::togglePrePostRoll, true, state.roll.enabled);
            item (Command::toggleLoopRecord, true, state.loopRecord);
            item (Command::togglePunch, true, (bool) doc.getTree().getChildWithName (NodeType::Punch)[P::enabled]);
            item (Command::discardPass, transport->isRecording());
            m.addSeparator();
            item (Command::capture);
            item (Command::toggleCaptureBuffer, true, transport->getCaptureEnabled());
            {
                juce::PopupMenu len;
                const auto mins = transport->getCaptureMinutes();
                len.addItem (captureLength1, "1 minute", true, juce::approximatelyEqual (mins, 1.0));
                len.addItem (captureLength5, "5 minutes", true, juce::approximatelyEqual (mins, 5.0));
                len.addItem (captureLength15, "15 minutes", true, juce::approximatelyEqual (mins, 15.0));
                m.addSubMenu ("Capture buffer length", len, transport->getCaptureEnabled());
            }
            m.addSeparator();
            item (Command::toggleMetronome, true, transport->getMetronome());
            item (Command::suspendAutomation, true, doc.getSong().isAutomationSuspended());
            item (Command::audioSettings, onShowAudioSettings != nullptr);
            item (Command::pluginSettings);
            break;
        default: break;
    }
    return m;
}

void MainComponent::menuItemSelected (int id, int)
{
    if (id >= 1000) { perform ((Command) (id - 1000)); return; }
    SongEditor ed (session.getDocument());
    switch (id)
    {
        case 99: juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
        case followPage: state.follow = FollowMode::page; break;
        case followSmooth: state.follow = FollowMode::smooth; break;
        case captureLength1: case captureLength5: case captureLength15:
            transport->setCaptureSettings (transport->getCaptureEnabled(), id == captureLength1 ? 1.0 : id == captureLength5 ? 5.0 : 15.0);
            updateCapture();
            break;
        case addInstrument: ed.addTrack (TrackType::instrument, "Instrument"); break;
        case addAudio: ed.addTrack (TrackType::audio, "Audio"); break;
        case add808: if (auto id = ed.add808Track ("808"); id.isNotEmpty()) state.selectedTracks = { id }; break;
        case addVocal: topBar.onAddVocalBooth(); break;
        case addBus: mixer.selectStrip (mixer::addPlainBus (session.getDocument())); break;
        case addFxBus: mixer.selectStrip (mixer::addFxBus (session.getDocument())); break;
        default: break;
    }
    state.changed();
}
} // namespace campus
