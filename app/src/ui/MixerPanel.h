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
#include "TimelineState.h"
#include <LoudKidCore/dsp/LoudnessMeter.h>

namespace campus
{
class MixerPanel final : public juce::Component, private juce::Timer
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
    static constexpr int minimumHeight = 470, defaultHeight = 520;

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
    void showInsertMenu (const juce::String& trackId, int slot);
    /** The instrument track's instrument slot (Spec 11): Talent Show or a VST3 instrument. */
    void showInstrumentMenu (const juce::String& trackId);
    void openInstrument (const juce::String& trackId);
    /** "VStrip", or a VST3's name; status gets "missing", "bad output" ... when there is one. */
    juce::String insertLabel (const Insert&, juce::String* status) const;
    /** Every VST3 writes its current state into the song (before a save or an export). */
    void capturePluginStates();
    /** An instrument track changed instrument (the step grid may want to refresh). */
    std::function<void (const juce::String& trackId)> onInstrumentChanged;
    void showOutputMenu (const juce::String& trackId);
    void showStripMenu (const juce::String& trackId);
    void showSendMenu (const juce::String& trackId, const juce::String& sendId);

private:
    class Strip;
    class PluginWindow;
    class DuckEditor;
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
    bool openVst3Window (const juce::String& insertId, const juce::String& title, const Insert&);
    /** Centre x of a strip's top, in panel coordinates (clamped into the visible area), or -1. */
    int stripCentreX (const juce::String& trackId) const;
    juce::Rectangle<int> band() const;
    struct Arrow { juce::String target; juce::Rectangle<int> area; bool sidechainOnly; };
    std::vector<Arrow> arrows() const;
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
};
} // namespace campus
