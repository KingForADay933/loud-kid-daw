// LKA Campus step grid (Spec 6), docked in the bottom panel. AGPLv3.
//
// Shows the selected Instrument track's current pattern on top and, with "Other tracks" on,
// every other Instrument track's current pattern under it, dimmed, so the whole beat is in one
// place. Left-click turns steps on, right-click off, dragging paints; the wheel sets velocity.
// Note rows show each step's note under the row; clicking it opens a scale-first picker.
#pragma once
#include "CampusLook.h"
#include "PatternUi.h"

namespace campus
{
/** A chip you drag sideways (or scroll) to set a number; double-click resets it. */
class DragValueChip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragValueChip (juce::String label, double minimum, double maximum, double resetTo);
    void setValue (double v) { value = v; repaint(); }
    std::function<void (double, bool /*final*/)> onChange;
    int idealWidth() const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::String label;
    double lo, hi, reset, value = 0, dragStart = 0;
};

class StepGridPanel final : public juce::Component, public juce::TooltipClient
{
public:
    explicit StepGridPanel (PatternUi&);
    void refresh();
    /** 60 Hz while playing: moves the step highlight. */
    void playheadMoved();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** Clone (Ctrl+D) and Double (Ctrl+Shift+D) on the selected track's pattern. */
    void clonePattern();
    void doublePattern();
    /** Alt + Down / Up (Spec 20): the selected row's next or previous sound-alike. */
    void swapRowSound (int dir);
    /** The note of the selected note row ("Preview at row note" in the browser), or -1. */
    int selectedRowNote() const;
    /** Puts the keyboard cursor on a row's name (screenshots; clicking a row name does this). */
    void selectRow (const juce::String& rowId);

    ~StepGridPanel() override;
    static constexpr int headerHeight = 40;

private:
    class Body;
    void showPatternMenu();
    void showLengthMenu();
    void showStepsMenu();
    void showRollMenu();
    void showChannelsMenu();
    juce::Rectangle<int> dragHandleArea() const;

    PatternUi& ui;
    ChipButton patternButton { "Beat 1" }, newButton { "+ New" }, cloneButton { "Clone" }, lengthButton { "1 bar" },
               doubleButton { "x2" }, stepsButton { "1/16" }, rollButton { "Roll: off" }, linkButton { "Link: off" }, othersButton { "Other tracks" },
               channelsButton { "Mixer channels" };
    DragValueChip swing { "Swing", 0.0, 100.0, 0.0 };
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    bool dragOutStarted = false;
};
} // namespace campus
