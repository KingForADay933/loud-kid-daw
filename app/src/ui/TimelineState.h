// LKA Campus: the timeline's on-screen state, shared by the toolbar, ruler, headers and lanes. AGPLv3.
//
// None of this is saved in the song: zoom, selection, tool, track heights and folding are
// per window. Edits to the song go through TimelineEditor.
#pragma once
#include "TimelineEdits.h"
#include "Tools.h"
#include "Transport.h"
#include "VocalLogic.h"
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
    TimelineState (SongDocument& d, Transport& t) : doc (&d), transport (t), edits (std::make_unique<TimelineEditor> (d)) {}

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
    static constexpr int defaultTrackHeight = 70, minTrackHeight = 34, maxTrackHeight = 300, groupHeight = 30;
    static constexpr int takeLaneHeight = 38;
    std::map<juce::String, int> trackHeights;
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
    bool midiRecording = false;    // a MIDI pass is running (the record button lights)
    /** Opens the "Add vocal booth" panel (the window sets it). */
    std::function<void()> onAddVocalBooth;
    void pushRecordSettings() { transport.setPrePostRoll (roll.pre(), roll.post()); transport.setLoopRecord (loopRecord); }

    // ---- Selection ----------------------------------------------------------------------
    std::set<juce::String> selectedClips;
    juce::StringArray selectedTracks;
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

    // ---- Help strip ---------------------------------------------------------------------
    bool helpStripOn = true;
    /** View > Clip gain line (Ctrl+Shift+Minus, Spec 17): the line shows on audio clips, and their
        upper half edits it in the Draw and Smart tools. */
    bool showGainLine = false;
    juce::String transientMessage; // shown in the help strip until the mouse moves on
    std::function<void()> onChanged; // repaint everything that shows this state
    void changed() { if (onChanged) onChanged(); }

private:
    SongDocument* doc;
    Transport& transport;
    std::unique_ptr<TimelineEditor> edits;
};
} // namespace campus
