// LKA Campus timeline panel: tool bar, ruler, track headers, lanes and overview strip (Spec 9). AGPLv3.
#pragma once
#include "LaneCanvas.h"
#include "TrackOrder.h"

namespace campus
{
/** Tool picker (FL letters), snap size and follow mode. */
class TimelineToolbar final : public juce::Component
{
public:
    explicit TimelineToolbar (TimelineState&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    TimelineState& state;
    juce::OwnedArray<ChipButton> toolButtons;
    ChipButton snapSize { "Snap" }, pageButton { "Page" }, smoothButton { "Smooth" };
};

/** Bars and beats; loop range in the top half, markers in the bottom half; click moves the playhead. */
class Ruler final : public juce::Component, public juce::TooltipClient
{
public:
    explicit Ruler (TimelineState&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    TimelineState& state;
    enum class Mode { none, playhead, loop, loopStart, loopEnd, punch, punchStart, punchEnd } mode = Mode::none;
    juce::int64 anchor = 0;
};

/** Track headers: swatch, name, arm / mute / solo, height dividers, group folding, add track.
    Dragging a header reorders tracks (the mixer shows the same order). */
class TrackHeaders final : public juce::Component, public juce::TooltipClient
{
public:
    explicit TrackHeaders (TimelineState&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    /** The tip for the button or part under the mouse (R, M, S, A, Mon, input, stars ...). */
    juce::String getTooltip() override;

    void showAddTrackMenu();
    void addVst3InstrumentTrack (const PluginRef&);
    static constexpr int addRowHeight = 36;
    /** Tracks at least this tall have room for the line between the name and the buttons. */
    static constexpr int secondLineHeight = 66;

private:
    struct Buttons { juce::Rectangle<int> arm, mute, solo, fold, monitor, input, takesFold, filter, laneSize, tune, automation; };
    Buttons buttonsFor (const TimelineRow&, int y) const;
    /** A take lane's header (Spec 8): colour swatch, name, 1-5 stars, Listen. */
    struct TakeParts { juce::Rectangle<int> swatch, name, listen; std::array<juce::Rectangle<int>, 5> stars; };
    TakeParts takePartsFor (const TakeLaneRow&, int y) const;
    void paintTakeLane (juce::Graphics&, const TimelineRow&, const TakeLaneRow&);
    bool takeLaneMouseDown (const juce::MouseEvent&, const TimelineRow&, const TakeLaneRow&);
    void renameTake (const juce::String& trackId, const juce::String& takeId, int y);
    void showTakeMenu (const juce::String& trackId, const juce::String& takeId, int y);
    // Track and take lane sizes: presets, and locking all of a booth's lanes to one.
    juce::PopupMenu lockMenu (const juce::String& trackId, bool withTitle = false) const;
    void applyLockChoice (const juce::String& trackId, int menuChoice);
    /** Makes a size change without the lane it was asked for moving on screen. */
    void keepingLaneInPlace (const juce::String& takeId, const std::function<void()>& change);
    /** The take lane whose bottom edge is under the mouse, or nullptr. */
    const TakeLaneRow* laneEdgeAt (const TimelineRow&, int mouseY) const;
    juce::Rectangle<int> addButtonArea() const;
    /** Spec 21: the progress bar and Cancel over a rendering track's header. */
    juce::Rectangle<int> renderBarFor (const TimelineRow&, int y) const;
    static constexpr int waveMenuBase = 400;   // track menu ids: 400 + wavezoom steps
    void renameTrack (const TimelineRow&, int y);
    /** An automation lane's header (Spec 18): parameter picker, mode chip, value, remove. */
    struct AutoParts { juce::Rectangle<int> name, mode, value, remove; };
    AutoParts autoPartsFor (int y) const;
    void paintAutoLane (juce::Graphics&, const TimelineRow&, const AutoLaneRow&);
    bool autoLaneMouseDown (const juce::MouseEvent&, const TimelineRow&, const AutoLaneRow&);
    void showParamPicker (const juce::String& trackId, const juce::String& laneId, juce::Rectangle<int> area);
    void toggleAutomation (const TimelineRow&);
public:
    /** Asks the window to reveal a take's file (Explorer). */
    std::function<void (const juce::String& audioId)> onRevealAudio;
    /** The Tune button on a vocal track with takes (Spec 14): opens the pitch editor on its comp. */
    std::function<void (const juce::String& trackId)> onTune;
private:

    TimelineState& state;
    juce::String resizing, resizingTake;   // the track, and its take lane when that is what is dragged
    int resizeStartHeight = 0, resizeStartY = 0;
    bool resizeAll = false;

    // Dragging a header to reorder: armed by a press on it, live after a few pixels.
    juce::StringArray moving;
    bool moveStarted = false;
    juce::String collapseTo;      // pressed one of several selected tracks: a plain click selects it alone
    order::Drop drop;
    static constexpr int moveThreshold = 5;
    order::Drop dropAt (int mouseY) const;
    void dragHeaders (const juce::MouseEvent&);
    std::unique_ptr<juce::TextEditor> nameEditor;
};

/** The song in miniature, as the horizontal scrollbar: drag the ends to zoom, the middle to scroll. */
class OverviewStrip final : public juce::Component
{
public:
    explicit OverviewStrip (TimelineState&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    juce::int64 songSpan() const;
    TimelineState& state;
    enum class Mode { none, scroll, left, right } mode = Mode::none;
    double startTick = 0, endTick = 0;
};

class TimelinePanel final : public juce::Component, private juce::ScrollBar::Listener
{
public:
    TimelinePanel (TimelineState&, WaveformCache&);
    void refresh();
    /** Redraws after a scroll or zoom, without touching the toolbar's controls unless the zoom
        changed (returns true then). Headers only redraw when they moved, or with `headersToo`
        (playback: automation values move). */
    bool refreshView (bool headersToo = false);
    void resized() override;
    void paint (juce::Graphics&) override;

    LaneCanvas& getCanvas() { return canvas; }
    TrackHeaders& getHeaders() { return headers; }
    static constexpr int headerWidth = 200, rulerHeight = 30, toolbarHeight = 40, overviewHeight = 22;

private:
    void scrollBarMoved (juce::ScrollBar*, double) override;
    TimelineState& state;
    TimelineToolbar toolbar;
    Ruler ruler;
    TrackHeaders headers;
    LaneCanvas canvas;
    OverviewStrip overview;
    juce::ScrollBar vScroll { true };
    void syncScrollBar();
    double shownZoom = 0.0;   // pixels per tick and scroll when last refreshed
    int shownScroll = 0;
};
} // namespace campus
