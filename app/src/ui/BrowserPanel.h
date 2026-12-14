// LKA Campus sound browser, Phase 1 (Spec 9 layout; the full browser is Spec 20). AGPLv3.
//
// Lists the starter kit, this song's patterns and audio, and the built-in plug-ins. Drag a
// pattern or audio onto the timeline, or click it to make it the clip the Draw and Paint tools
// lay down. Drag a starter kit sound onto a step grid row to change its sound, or below the
// rows to add a row with it (Spec 6).
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"
#include <set>

namespace campus
{
class BrowserPanel final : public juce::Component
{
public:
    explicit BrowserPanel (TimelineState&);
    void refresh() { rebuild(); repaint(); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    std::function<void()> onImportAudio;
    /** Documents/Loud Kid Audio/Campus/Captures: what Capture keeps while stopped (Spec 19). */
    static juce::File capturesFolder();

private:
    struct Item
    {
        enum Kind { heading, pattern, audio, plugin, note, action, kitGroup, kitSound, capture } kind;
        juce::String text, detail, id, trackId;
        juce::Colour colour;
    };
    void rebuild();
    int itemAt (int y) const;
    static constexpr int itemHeight = 24, headingHeight = 26, top = 46;

    TimelineState& state;
    std::vector<Item> items;
    int hover = -1, scroll = 0;
    std::set<juce::String> openGroups;
    int contentHeight() const;
    bool dragStarted = false;
};
} // namespace campus
