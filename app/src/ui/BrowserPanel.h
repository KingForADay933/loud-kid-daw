// LKA Campus sound browser, Phase 1 (Spec 9 layout; the full browser is Spec 20). AGPLv3.
//
// Lists this song's patterns and audio, and the built-in plug-ins. Drag an item onto the
// timeline, or click it to make it the clip the Draw and Paint tools lay down. The starter
// kit arrives with the step grid.
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"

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

    std::function<void()> onImportAudio;

private:
    struct Item
    {
        enum Kind { heading, pattern, audio, plugin, note, action } kind;
        juce::String text, detail, id, trackId;
        juce::Colour colour;
    };
    void rebuild();
    int itemAt (int y) const;
    static constexpr int itemHeight = 24, headingHeight = 26, top = 46;

    TimelineState& state;
    std::vector<Item> items;
    int hover = -1;
    bool dragStarted = false;
};
} // namespace campus
