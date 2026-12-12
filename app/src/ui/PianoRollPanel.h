// LKA Campus basic piano roll (Spec 13), docked in the bottom panel. AGPLv3.
//
// Edits the notes of one note row in one pattern: the same notes the step grid shows. Draw is
// the default tool and the timeline's FL letters pick the others (Spec 9 / T4). Keep in key is
// on by default: notes drawn or moved onto out-of-key rows go up to the next in-key note, and
// Up / Down move by scale steps.
#pragma once
#include "CampusLook.h"
#include "PatternUi.h"
#include <set>

namespace campus
{
class PianoRollPanel final : public juce::Component
{
public:
    explicit PianoRollPanel (PatternUi&);
    ~PianoRollPanel() override;
    void refresh();
    void playheadMoved();
    /** Fits the view to the pattern and centres the row's notes (when the panel opens on a row). */
    void frameNotes();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onToggleMaximise;

    static constexpr int toolbarHeight = 40, inspectorWidth = 190;

private:
    class Canvas;
    class Inspector;
    void showSnapMenu();
    void showLengthMenu();
    void showRowMenu();
    void selectionEdited (std::vector<int> newIndices);

    PatternUi& ui;
    juce::OwnedArray<ChipButton> toolButtons;
    ChipButton snapButton { "Snap 1/16" }, lengthButton { "New note 1/4" }, keyLabel { "Key" }, keepButton { "Keep in key" },
               octUp { "Oct up" }, octDown { "Oct down" }, rowButton { "Row" }, hearButton { "Hear notes" };
    std::unique_ptr<Canvas> canvas;
    std::unique_ptr<Inspector> inspector;
    juce::String framedFor;   // pattern + row the view was last framed for
    friend class Canvas;
    friend class Inspector;
    std::set<int> selection;  // note indices in the pattern
};
} // namespace campus
