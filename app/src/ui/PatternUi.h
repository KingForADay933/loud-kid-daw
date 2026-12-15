// LKA Campus: what the step grid and the piano roll share on screen (Specs 6 and 13). AGPLv3.
//
// Not song data: which instrument track is on top of the grid, which row the piano roll edits,
// and the piano roll's view preferences (Spec 13: snap, new note length, Keep in key and
// auditioning are per user, never saved in the song).
#pragma once
#include "ChordLogic.h"
#include "PatternLogic.h"
#include <map>
#include <set>
#include "TimelineState.h"
#include "SoundSwap.h"

namespace campus
{
namespace pitch { class PitchAnalyses; }

struct PatternUi
{
    explicit PatternUi (TimelineState& s) : state (s) {}
    TimelineState& state;

    juce::String selectedTrack;     // the instrument track whose pattern is on top
    juce::String pianoRow;          // the note row the piano roll edits
    bool showOtherTracks = true;    // Spec 6: on by default
    /** The step grid's Roll brush: while on, painted steps get this roll (ticks 0 = brush off).
        Its velocity and pitch ramps are also what Alt+click and R give a step. */
    patterns::RollSettings rollBrush { 0, 0, 0 };
    patterns::RollSettings lastRoll { 120, 0, 0 };   // the brush's rate when it was last on

    juce::int64 snapTicks = 240;    // Spec 13: 1/16
    juce::int64 newNoteTicks = 960; // Spec 13: 1/4, then whatever was last drawn
    bool keepInKey = true;          // Spec 13: on for every song (owner, 11 Dec 2026)
    bool audition = true;           // Spec 13: on, with a preference to turn it off

    // Spec 15 (per user, like the rest of the piano roll's view).
    bool chordTool = false;                         // C: click a row to stamp a chord on it
    patterns::ChordSettings chord;                  // triad, root position, Auto
    enum class Ghosts { off, thisPattern, chosen, vocal };
    Ghosts ghosts = Ghosts::thisPattern;
    /** "Choose rows...": per edited row ("pattern/row"), the rows ("pattern/row") ticked for it. */
    std::map<juce::String, std::set<juce::String>> chosenGhostRows;
    patterns::Fold fold = patterns::Fold::off;
    /** VPitch's analyses, for Vocal ghosts (set by the main window). */
    pitch::PitchAnalyses* analyses = nullptr;

    // Spec 20: the sound library, for library sounds dropped on rows and Alt+Up / Down swaps.
    library::LibraryIndex* library = nullptr;
    /** A library file made ready for a pad: "starter:<name>" for kit sounds, else the file copied
        into the song's Audio/ as WAV (Spec 2) as "song:Audio/<name>.wav". Empty, with `error`
        set, when it can't be. */
    std::function<juce::String (const juce::File&, juce::String& error)> padFileFor;
    /** Each row's swap list ("track/row"), kept between Alt+Up / Down presses. Not song data. */
    std::map<juce::String, library::SwapChain> swapChains;

    std::function<void()> onOpenPianoRoll;   // the bottom panel switches tabs
    std::function<void()> onOpenGrid;
    /** Opens the mixer with this strip selected (a kit sound's own channel, or the kit's). */
    std::function<void (const juce::String& trackId)> onShowInMixer;

    Song song() const { return state.getDocument().getSong(); }

    std::vector<Track> instrumentTracks() const
    {
        std::vector<Track> out;
        for (auto& t : song().getTracks())
            if (t.getType() == TrackType::instrument) out.push_back (t);
        return out;
    }

    /** The grid's track: the one picked, else a selected instrument track, else the first. */
    Track track() const
    {
        auto s = song();
        if (auto t = s.findTrack (selectedTrack); t.isValid() && t.getType() == TrackType::instrument) return t;
        for (auto& id : state.selectedTracks)
            if (auto t = s.findTrack (id); t.getType() == TrackType::instrument) return t;
        auto all = instrumentTracks();
        return all.empty() ? Track() : all.front();
    }

    /** A track's current pattern (Spec 6: the one last opened, picked or placed). */
    Pattern patternFor (const Track& t) const
    {
        if (! t.isValid()) return {};
        auto src = state.sourceForTrack (t);
        auto p = song().findPattern (src);
        return p.isValid() && p.getTrackId() == t.getId() ? p : Pattern();
    }
    Pattern pattern() const { return patternFor (track()); }

    void selectTrack (const juce::String& trackId)
    {
        selectedTrack = trackId;
        state.selectedTracks = { trackId };
    }

    void setCurrentPattern (const juce::String& trackId, const juce::String& patternId)
    {
        state.noteSourceUsed (trackId, patternId);
        state.getTransport().setCurrentPattern (trackId, patternId);
    }

    /** The piano roll's row: the one picked if it is still a note row of the track, else the
        track's first note row. */
    Row row() const
    {
        auto t = track();
        Row first;
        for (auto& r : t.getRows())
        {
            if (r.getKind() != RowKind::note) continue;
            if (r.getId() == pianoRow) return r;
            if (! first.isValid()) first = r;
        }
        return first;
    }

    void preview (const juce::String& trackId, const juce::String& rowId, int note, int velocity = 100)
    {
        if (audition) state.getTransport().previewNote (trackId, rowId, note, velocity);
    }

    void say (const juce::String& text) { state.transientMessage = text; }

    /** Where the playhead is inside a pattern, in ticks, or -1 when the pattern is not playing
        (Pattern mode: the current pattern loops; Song mode: inside a clip of it on its track). */
    juce::int64 playTickIn (const Pattern& p) const
    {
        auto& t = state.getTransport();
        if (! p.isValid() || ! t.isPlaying() || p.getLengthTicks() <= 0) return -1;
        const auto s = song();
        const auto tick = state.playheadTick();
        if (s.getPlayMode() == PlayMode::pattern)
        {
            if (state.sourceForTrack (s.findTrack (p.getTrackId())) != p.getId()) return -1;
            return tick % p.getLengthTicks();
        }
        for (auto& lane : s.findTrack (p.getTrackId()).getLanes())
            for (auto& c : lane.getClips())
                if (c.getSource() == p.getId() && tick >= c.getStart() && tick < c.getStart() + c.getLength())
                    return (tick - c.getStart() + c.getOffset()) % p.getLengthTicks();
        return -1;
    }
};
} // namespace campus
