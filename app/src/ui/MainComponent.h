// LKA Campus main window content: top bar, sound browser, timeline, help strip (Spec 9 layout). AGPLv3.
#pragma once
#include "BrowserPanel.h"
#include "MixerPanel.h"
#include "Keymap.h"
#include "SongSession.h"
#include "StubTransport.h"
#include "TimelinePanel.h"
#include "TopBar.h"

namespace campus
{
class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            public juce::DragAndDropContainer,
                            private juce::Timer
{
public:
    /** The app passes EngineTransport (the audio engine); tests and screenshots use the silent
        StubTransport. */
    explicit MainComponent (std::unique_ptr<Transport> transport = std::make_unique<StubTransport>());
    ~MainComponent() override;

    SongSession& getSession() { return session; }
    MixerPanel& getMixer() { return mixer; }
    /** The mixer in the bottom panel (F9), or maximised over the timeline. */
    void setMixerOpen (bool open, bool maximise = false);
    TimelineState& getState() { return state; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    void perform (Command);
    /** Asks to save unsaved changes first, then runs `then` (unless the user cancels). */
    void checkUnsavedThen (std::function<void()> then);
    void openFile (const juce::File& sessionFile);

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
    /** Coalesces many changes into one refresh (MenuBarModel already uses AsyncUpdater privately). */
    struct Refresher final : juce::AsyncUpdater
    {
        std::function<void()> fn;
        void handleAsyncUpdate() override { if (fn) fn(); }
    };
    Refresher refresher;
    void songReplaced();
    void refreshAll();
    void followPlayhead();
    void saveAs (std::function<void()> then = {});
    void save (std::function<void()> then = {});
    void openWithChooser();
    void importWithChooser();
    void importFiles (const juce::StringArray&, juce::String laneId, juce::int64 tick);
    void showMessage (const juce::String& title, const juce::String& text);
    void pushCurrentPatterns();
    void zoomTo (juce::int64 start, juce::int64 end);
    juce::String helpText() const;

    SongSession session;
    std::unique_ptr<Transport> transport;
    WaveformCache waveforms;
    TimelineState state;
    CampusLook look;
    TopBar topBar;
    BrowserPanel browser;
    TimelinePanel timeline;
    MixerPanel mixer;
    bool mixerOpen = false, mixerMaximised = false;
    int mixerHeight = MixerPanel::defaultHeight;
    ClipClipboard clipboard;
    std::unique_ptr<juce::FileChooser> chooser;
    bool browserOpen = true;
    juce::String lastHelp;
    juce::uint32 messageShownAt = 0;
    juce::String markerDigits;   // numpad period, number, period
    bool markerEntry = false;
    static constexpr int helpHeight = 24, browserWidth = 200, topHeight = 56;
};
} // namespace campus
