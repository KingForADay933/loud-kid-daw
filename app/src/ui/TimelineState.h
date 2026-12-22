// LKA Campus: the timeline's on-screen state, shared by the toolbar, ruler, headers and lanes. AGPLv3.
//
// None of this is saved in the song: zoom, selection, tool and folding are per window, and track
// and take lane sizes are kept beside the song (Cache/view-sizes.json). Edits to the song go through TimelineEditor.
#pragma once
#include "AutomationWriter.h"
#include "MixerAudio.h"
#include "RenderLogic.h"
#include "TimelineEdits.h"
#include "Tools.h"
#include "TrackSizes.h"
#include "Transport.h"
#include "VocalLogic.h"
#include "WaveZoom.h"
#include <map>
#include <set>

namespace campus
{
enum class FollowMode { page, smooth };

/** A vocal track's take lane, under its comp row (Spec 8). */
struct TakeLaneRow
{
    juce::String takeId;
    int y = 0, height = 0; // content coordinates
};

/** An automation lane under a track (Spec 18). */
struct AutoLaneRow
{
    juce::String laneId;
    int y = 0, height = 0; // content coordinates
};

/** One row of the timeline: a track with lanes, or a group header. A vocal track's row also
    holds its take lanes under the main (comp) lane: `height` covers them all, `mainHeight` is
    the clip and comp lane alone. */
struct TimelineRow
{
    Track track;
    juce::String laneId;   // empty for group headers
    int y = 0, height = 0; // in content coordinates (before vertical scroll)
    int mainHeight = 0;
    int depth = 0;         // 1 for tracks folded under a group
    bool isGroup = false;
    std::vector<TakeLaneRow> takeLanes;
    bool hasTakes = false; // has takes, whether or not the lanes are folded or filtered
    /** Automation lanes (Spec 18), under the take lanes, when the track's "A" is on. */
    std::vector<AutoLaneRow> autoLanes;
    /** A bus or the master (Spec 18: a row at the bottom, for automation; no clips). */
    bool isBusRow = false;
    /** Group headers and bus/master rows hold no clips. */
    bool noClips() const { return isGroup || isBusRow; }
    /** One of this track's lanes or takes by id, without searching the whole song. */
    Lane lane (const juce::String& id) const
    {
        for (auto& l : track.getLanes()) if (l.getId() == id) return l;
        for (auto& t : track.getTakes()) if (t.getId() == id) return Lane (t.state);
        return Lane (juce::ValueTree());
    }
    const AutoLaneRow* autoLaneAt (int contentY) const
    {
        for (auto& l : autoLanes)
            if (contentY >= l.y && contentY < l.y + l.height) return &l;
        return nullptr;
    }
    const TakeLaneRow* takeLaneAt (int contentY) const
    {
        for (auto& l : takeLanes)
            if (contentY >= l.y && contentY < l.y + l.height) return &l;
        return nullptr;
    }
};

class TimelineState
{
public:
    TimelineState (SongDocument& d, Transport& t);

    void setDocument (SongDocument&);
    SongDocument& getDocument() { return *doc; }
    TimelineEditor& getEdits() { return *edits; }
    Transport& getTransport() { return transport; }
    TempoMap map() const { return doc->getSong().getTempoMap(); }

    // ---- View ---------------------------------------------------------------------------
    TimelineView view;
    int verticalScroll = 0;
    SnapSetting snap;
    FollowMode follow = FollowMode::page;
    /** Moving the view by hand pauses following until the next play (Spec 9). */
    bool followPaused = false;
    std::vector<TimelineView::State> zoomHistory; // Ctrl+right-click goes back
    void pushZoom() { zoomHistory.push_back (view.getState()); if (zoomHistory.size() > 32) zoomHistory.erase (zoomHistory.begin()); }

    juce::int64 gridTicks() const { return snap.gridTicks (view.getPixelsPerTick(), map().ticksPerBar()); }
    juce::int64 snapTick (juce::int64 t, bool alt) const { return snap.snap (t, gridTicks(), alt); }

    // ---- Rows ---------------------------------------------------------------------------
    static constexpr int groupHeight = 30;
    static constexpr int autoLaneHeight = 48, busRowHeight = 30;   // Spec 18
    /** Tracks whose automation lanes show (the header's "A"; folded by default). */
    std::set<juce::String> shownAutomation;
    /** Track and take lane heights, and which booths' lanes are locked to a preset. Also
        the waveform height per track (a picture setting, never the sound). */
    sizes::Sizes trackSizes;
    /** Alt+scroll: every track and take lane grows or shrinks; what is under the mouse (y in the
        lanes) stays there. Bus rows (automation only) and locked lanes keep their size. */
    void scrollTrackSizes (float wheelDelta, int mouseY);
    int waveStepsFor (const juce::String& trackId) const { return trackSizes.waveSteps (trackId); }
    /** Audio and vocal tracks have waveforms; the others have nothing to stretch. */
    static bool hasWaveforms (const Track& t) { return t.getType() == TrackType::audio || t.getType() == TrackType::vocal; }
    /** Sets a track's waveform height and says so in the help strip. */
    void setWaveSteps (const juce::String& trackId, int steps);
    std::set<juce::String> foldedGroups;
    std::vector<TimelineRow> layoutRows() const;
    int contentHeight() const;
    /** Row under a content-space y, or nullptr. */
    const TimelineRow* rowAt (const std::vector<TimelineRow>&, int contentY) const;

    // ---- Take lanes and comping (Spec 8) ---------------------------------------------------
    /** Vocal tracks whose take lanes are folded away (the arrow on the header). */
    std::set<juce::String> foldedTakes;
    std::map<juce::String, vocal::RatingFilter> takeFilters;
    vocal::RatingFilter filterFor (const juce::String& trackId) const
    {
        auto it = takeFilters.find (trackId);
        return it != takeFilters.end() ? it->second : vocal::RatingFilter::all;
    }
    /** The take keys 1 to 5 rate, and the comp segment Up / Down move. */
    juce::String selectedTakeTrack, selectedTake;
    int selectedCompSegment = -1;     // on selectedTakeTrack
    /** Listen: track id -> the take it plays instead of its comp. */
    std::map<juce::String, juce::String> listening;
    void setListen (const juce::String& trackId, const juce::String& takeId)
    {
        if (takeId.isEmpty()) listening.erase (trackId); else listening[trackId] = takeId;
        transport.setListenTake (trackId, takeId);
    }

    // ---- Recording controls (Spec 8) -------------------------------------------------------
    vocal::RollSettings roll;
    bool loopRecord = false;
    // MIDI keyboard recording (Spec 16), per user like the rest of the record settings.
    bool midiReplace = false;      // record menu: Replace instead of overdub
    bool midiQuantize = false;     // record menu: Quantize as I play (to the snap)
    bool captureOn = false;        // Spec 19: the "Capture on" light (an armed input or keyboard is kept)
    bool midiRecording = false;    // a MIDI pass is running (the record button lights)
    /** Opens the "Add vocal booth" panel (the window sets it). */
    std::function<void()> onAddVocalBooth;
    /** An instrument track's instrument: open its window, or show the menu to change it (Talent
        Show, 808, VST3). The window sets them (the mixer does the work). */
    std::function<void (const juce::String& trackId)> onOpenInstrument, onChangeInstrument;
    void pushRecordSettings() { transport.setPrePostRoll (roll.pre(), roll.post()); transport.setLoopRecord (loopRecord); }

    /** The pass being recorded, in ticks (set when record starts it, dropped when playback stops). */
    std::optional<RollPlan> activeRoll;
    void beginRoll (const RollPlan&);
    /** Polled by the window: drops activeRoll once its pass has stopped; true when it just did.
        Playback starts a moment after it is asked to, so a pass gets 2 s to begin. */
    bool rollEnded();
    /** What the ruler shows: the pass being recorded, else (stopped, a track armed, the roll on)
        what a press of record would do. */
    std::optional<RollPlan> shownRoll() const;
    /** Count-in, pre-roll or post-roll playing now, for audio and MIDI passes alike. */
    Transport::RollPhase rollPhase() const;

    // ---- Selection ----------------------------------------------------------------------
    std::set<juce::String> selectedClips;
    juce::StringArray selectedTracks;
    /** The track selected last, also after the selection was cleared (empty if none, or deleted).
        The waveform height keys work on it. */
    juce::String lastSelectedTrack() const;
    TimeRange range; // Ctrl-drag range; empty = none
    juce::StringArray selectedClipArray() const;
    void clearSelection() { selectedClips.clear(); range = {}; }
    /** The track that paste and keyboard commands work on: the first selected, else the first. */
    juce::String focusTrack() const;

    // ---- Tools --------------------------------------------------------------------------
    ToolSwitcher tools;
    /** The clip the Draw and Paint tools lay down, per track (the last placed, picked or opened). */
    std::map<juce::String, juce::String> currentSource;
    juce::String lastAudioSource;
    /** Source for drawing on this track: its current clip, else (instrument tracks) its first
        pattern, else the last audio picked. Empty when there is nothing to draw yet. */
    juce::String sourceForTrack (const Track&) const;
    void noteSourceUsed (const juce::String& trackId, const juce::String& sourceId);

    // ---- Transport ----------------------------------------------------------------------
    bool stayWhereStopped = false;   // N (Spec 9, T3)
    juce::int64 playStartedAt = 0;   // samples
    juce::int64 playheadTick() const { return map().samplesToTicks (transport.getPositionSamples()); }
    void togglePlay();
    void setPlayheadTick (juce::int64 tick);

    // ---- Automation (Spec 18) ---------------------------------------------------------------
    AutomationWriter& getAutomation() { return *automation; }
    /** The engine's side, for plug-in parameter names and ranges (null without an engine). */
    MixerAudio* mixerAudio() const { return dynamic_cast<MixerAudio*> (&transport); }
    /** A parameter's range: strip controls are known; plug-ins are asked. */
    autom::Range rangeOf (const ParamRef&) const;
    /** "Fader", "Send A Reverb", "VStrip: De-ess" ... */
    juce::String paramName (const ParamRef&) const;
    /** A value as the parameter shows it. */
    juce::String valueText (const ParamRef&, double value) const;
    /** The selected range on one automation lane (upper-half drag) and the selected clip. */
    struct AutoSelection { juce::String laneId; juce::int64 start = 0, end = 0; juce::String clipId; bool hasRange() const { return laneId.isNotEmpty() && end > start; } };
    AutoSelection autoSel;
    /** Shows a control's lane (making it if needed) and scrolls to it (Ctrl+Alt+A, "Show automation"). */
    juce::String showAutomationFor (const ParamRef&);
    std::function<void (const juce::String& laneId)> onRevealLane;

    // ---- Render in place (Spec 21) ------------------------------------------------------------
    /** Tracks rendering now (or waiting their turn) -> progress 0 to 1, shown as a bar with
        Cancel on the track's header. */
    std::map<juce::String, double> rendering;
    /** Render in place (consolidate false) or Consolidate on what the user picked; the window
        asks "How much of the track" and runs it. */
    std::function<void (const render::Request&, bool consolidate)> onRender;
    std::function<void (const juce::String& trackId)> onCancelRender;
    /** What Ctrl+Alt+B works on: the selected clips (on the first selected clip's track), else
        the range (its first track), else the first selected track. Empty trackId = nothing. */
    render::Request renderRequest() const;

    // ---- Help strip ---------------------------------------------------------------------
    bool helpStripOn = true;
    /** View > Clip gain line (Ctrl+Shift+Minus, Spec 17): the line shows on audio clips, and their
        upper half edits it in the Draw and Smart tools. */
    bool showGainLine = false;
    juce::String transientMessage; // shown in the help strip until the mouse moves on
    std::function<void()> onChanged; // repaint everything that shows this state
    void changed()
    {
        if (! selectedTracks.isEmpty()) rememberedTrack = selectedTracks[selectedTracks.size() - 1];
        if (onChanged) onChanged();
    }
    /** The view scrolled or zoomed and nothing else changed: redraws the timeline alone. changed()
        refreshes every panel (and searches the sound library again), far too slow for each step
        of a pan or a scroll. */
    std::function<void()> onViewChanged;
    void viewChanged() { if (onViewChanged) onViewChanged(); else changed(); }

private:
    juce::String rememberedTrack;
    float sizeWheel = 0.0f;   // small trackpad moves add up until they are worth a pixel
    SongDocument* doc;
    Transport& transport;
    bool rollPlayed = false;
    juce::uint32 rollAskedAt = 0;
    std::unique_ptr<TimelineEditor> edits;
    std::unique_ptr<AutomationWriter> automation;
};
} // namespace campus
