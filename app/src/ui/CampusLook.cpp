// LKA Campus look. AGPLv3.
#include "CampusLook.h"
#include "Tools.h"

const char* lkc::productSettingsName() { return "Campus"; }

namespace campus
{
CampusLook::CampusLook()
{
    laf.setColour (juce::ScrollBar::thumbColourId, Pal::track());
    laf.setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::raised());
    laf.setColour (juce::PopupMenu::highlightedTextColourId, Pal::yellow());
    laf.setColour (juce::ResizableWindow::backgroundColourId, Pal::surface());
    laf.setColour (juce::DocumentWindow::backgroundColourId, Pal::bg());
    laf.setDefaultSansSerifTypeface (lkc::Fonts::body (14.0f).getTypefacePtr());
}

juce::Colour colourFromHex (const juce::String& hex)
{
    auto s = hex.trim().trimCharactersAtStart ("#");
    if (s.length() != 6 || ! s.containsOnly ("0123456789abcdefABCDEF")) return Pal::muted();
    return juce::Colour ((juce::uint32) (0xff000000u | (juce::uint32) s.getHexValue32()));
}

void drawLogoTile (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float s = r.getWidth() / 56.0f;
    auto at = [&] (float x, float y) { return juce::Point<float> (r.getX() + x * s, r.getY() + y * s); };
    g.setColour (lkc::T().logoTile);
    g.fillRoundedRectangle (r.reduced (s), 16.0f * s);
    juce::PathStrokeType stroke (5.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path l;
    l.startNewSubPath (at (18, 16)); l.lineTo (at (18, 40)); l.lineTo (at (30, 40));
    g.setColour (lkc::T().logoLetter);
    g.strokePath (l, stroke);
    juce::Path chev;
    chev.startNewSubPath (at (34, 16)); chev.lineTo (at (40, 28)); chev.lineTo (at (34, 40));
    g.setColour (lkc::T().logoChevron);
    g.strokePath (chev, stroke);
}

namespace Icons
{
juce::Path play()   { juce::Path p; p.addTriangle (4, 2.5f, 4, 13.5f, 13, 8); return p; }
juce::Path stop()   { juce::Path p; p.addRoundedRectangle (3, 3, 10, 10, 1.5f); return p; }
juce::Path record() { juce::Path p; p.addEllipse (3, 3, 10, 10); return p; }
juce::Path loop()
{
    juce::Path p, s;
    p.startNewSubPath (3, 9); p.lineTo (3, 7); p.quadraticTo (3, 4, 6, 4); p.lineTo (13, 4);
    p.startNewSubPath (11, 2); p.lineTo (13, 4); p.lineTo (11, 6);
    p.startNewSubPath (13, 7); p.lineTo (13, 9); p.quadraticTo (13, 12, 10, 12); p.lineTo (3, 12);
    p.startNewSubPath (5, 14); p.lineTo (3, 12); p.lineTo (5, 10);
    juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (s, p);
    return s;
}
juce::Path tool (int index)
{
    juce::Path p, s;
    switch (index)
    {
        case 0: // draw: pencil
            p.startNewSubPath (3, 13); p.lineTo (4, 10); p.lineTo (11, 3); p.lineTo (13, 5); p.lineTo (6, 12); p.closeSubPath(); break;
        case 1: // paint: brush
            p.addRoundedRectangle (3, 2, 10, 5, 1.5f); p.startNewSubPath (8, 7); p.lineTo (8, 14); break;
        case 2: // slice: knife line
            p.startNewSubPath (8, 1.5f); p.lineTo (8, 14.5f); p.startNewSubPath (5, 4); p.lineTo (8, 1.5f); p.lineTo (11, 4); break;
        case 3: // slip: arrows inside a box
            p.addRoundedRectangle (2, 4, 12, 8, 1.5f); p.startNewSubPath (5, 8); p.lineTo (11, 8);
            p.startNewSubPath (6.5f, 6.5f); p.lineTo (5, 8); p.lineTo (6.5f, 9.5f);
            p.startNewSubPath (9.5f, 6.5f); p.lineTo (11, 8); p.lineTo (9.5f, 9.5f); break;
        case 4: // mute: speaker with a cross
            p.startNewSubPath (2, 6); p.lineTo (5, 6); p.lineTo (8, 3); p.lineTo (8, 13); p.lineTo (5, 10); p.lineTo (2, 10); p.closeSubPath();
            p.startNewSubPath (10, 6); p.lineTo (14, 10); p.startNewSubPath (14, 6); p.lineTo (10, 10); break;
        case 5: // delete: cross
            p.startNewSubPath (3.5f, 3.5f); p.lineTo (12.5f, 12.5f); p.startNewSubPath (12.5f, 3.5f); p.lineTo (3.5f, 12.5f); break;
        case 6: // select: dashed box with arrow
            p.addRectangle (2, 2, 9, 9); p.startNewSubPath (9, 9); p.lineTo (14, 14); break;
        case 7: // playback: speaker
            p.startNewSubPath (2, 6); p.lineTo (5, 6); p.lineTo (8, 3); p.lineTo (8, 13); p.lineTo (5, 10); p.lineTo (2, 10); p.closeSubPath();
            p.startNewSubPath (10.5f, 5.5f); p.quadraticTo (12.5f, 8, 10.5f, 10.5f); break;
        default: // smart: I-beam over a hand
            p.startNewSubPath (8, 2); p.lineTo (8, 8); p.startNewSubPath (6, 2); p.lineTo (10, 2);
            p.startNewSubPath (6, 8); p.lineTo (10, 8); p.addRoundedRectangle (4, 10, 8, 4, 2); break;
    }
    juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (s, p);
    return s;
}
} // namespace Icons

ChipButton::ChipButton (const juce::String& label, juce::Colour on) : juce::Button (label), onColour (on) {}

int ChipButton::idealWidth() const
{
    int w = 18;
    if (! icon.isEmpty()) w += 18;
    if (getButtonText().isNotEmpty())
        w += juce::GlyphArrangement::getStringWidthInt (lkc::Fonts::body (13.0f, true), getButtonText()) + 2;
    if (small.isNotEmpty())
        w += juce::GlyphArrangement::getStringWidthInt (lkc::Fonts::body (10.0f), small) + 6;
    return w;
}

void ChipButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    const auto fill = on && filled ? onColour : Pal::raised();
    g.setColour (down ? fill.brighter (0.1f) : highlighted ? fill.brighter (0.05f) : fill);
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (on ? onColour : Pal::outline());
    g.drawRoundedRectangle (r, 7.0f, 1.0f);

    const auto ink = on && filled ? Pal::ink() : (on ? onColour : Pal::text());
    auto content = getLocalBounds().reduced (9, 0);
    const bool iconOnly = getButtonText().isEmpty() && small.isEmpty();
    if (! icon.isEmpty())
    {
        auto ir = iconOnly ? getLocalBounds().toFloat().withSizeKeepingCentre (16, 16)
                           : content.removeFromLeft (16).toFloat().withSizeKeepingCentre (16, 16);
        if (! iconOnly) content.removeFromLeft (4);
        g.setColour (ink);
        g.fillPath (icon, icon.getTransformToScaleToFit (ir.reduced (1), true));
    }
    if (getButtonText().isNotEmpty())
    {
        g.setColour (ink);
        g.setFont (lkc::Fonts::body (13.0f, true));
        const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), getButtonText()) + 2;
        g.drawText (getButtonText(), content.removeFromLeft (small.isEmpty() ? content.getWidth() : tw),
                    juce::Justification::centredLeft);
    }
    if (small.isNotEmpty())
    {
        content.removeFromLeft (4);
        g.setColour (on && filled ? Pal::ink() : Pal::muted());
        g.setFont (lkc::Fonts::body (10.0f));
        g.drawText (small, content, juce::Justification::centredLeft);
    }
}
} // namespace campus
