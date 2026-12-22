// LKA Campus bottom panel: tabs under the timeline with Collapse and Maximise (Specs 6, 13). AGPLv3.
//
// The step grid and the piano roll open here, docked under the arrangement (owner, 11 Dec 2026).
// Maximise gives the panel the whole window below the transport bar; Restore puts it back. The
// height is dragged from the top edge. Each tab's content is an ordinary component, so it can
// move into its own window later (undocking) without changes.
#pragma once
#include "CampusLook.h"

namespace campus
{
class BottomPanel final : public juce::Component, public juce::TooltipClient
{
public:
    BottomPanel();

    /** Adds a tab; the panel shows the component when its tab is picked. */
    void addTab (const juce::String& name, juce::Component& content, const juce::String& help);
    void showTab (int index);
    int getCurrentTab() const { return current; }
    juce::Component* getCurrentContent() const;

    bool isMaximised() const { return maximised; }
    void setMaximised (bool);
    /** Down to just the tab strip, so the timeline has the window. Picking a tab, dragging the
        strip up or the button opens it again. */
    bool isCollapsed() const { return collapsed; }
    void setCollapsed (bool);
    int getPanelHeight() const { return height; }
    void setPanelHeight (int h) { height = juce::jmax (minHeight, h); }

    /** A tab was toggled off: back to the strip if the tab was opened from there, else to the
        small default height, never taller than it was, and
        low enough in `available` (timeline plus panel) that the timeline is the bigger part. */
    void shrinkToDefault (int available);

    /** Maximise, Restore or a height drag: the window lays itself out again. */
    std::function<void()> onLayoutChanged;
    /** A tab was picked (by its button or by code). */
    std::function<void (int)> onTabChanged;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    /** A tab's name and key ("Step grid (F6)"), or the resize edge. */
    juce::String getTooltip() override;

    static constexpr int tabHeight = 30, dragZone = 5, minHeight = 180, defaultHeight = 400;

private:
    struct Tab { juce::String name; juce::Component* content; juce::Rectangle<int> area; juce::String tip; };
    std::vector<Tab> tabs;
    int current = 0, height = defaultHeight, dragStartHeight = 0;
    void updateButtons();
    bool maximised = false, resizing = false, collapsed = false;
    bool openedFromStrip = false;   // a tab was picked while collapsed: toggling it off collapses again
    ChipButton collapseButton { "Collapse" };
    ChipButton maxButton { "Maximise" };
};
} // namespace campus
