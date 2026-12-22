// LKA Campus bottom panel. AGPLv3.
#include "BottomPanel.h"

namespace campus
{
BottomPanel::BottomPanel()
{
    maxButton.setWantsKeyboardFocus (false);
    maxButton.getProperties().set ("help", "Maximise gives this panel the whole window below the transport bar; Restore puts it back. F11");
    maxButton.setTooltip ("Maximise this panel, or restore it (F11)");
    maxButton.onClick = [this] { setMaximised (! maximised); };
    addAndMakeVisible (maxButton);
    getProperties().set ("help", "Drag the top edge to make the panel taller or shorter. Double-click the tabs to maximise.");
}

void BottomPanel::addTab (const juce::String& name, juce::Component& content, const juce::String& help)
{
    // The tab's tip is the help text's opening, "Step grid (F6)", before the colon.
    tabs.push_back ({ name, &content, {}, help.containsChar (':') ? help.upToFirstOccurrenceOf (":", false, false) : name });
    content.getProperties().set ("help", help);
    addChildComponent (content);
    showTab (current);
}

void BottomPanel::showTab (int index)
{
    if (tabs.empty()) return;
    current = juce::jlimit (0, (int) tabs.size() - 1, index);
    for (int i = 0; i < (int) tabs.size(); ++i)
        tabs[(size_t) i].content->setVisible (i == current);
    resized();
    repaint();
    if (onTabChanged) onTabChanged (current);
}

juce::Component* BottomPanel::getCurrentContent() const
{
    return tabs.empty() ? nullptr : tabs[(size_t) current].content;
}

void BottomPanel::setMaximised (bool m)
{
    maximised = m;
    maxButton.setButtonText (m ? "Restore" : "Maximise");
    maxButton.setToggleState (m, juce::dontSendNotification);
    if (onLayoutChanged) onLayoutChanged();
    resized();
    repaint();
}

void BottomPanel::shrinkToDefault (int available)
{
    setPanelHeight (juce::jmin (height, defaultHeight, available * 45 / 100));
    setMaximised (false);
}

void BottomPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    auto strip = getLocalBounds().removeFromTop (tabHeight);
    g.setColour (Pal::surface());
    g.fillRect (strip);
    g.setColour (Pal::outline());
    g.fillRect (0, 0, getWidth(), 1);
    g.fillRect (0, tabHeight - 1, getWidth(), 1);
    // grip in the middle of the top edge
    g.setColour (Pal::track());
    g.fillRoundedRectangle ((float) getWidth() * 0.5f - 18.0f, 2.0f, 36.0f, 3.0f, 1.5f);

    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        auto& t = tabs[(size_t) i];
        const bool on = i == current;
        if (on)
        {
            g.setColour (Pal::bg());
            g.fillRect (t.area.withTrimmedTop (4));
            g.setColour (Pal::yellow());
            g.fillRect (t.area.getX() + 8, tabHeight - 3, t.area.getWidth() - 16, 2);
        }
        g.setColour (on ? Pal::text() : Pal::muted());
        g.setFont (lkc::Fonts::body (12.5f, true));
        g.drawText (t.name, t.area.withTrimmedTop (3), juce::Justification::centred);
    }
}

void BottomPanel::resized()
{
    auto r = getLocalBounds();
    auto strip = r.removeFromTop (tabHeight);
    int x = 10;
    for (auto& t : tabs)
    {
        const int w = juce::GlyphArrangement::getStringWidthInt (lkc::Fonts::body (12.5f, true), t.name) + 28;
        t.area = { x, 0, w, tabHeight };
        x += w + 2;
    }
    maxButton.setBounds (strip.removeFromRight (maxButton.idealWidth() + 10).withTrimmedRight (10).withSizeKeepingCentre (maxButton.idealWidth(), 22));
    if (auto* c = getCurrentContent()) c->setBounds (r);
}

void BottomPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (! maximised && e.y < dragZone ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void BottomPanel::mouseDown (const juce::MouseEvent& e)
{
    resizing = ! maximised && e.y < dragZone;
    dragStartHeight = height;
    if (resizing) return;
    for (int i = 0; i < (int) tabs.size(); ++i)
        if (tabs[(size_t) i].area.contains (e.getPosition())) showTab (i);
}

void BottomPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (! resizing) return;
    const int maxH = getParentComponent() != nullptr ? getParentComponent()->getHeight() - 200 : 900;
    height = juce::jlimit (minHeight, juce::jmax (minHeight, maxH), dragStartHeight - e.getDistanceFromDragStartY());
    if (onLayoutChanged) onLayoutChanged();
}

void BottomPanel::mouseUp (const juce::MouseEvent&) { resizing = false; }

void BottomPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y >= dragZone && e.y < tabHeight) setMaximised (! maximised);
}
juce::String BottomPanel::getTooltip()
{
    const auto pos = getMouseXYRelative();
    if (! maximised && pos.y < dragZone) return "Drag to make the panel taller or shorter";
    for (auto& t : tabs)
        if (t.area.contains (pos)) return t.tip + ". Double-click to maximise";
    return {};
}
} // namespace campus
