// LKA Campus mixer panel (Spec 10): channel strips, the routing view and plug-in windows. AGPLv3.
//
// The bottom panel's Mixer tab (F9, or the Mixer button); the panel's Maximise gives it the
// whole window. Track and bus strips scroll sideways; the Mix bus and Master stay pinned on the
// right. Selecting a strip (click its name) draws its cables in the band above the strips, with
// an arrow on every strip it could send to: click = send at 0 dB, Ctrl-click = make it the
// output, right-click = sidechain to it. What to show and which routes are allowed comes from
// MixerLogic (headless, tested); every change goes through SongEditor as an undo step.
#pragma once
#include "CampusLook.h"
#include "MixerAudio.h"
#include "MixerLogic.h"
#include "PluginWindowLogic.h"
#include "TimelineState.h"
#include <LoudKidCore/dsp/LoudnessMeter.h>

namespace campus
{
class PluginKeyHook;

class MixerPanel final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    MixerPanel (TimelineState&, MixerAudio* audio);
    ~MixerPanel() override;

    /** The song's tracks or buses changed: rebuilds the strips. */
    void refresh();
    /** New song: closes plug-in windows and forgets meters. */
    void songReplaced();

    /** The strip whose cables are drawn (empty = none). */
    void selectStrip (const juce::String& trackId);
    juce::String getSelectedStrip() const { return selected; }

    /** A short message for the help strip ("That route would make a loop."). */
    std::function<void (const juce::String&)> onMessage;
    /** Still, believable meter levels for screenshots (no engine). */
    void setDemoMeters (bool on) { demoMeters = on; }
    /** Opens an insert's window (screenshots use it for the Duck editor). */
    void openInsert (const juce::String& trackId, int slot);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int headerHeight = 28, bandHeight = 30, stripWidth = 120, masterWidth = 150;
    static constexpr int minimumHeight = 492, defaultHeight = 542;   // +22: the instrument slot

    // ---- shared with the strips --------------------------------------------------------------
    struct MeterState
    {
        float peak[2] {}, hold[2] {}, rms[2] {};
        juce::uint32 holdAt[2] {};
        bool clip = false;
    };
    const MeterState& meterFor (const juce::String& trackId) { return meters[trackId]; }
    void resetClip (const juce::String& trackId) { meters[trackId].clip = false; }
    struct Loudness { float momentary = -100, shortTerm = -100, integrated = -100, truePeak = -100; };
    Loudness getLoudness() const { return loud; }
    void resetLoudness();
    TimelineState& getState() { return state; }
    SongDocument& doc() { return state.getDocument(); }
    void say (const juce::String& text) { if (onMessage) onMessage (text); }
    juce::String hoveredSend;   // lights that send's cable (Spec 10)
    /** The insert slot's menu. trackId may be a clip or comp FX range (clip FX, Spec 17); anchor:
        the component the search box opens over (the mixer itself when null). */
    void showInsertMenu (const juce::String& trackId, int slot, juce::Component* anchor = nullptr);
    /** The instrument track's instrument slot (Spec 11): Talent Show or a VST3 instrument. */
    void showInstrumentMenu (const juce::String& trackId);
    void openInstrument (const juce::String& trackId);
    /** Opens the window of the insert just put in this slot once the engine has loaded it (up to
        ~4 s). Does nothing if that insert has left the slot by then. */
    void openInsertWhenLoaded (const juce::String& ownerId, int slot, const juce::String& insertId, int triesLeft = 40);
    /** Opens the instrument's window; a just-chosen one once the engine has loaded it (up to ~4 s). */
    void openInstrumentWhenLoaded (const juce::String& trackId, int triesLeft = 40);
    /** The 808 panel for a track playing 808, on its own (screenshots). */
    juce::Component* create808Panel (const juce::String& trackId);
    /** "VStrip", or a VST3's name; status gets "missing", "bad output" ... when there is one. */
    juce::String insertLabel (const Insert&, juce::String* status) const;
    /** Every VST3 writes its current state into the song (before a save or an export). */
    void capturePluginStates();
    /** An instrument track changed instrument (the step grid may want to refresh). */
    std::function<void (const juce::String& trackId)> onInstrumentChanged;
    void showOutputMenu (const juce::String& trackId);
    void showStripMenu (const juce::String& trackId);
    // Automation (Spec 18): right-click items on a control, and the strip's mode chip.
    void addAutomationItems (juce::PopupMenu&, const ParamRef&);
    bool handleAutomationItem (int choice, const ParamRef&);
    void showAutomationMenu (const ParamRef&);
    void showTrackModeMenu (const juce::String& trackId, juce::Rectangle<int> screenArea);
    void releaseHeldParams();
    std::set<juce::String> heldParams;
    std::vector<ParamRef> heldRefs;
    bool pluginGesture = false;
    void showSendMenu (const juce::String& trackId, const juce::String& sendId);

    // ---- plug-in windows (click-away, pin, keys; see PluginWindowLogic.h) -------------------
    /** True for the Campus main window: a press there closes unpinned plug-in windows. Unset =
        windows never close on a click (screenshots). */
    std::function<bool (juce::Component* topLevel)> isCampusWindow;
    /** A key pressed in a plug-in window, offered to Campus (Keys: Campus). True = Campus used it. */
    std::function<bool (const juce::KeyPress&)> onPluginWindowKey;
    /** A key Campus took from a plug-in window was released (tool letters: hold to borrow). */
    std::function<void()> onPluginWindowKeyUp;
    pluginwindow::KeyTarget getPluginKeyTarget() const { return keyTarget; }
    /** Sets where keys go for every plug-in window (and updates their Keys buttons). */
    void setPluginKeyTarget (pluginwindow::KeyTarget);
    /** The Keys button was clicked (the app saves the choice in Campus.settings). */
    std::function<void (pluginwindow::KeyTarget)> onPluginKeyTargetChanged;
    /** Number of plug-in windows open (tests and screenshots). */
    int getNumPluginWindows() const { return (int) windows.size(); }

private:
    class Strip;
    class PluginWindow;
    class PluginFrame;
    struct ClickAwayListener;
    class DuckEditor;
    class Bass808Editor;
    struct ScrollViewport final : juce::Viewport
    {
        std::function<void()> onScroll;
        void visibleAreaChanged (const juce::Rectangle<int>&) override { if (onScroll) onScroll(); }
    };

    void timerCallback() override;
    void updateMeters();
    void updateLoudness();
    void closeStaleWindows();
    void openWindow (const juce::String& insertId, const juce::String& title, std::shared_ptr<engine::Processor>,
                     juce::Component* editor, bool resizable);
    /** Built in, or a VST3 that is installed on this PC. */
    static bool canLoad (const Insert&);
    bool openVst3Window (const juce::String& insertId, const juce::String& title, const Insert&);
    /** Centre x of a strip's top, in panel coordinates (clamped into the visible area), or -1. */
    int stripCentreX (const juce::String& trackId) const;
    /** False for a strip whose centre is scrolled out of view (stripCentreX clamps it). */
    bool isStripCentreVisible (const juce::String& trackId) const;
    juce::Rectangle<int> band() const;

    // Dragging a strip by its name to reorder (the playlist shows the same order).
    void dragStrip (const juce::String& trackId, int panelX);
    void dropStrip (const juce::String& trackId);
    juce::String movingStrip, dropTarget;
    bool dropAfter = false;
    int dropX = 0;   // content coordinates
    struct Arrow { juce::String target; juce::Rectangle<int> area; bool sidechainOnly; };
    std::vector<Arrow> arrows() const;
    /** The orange x on a strip at the other end of one of the selected strip's sidechains. */
    struct SidechainCross { juce::String from, to, strip; juce::Rectangle<int> area; };
    std::vector<SidechainCross> sidechainCrosses() const;
    /** The menu on another strip's arrow or cable end: route only, send, sidechain, and removals. */
    void showRouteMenu (const juce::String& otherId, juce::Rectangle<int> area);
    void applyRoute (const mixer::RouteOption&);
    /** Cable ends on other strips (where there is no arrow): click or right-click for the menu. */
    std::vector<Arrow> cableEnds() const;
    /** Removes a sidechain (and an untouched Duck) and says what happened. */
    void unsidechain (const juce::String& fromId, const juce::String& toId);
    void arrowClicked (const Arrow&, const juce::MouseEvent&);

    TimelineState& state;
    MixerAudio* audio;
    ScrollViewport viewport;
    juce::Component content, pinnedArea;
    std::vector<std::unique_ptr<Strip>> strips, pinned;
    ChipButton addFxButton { "+ FX bus" }, addBusButton { "+ Bus" };
    juce::String selected;
    bool demoMeters = false, wasPlaying = false;

    std::map<juce::String, MeterState> meters;
    lkc::LoudnessMeter loudness;
    double loudnessRate = 0.0;
    std::vector<float> tapL, tapR;
    Loudness loud;

    std::map<juce::String, std::unique_ptr<PluginWindow>> windows;   // by insert id
    std::map<juce::String, juce::Point<int>> windowPositions;         // Spec 11: reopen where they were
    std::set<juce::String> pinnedWindows;                             // by insert id, for this run
    pluginwindow::KeyTarget keyTarget = pluginwindow::KeyTarget::campus;
    pluginwindow::ClickAway clickAway;
    std::unique_ptr<ClickAwayListener> clickAwayListener;
    std::unique_ptr<PluginKeyHook> keyHook;
    void closeWindow (const juce::String& insertId);
    void pressOnDesktop (const juce::MouseEvent&);
    void updateKeyHook();
};
} // namespace campus
