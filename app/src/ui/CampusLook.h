// LKA Campus: the Loud Kid look for the app window (Sunset tokens, LkaLook). AGPLv3.
#pragma once
#include <LoudKidCore/ui/LkaLook.h>

namespace campus
{
/** LoudKidCore's look (LkaLookAndFeel), with the app's menu and scrollbar colours. */
struct CampusLook
{
    CampusLook();
    lkc::LkaLookAndFeel laf;
};

/** Mockup tokens (Loud Kid Sunset): background, surface, raised, outline, track, text, muted,
    and the four accents. Read from the current LoudKidCore theme. */
struct Pal
{
    static juce::Colour bg()      { return lkc::T().background; }
    static juce::Colour surface() { return lkc::T().surface; }
    static juce::Colour raised()  { return lkc::T().raised; }
    static juce::Colour outline() { return lkc::T().outline; }
    static juce::Colour track()   { return lkc::T().track; }
    static juce::Colour text()    { return lkc::T().text; }
    static juce::Colour muted()   { return lkc::T().muted; }
    static juce::Colour yellow()  { return lkc::T().pedal[0]; }
    static juce::Colour pink()    { return lkc::T().pedal[1]; }
    static juce::Colour violet()  { return lkc::T().pedal[2]; }
    static juce::Colour tangerine() { return lkc::T().pedal[3]; }
    static juce::Colour ink()     { return lkc::T().onAccent; }
    static juce::Colour laneGrid() { return juce::Colour (0xff1f1f1f); }
};

/** "#FFD23F" -> colour; falls back to the muted grey. */
juce::Colour colourFromHex (const juce::String&);

/** The Loud Kid tile: yellow rounded square, black L, pink chevron (as in the mockups). */
void drawLogoTile (juce::Graphics&, juce::Rectangle<float> area);

/** Small icons for the transport and tools, drawn as paths. */
namespace Icons
{
    juce::Path play();
    juce::Path stop();
    juce::Path record();
    juce::Path loop();
    juce::Path tool (int toolIndex); // order of campus::allTools
}

/** A rounded button in the mockup's style: raised grey, yellow (or a given colour) when on. */
class ChipButton : public juce::Button
{
public:
    explicit ChipButton (const juce::String& label, juce::Colour onColour = Pal::yellow());
    void setIcon (juce::Path p) { icon = std::move (p); repaint(); }
    void setSmallText (const juce::String& s) { small = s; repaint(); }
    void setFilledWhenOn (bool f) { filled = f; repaint(); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    int idealWidth() const;

private:
    juce::Colour onColour;
    juce::Path icon;
    juce::String small;
    bool filled = true;
};
} // namespace campus
