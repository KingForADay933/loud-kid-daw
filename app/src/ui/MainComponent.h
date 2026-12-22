// LKA Campus main window content: top bar, sound browser, timeline, help strip (Spec 9 layout). AGPLv3.
#pragma once
#include "BottomPanel.h"
#include "BrowserPanel.h"
#include "EdgePanel.h"
#include "PianoRollPanel.h"
#include "StepGridPanel.h"
#include "MixerPanel.h"
#include "Keymap.h"
#include "MidiRecord.h"
#include "MidiCapture.h"
#include "SongSession.h"
#include "StubTransport.h"
#include "TimelinePanel.h"
#include "TopBar.h"
#include "VocalBoothPanel.h"
#include "PitchPanel.h"
#include "TunedClip.h"
#include "LibraryScanner.h"
#include "Renderer.h"
#include "Tips.h"
#include "AudioImport.h"
#include "SlowPluginWatch.h"
#include <deque>

namespace campus
{
class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            public juce::DragAndDropContainer,
                            private juce::FocusChangeListener,
                            private juce::Timer
{
public:
    /** The app passes EngineTransport (the audio engine); tests and screenshots use the silent
        StubTransport. */
    explicit MainComponent (std::unique_ptr<Transport> transport = std::make_unique<StubTransport>());
    ~MainComponent() override;

    SongSession& getSession() { return session; }
    /** Keeps track and take lane sizes beside the song (on save, song close and quit). */
    void saveViewSizes();
    MixerPanel& getMixer() { return mixer; }
    /** The mixer tab of the bottom panel (F9), optionally maximised over the timeline. */
    void setMixerOpen (bool open, bool maximise = false);
    /** "Add vocal booth" (Spec 8): the panel over the timeline. */
    void showBoothPanel();
    TimelineState& getState() { return state; }
    PatternUi& getPatternUi() { return patternUi; }
    TimelinePanel& getTimeline() { return timeline; }
    /** F6 / F7 on the tab already showing: true when the panel is enlarged or has the keyboard, so
        the press closes it. A small panel without the keyboard gets the keyboard instead. */
    bool isTabShowing (int tab) const { return bottom.getCurrentTab() == tab && ! bottom.isCollapsed(); }
    bool secondPressCloses (int tab) const;
    /** Toggles a bottom tab off (F6, F7, F9, Ctrl+Shift+T): back to the grid or piano roll at the small default
        height, with the timeline as the biggest part of the window and the keyboard on it. */
    void closeBottomTab();
    BottomPanel& getBottomPanel() { return bottom; }
    PianoRollPanel& getPianoRoll() { return piano; }
    BrowserPanel& getBrowser() { return browser; }
    /** Auto-hide (View menu, Shift+F8, the browser's pin): the browser tucks away at the left
        edge and opens over the timeline when the mouse rests there. Kept per user. */
    void setBrowserAutoHide (bool);
    /** Shows the browser. While it auto-hides: `stay` keeps it until a click elsewhere. */
    void showBrowser (bool stay = true);
    StepGridPanel& getGrid() { return grid; }
    /** Screenshots: waits (up to `ms`) for the library scan, then shows what it found. */
    void waitForLibrary (int ms)
    {
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (libraryScanner != nullptr && libraryScanner->isBusy() && juce::Time::getMillisecondCounter() < until)
            juce::Thread::sleep (20);
        browser.libraryChanged();
    }
    /** Screenshot scene 25: adds a folder to the library ("Add folder...") and scans it. */
    void addLibraryFolder (const juce::File& dir)
    {
        libraryIndex.addPlace (dir, "user");
        if (libraryScanner != nullptr) libraryScanner->scan (dir);
    }
    /** Screenshot scenes: waits for VPitch's analyses, then redraws what shows them. */
    void settlePitchAnalyses() { analyses.waitUntilIdle (10000); piano.refresh(); pitchPanel.analysesChanged(); }
    /** Screenshot scene 15: the Pitch tab on a vocal track, its notes analysed, a few tuned. */
    void openPitchForScene (const juce::String& trackId);
    /** Opens a pattern in the step grid (double-click a pattern clip, Spec 6). */
    void openPattern (const juce::String& patternId);
    /** Opens a note row in the piano roll (Spec 13). */
    void openPianoRoll (const juce::String& patternId, const juce::String& rowId);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    /** A key pressed in a plug-in window with "Keys: Campus": true if Campus used it. */
    bool keyFromPluginWindow (const juce::KeyPress&);

    void perform (Command);
    /** Asks to save unsaved changes first, then runs `then` (unless the user cancels). */
    void checkUnsavedThen (std::function<void()> then);
    void openFile (const juce::File& sessionFile);

    /** The processors an export renders with (built-ins and VST3s); null = export is off. */
    engine::ProcessorFactory renderFactory;
    /** Songs opened from now on get this plug-in's inserts bypassed (crash recovery, Spec 11). */
    juce::String bypassPluginOnOpen;
    /** Opens the export panel (Spec 12). */
    void showExport();

    /** Options > Audio settings (the app owns the device; null hides the item). */
    std::function<void()> onShowAudioSettings;

    /** Window title text ("Late Bus - Campus"). */
    std::function<void (const juce::String&)> onTitleChanged;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
    void menuItemSelected (int itemId, int menuIndex) override;

private:
    void timerCallback() override;
    void globalFocusChanged (juce::Component*) override;
    juce::Component::SafePointer<juce::Component> lastFocus;   // in this window, for plug-in window keys
    /** Coalesces many changes into one refresh (MenuBarModel already uses AsyncUpdater privately). */
    struct Refresher final : juce::AsyncUpdater
    {
        std::function<void()> fn;
        void handleAsyncUpdate() override { if (fn) fn(); }
    };
    Refresher refresher, viewRefresher;
    bool refreshAfterDrag = false;   // a lane drag changed something the other panels have not shown yet
    void songReplaced();
    void refreshAll();
    /** After a scroll or zoom: the timeline, and what shows its zoom or grid. */
    void refreshView();
    void followPlayhead();
    void saveAs (std::function<void()> then = {});
    /** Cache/view-sizes.json in the song folder; none for a song never saved. */
    juce::File viewSizesFile() const;
    void loadViewSizes();
    void save (std::function<void()> then = {});
    void openWithChooser();
    void importWithChooser();
    void importFiles (const juce::StringArray&, juce::String laneId, juce::int64 tick);
    void pumpImport();
    void finishImport (std::vector<audioimport::BackgroundImport::Item>&);
    std::unique_ptr<audioimport::BackgroundImport> importJob;   // converting on a worker thread
    juce::String importLane;
    juce::int64 importTick = 0;
    juce::File importFolder;
    const SongDocument* importDoc = nullptr;
    void showMessage (const juce::String& title, const juce::String& text);
    void pushCurrentPatterns();
    void zoomTo (juce::int64 start, juce::int64 end);
    juce::String helpText() const;
    void startRecording();
    // MIDI keyboard (Spec 16)
    std::unique_ptr<patterns::MidiRecordSession> midiSession;
    juce::int64 midiStopAtTick = -1, midiLastTick = 0;
    /** Starts a MIDI pass on an armed instrument track. Returns false when it could not. */
    bool startMidiRecording (const Track&, bool audioToo);
    /** Timer: feeds the pass what was played, commits loop cycles, ends it when the transport stops. */
    void midiTick();
    void finishMidiRecording();
    /** Where the keyboard plays: the armed instrument track, else the grid's track. */
    void updateMidiTarget();
    void stepCompTake (int dir);
    // Render in place (Spec 21): one render at a time, the rest wait their turn. Each runs its
    // own engine from the timer, so playback keeps going.
    void renderSelection (bool consolidate);
    void requestRender (const render::Request&, bool consolidate);
    void queueRender (const render::Request&, render::Scope);
    void pumpRender();
    void finishRender();
    void cancelRender (const juce::String& trackId);
    std::unique_ptr<Renderer> renderer;
    std::deque<render::Plan> renderQueue;
    // Capture (Spec 19)
    void captureNow();
    void updateCapture();
    double playStartMs = 0.0;
    bool wasPlaying = false, midiHistoryOn = false;

    SongSession session;
    std::unique_ptr<Transport> transport;
    WaveformCache waveforms;
    TimelineState state;
    CampusLook look;
    TopBar topBar;
    BrowserPanel browser;
    TimelinePanel timeline;
    PatternUi patternUi { state };
    BottomPanel bottom;
    StepGridPanel grid { patternUi };
    PianoRollPanel piano { patternUi };
    MixerPanel mixer;
    VocalBoothPanel booth { state };
    // Inline VPitch (Spec 14): analyses run in the background; the tuned clip player reads them.
    pitch::PitchAnalyses analyses;
    pitch::TunedClips tunedClips { analyses };
    PitchPanel pitchPanel { state, analyses };
    static constexpr int mixerTab = 2, pitchTab = 3;
    void openPitch (const juce::String& trackId, const juce::String& takeId, const juce::String& clipId);
    void syncPitchFolder();
    int lastPatternTab = 0;
    ClipClipboard clipboard;
    std::unique_ptr<juce::FileChooser> chooser;
    // The sound browser's library (Spec 20): one index for all songs, scanned in the background.
    library::LibraryIndex libraryIndex;
    Refresher libraryRefresher;
    std::unique_ptr<library::LibraryScanner> libraryScanner;
    void openLibrary();
    /** A library file made ready for a step grid pad (PatternUi::padFileFor). */
    juce::String padFileFor (const juce::File&, juce::String& error);
    bool browserOpen = true;       // showing now, docked or slid out from the edge
    bool browserAutoHide = false;
    EdgePanel browserEdge;
    /** The strip at the window's left edge that opens the hidden browser. */
    struct EdgeStrip final : juce::Component, juce::SettableTooltipClient
    {
        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override { if (onPress) onPress(); }
        std::function<void()> onPress;
    };
    EdgeStrip edgeStrip;
    void hideBrowser();
    /** Timer: opens and closes the hidden browser as the mouse comes and goes. */
    void updateBrowserEdge();
    void layoutBrowser (juce::Rectangle<int>& area);
    juce::String lastHelp;
    juce::uint32 messageShownAt = 0;
    /** Spec 11: names a VST3 that keeps making the audio fall behind. */
    mixer::SlowPluginWatch slowPlugins;
    int slowPluginTick = 0;
    void watchSlowPlugins();
    juce::String markerDigits;   // numpad period, number, period
    bool markerEntry = false;
    static constexpr int helpHeight = 24, browserWidth = 272, edgeWidth = 10, topHeight = 56;
    /** Hover tips for every control in this window (each plug-in, Export and call-out window has its own). */
    juce::TooltipWindow tipWindow { this, tips::delayMs };
};
} // namespace campus
