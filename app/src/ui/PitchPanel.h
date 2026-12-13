// LKA Campus inline VPitch editor: the "Pitch" tab of the bottom panel (Spec 14). AGPLv3.
//
// Shows the notes of a vocal track's comp (each segment's notes in its take's colour), one take, or
// one audio clip, as blobs on semitone rows tinted by the song key like the piano roll, with the
// sung pitch drawn inside. Every gesture is one undo step and is saved on the clip (format 4); the
// clip player tunes while it plays, so an edit is heard at once.
#pragma once
#include "CampusLook.h"
#include "PitchAnalyses.h"
#include "TimelineState.h"
#include <set>

namespace campus
{
class PitchPanel final : public juce::Component, private juce::Timer
{
public:
    PitchPanel (TimelineState&, pitch::PitchAnalyses&);
    ~PitchPanel() override;

    /** What to show: a vocal track's comp (clipId empty), one take of it, or one audio clip. */
    void openTrack (const juce::String& trackId, const juce::String& takeId = {});
    void openClip (const juce::String& clipId);
    /** Opens whatever the timeline has selected (a clip, else a selected vocal track). False if nothing fits. */
    bool openSelection();
    void refresh();
    void playheadMoved();
    /** Re-reads the notes after an analysis finished. */
    void analysesChanged();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onToggleMaximise;
    std::function<void (const juce::String&)> onMessage;

    static constexpr int toolbarHeight = 40, inspectorWidth = 200;

    // ---- What is shown (public for the headless tests) ---------------------------------------
    struct Piece
    {
        juce::String clipId, label;
        juce::Colour colour;
        juce::int64 clipStart = 0, fileOffset = 0;      // timeline samples / file samples
        juce::int64 visFrom = 0, visTo = 0;            // timeline samples shown
        std::shared_ptr<const pitch::ClipAnalysis> analysis;
        pitch::PitchEdits edits;
        std::vector<pitch::Note> notes;
        pitch::Plan plan;
        double progress = -1.0;                        // analysis progress while not ready
        juce::int64 toTimeline (juce::int64 fileSample) const { return clipStart + (fileSample - fileOffset); }
        juce::int64 toFile (juce::int64 timelineSample) const { return fileOffset + (timelineSample - clipStart); }
    };
    const std::vector<Piece>& getPieces() const { return pieces; }
    struct NoteRef
    {
        juce::String clipId;
        juce::int64 start = 0;
        bool operator< (const NoteRef& o) const { return clipId != o.clipId ? clipId < o.clipId : start < o.start; }
        bool operator== (const NoteRef&) const = default;
    };
    std::set<NoteRef> selection;

    // Commands (toolbar, keys, tests). Each is one undo step.
    void tuneSelected();
    void resetSelected();
    void moveSelected (int steps);
    void moveSelectedCents (double cents);
    void joinSelected();
    void splitAt (const NoteRef&, juce::int64 timelineSample);
    void correctFully (const NoteRef&);
    void setVoiceRange (pitch::VoiceRange);
    void setParamOnSelection (pitch::Param, double value);
    void selectAll();

    double toolbarCorrect = pitch::tuneSelectedCorrect, toolbarDrift = pitch::tuneSelectedDrift;
    bool keepInKey = true, splitTool = false;

private:
    class Canvas;
    class Inspector;
    void timerCallback() override;
    void gather();
    /** Applies new edits to several clips as one undo step. */
    void apply (const std::map<juce::String, pitch::PitchEdits>&, const juce::String& what);
    /** Selected notes grouped by clip: clip id -> indices into that piece's notes. */
    std::map<juce::String, std::vector<int>> selectedByClip() const;
    const Piece* pieceFor (const juce::String& clipId) const;
    void updateToolbar();
    patterns::SongKey key() const;

    TimelineState& state;
    pitch::PitchAnalyses& analyses;
    juce::String trackId, takeId, clipId;
    std::vector<Piece> pieces;
    bool waiting = false;

    ChipButton selectTool { "Select" }, splitToolButton { "Split" }, keyLabel { "Key" }, keepButton { "Keep in key" },
               tuneButton { "Tune selected" }, resetButton { "Reset" }, showButton { "Show: Comp" };
    juce::ComboBox rangeBox;
    juce::Slider correctSlider, driftSlider;
    juce::Label correctLabel { {}, "Correct" }, driftLabel { {}, "Drift" };
    std::unique_ptr<Canvas> canvas;
    std::unique_ptr<Inspector> inspector;
    friend class Canvas;
    friend class Inspector;
};
} // namespace campus
