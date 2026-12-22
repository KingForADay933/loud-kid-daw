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
    collapseButton.setWantsKeyboardFocus (false);
    collapseButton.getProperties().set ("help", "Collapse shrinks this panel to its tabs so the playlist gets the window; Expand or any tab opens it again. Shift+F11");
    collapseButton.setTooltip ("Collapse this panel to its tabs, or open it again (Shift+F11)");
    collapseButton.onClick = [this] { setCollapsed (! collapsed); };
    addAndMakeVisible (collapseButton);
    getProperties().set ("help", "Drag the top edge to make the panel taller or shorter, or all the way down to collapse it. Double-click the tabs to maximise.");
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
    const bool expanding = collapsed;
    if (collapsed)
    {
        collapsed = false;
        openedFromStrip = true;
        updateButtons();
    }
    for (int i = 0; i < (int) tabs.size(); ++i)
        tabs[(size_t) i].content->setVisible (i == current);
    resized();
    repaint();
    if (onTabChanged) onTabChanged (current);
    if (expanding && onLayoutChanged) onLayoutChanged();
}

juce::Component* BottomPanel::getCurrentContent() const
{
    return tabs.empty() ? nullptr : tabs[(size_t) current].content;
}

void BottomPanel::setMaximised (bool m)
{
    if (m && collapsed) showTab (current);
    maximised = m;
    updateButtons();
    if (onLayoutChanged) onLayoutChanged();
    resized();
    repaint();
}

void BottomPanel::updateButtons()
{
    maxButton.setButtonText (maximised ? "Restore" : "Maximise");
    maxButton.setToggleState (maximised, juce::dontSendNotification);
    collapseButton.setButtonText (collapsed ? "Expand" : "Collapse");
}

void BottomPanel::setCollapsed (bool c)
{
    if (c == collapsed || tabs.empty()) return;
    if (c)
    {
        collapsed = true;
        maximised = false;
        updateButtons();
        if (onLayoutChanged) onLayoutChanged();
        if (onTabChanged) onTabChanged (current);
        getCurrentContent()->setVisible (false);   // last: the window has taken the keyboard by now
        resized();
        repaint();
    }
    else
        showTab (current);
    openedFromStrip = false;
}

void BottomPanel::shrinkToDefault (int available)
{
    setPanelHeight (juce::jmin (height, defaultHeight, available * 45 / 100));
    if (openedFromStrip) setCollapsed (true);
    else setMaximised (false);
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
        const bool on = i == current && ! collapsed;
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
    collapseButton.setBounds (strip.removeFromRight (collapseButton.idealWidth() + 6).withTrimmedRight (6).withSizeKeepingCentre (collapseButton.idealWidth(), 22));
    if (auto* c = getCurrentContent(); c != nullptr && ! collapsed) c->setBounds (r);
}

void BottomPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (! maximised && e.y < dragZone ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void BottomPanel::mouseDown (const juce::MouseEvent& e)
{
    resizing = ! maximised && e.y < dragZone;
    dragStartHeight = collapsed ? tabHeight : height;
    if (resizing) return;
    for (int i = 0; i < (int) tabs.size(); ++i)
        if (tabs[(size_t) i].area.contains (e.getPosition())) showTab (i);
}

void BottomPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (! resizing) return;
    const int maxH = getParentComponent() != nullptr ? getParentComponent()->getHeight() - 200 : 900;
    const int wanted = dragStartHeight - e.getDistanceFromDragStartY();
    // Dragged well under the smallest height, it collapses to the strip; dragged back up, it opens.
    if (wanted < minHeight / 2) { setCollapsed (true); return; }
    height = juce::jlimit (minHeight, juce::jmax (minHeight, maxH), wanted);
    if (collapsed) setCollapsed (false);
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
    if (! maximised && pos.y < dragZone) return collapsed ? "Drag up to open the panel" : "Drag to make the panel taller or shorter, or down to collapse it";
    for (auto& t : tabs)
        if (t.area.contains (pos)) return t.tip + ". Double-click to maximise";
    return {};
}
} // namespace campus
