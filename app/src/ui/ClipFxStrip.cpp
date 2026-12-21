// LKA Campus: the clip FX strip. AGPLv3.
#include "ClipFxStrip.h"
#include "BuiltinInserts.h"
#include "MixerLogic.h"

namespace campus
{
namespace
{
juce::Font font (float size, bool bold = false) { return lkc::Fonts::body (size, bold); }
constexpr int top = 34;
}

ClipFxStrip::ClipFxStrip (MixerPanel& m, const juce::String& id) : mixer (m), ownerId (id)
{
    setSize (width, top + clipFxSlots * rowHeight + 70);
    startTimerHz (8);
}

ClipFxStrip::~ClipFxStrip()
{
    auto o = owner();
    auto& doc = mixer.doc();
    if (o.hasType (NodeType::FxRange) && insertsOf (o).empty())
    {
        // Made by "Clip FX on ..." a moment ago and left empty: undo it, so nothing is left behind.
        if (doc.getUndoManager().getUndoDescription() == "Clip FX range") doc.undoLast();
        else SongEditor (doc).removeFxRange (ownerId);
    }
}

void ClipFxStrip::show (MixerPanel& m, const juce::String& ownerId, juce::Rectangle<int> screenArea)
{
    auto strip = std::make_unique<ClipFxStrip> (m, ownerId);
    juce::CallOutBox::launchAsynchronously (std::move (strip), screenArea, nullptr);
}

juce::ValueTree ClipFxStrip::owner() const { return mixer.doc().getSong().findById (ownerId); }

juce::Rectangle<int> ClipFxStrip::slotArea (int slot) const
{
    return { 10, top + slot * rowHeight, getWidth() - 20, rowHeight - 4 };
}

juce::Rectangle<int> ClipFxStrip::tailArea() const
{
    return { 10, top + clipFxSlots * rowHeight + 6, getWidth() - 20, 22 };
}

juce::Rectangle<int> ClipFxStrip::removeArea() const
{
    return { 10, tailArea().getBottom() + 8, getWidth() - 20, 22 };
}

void ClipFxStrip::timerCallback()
{
    // Repaint when the owner's chain changes (a slot filled from the menu, undo...).
    auto o = owner();
    if (! o.isValid())
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        return;
    }
    const auto now = o.toXmlString();
    if (now != lastState) { lastState = now; repaint(); }
}

void ClipFxStrip::paint (juce::Graphics& g)
{
    auto o = owner();
    g.fillAll (Pal::surface());
    g.setColour (Pal::text());
    g.setFont (font (13.0f, true));
    g.drawText ("Clip FX", 10, 6, getWidth() - 20, 16, juce::Justification::centredLeft);
    g.setColour (Pal::muted());
    g.setFont (font (11.0f));
    g.drawText (mixer::insertOwnerName (mixer.doc().getSong(), ownerId), 10, 19, getWidth() - 20, 13, juce::Justification::centredLeft, true);
    if (! o.isValid()) return;

    for (int i = 0; i < clipFxSlots; ++i)
    {
        auto r = slotArea (i).toFloat();
        auto ins = insertInSlot (o, i);
        g.setColour (i == hoverSlot ? Pal::raised().brighter (0.1f) : Pal::raised());
        g.fillRoundedRectangle (r, 5.0f);
        if (ins.isValid())
        {
            g.setColour (ins.isBypassed() ? Pal::muted() : Pal::yellow());
            g.fillEllipse (r.getX() + 6.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
            juce::String status;
            const auto name = mixer.insertLabel (ins, &status);
            g.setColour (ins.isBypassed() ? Pal::muted() : Pal::text());
            g.setFont (font (12.0f, true));
            g.drawText (juce::String (i + 1) + "  " + name + (status.isNotEmpty() ? " (" + status + ")" : juce::String()),
                        r.withTrimmedLeft (20.0f).reduced (2.0f, 0.0f), juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour (Pal::muted());
            g.setFont (font (12.0f));
            g.drawText (juce::String (i + 1) + "  + add effect", r.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
        }
    }

    // Cut tail at clip end (off by default, Spec 17)
    const bool cut = (bool) o[P::cutTail];
    auto t = tailArea().toFloat();
    auto box = t.removeFromLeft (18.0f).withSizeKeepingCentre (14.0f, 14.0f);
    g.setColour (cut ? Pal::yellow() : Pal::outline());
    g.drawRoundedRectangle (box, 3.0f, 1.5f);
    if (cut) g.fillRoundedRectangle (box.reduced (3.0f), 2.0f);
    g.setColour (Pal::text());
    g.setFont (font (12.0f));
    g.drawText ("Cut tail at clip end", t.withTrimmedLeft (6.0f), juce::Justification::centredLeft);

    g.setColour (Pal::muted());
    g.setFont (font (11.0f));
    g.drawText (o.hasType (NodeType::FxRange) ? "Remove these clip FX (the range goes)" : "Remove all clip FX",
                removeArea(), juce::Justification::centredLeft);
}

void ClipFxStrip::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    for (int i = 0; i < clipFxSlots; ++i)
        if (slotArea (i).contains (e.getPosition())) h = i;
    if (h != hoverSlot) { hoverSlot = h; repaint(); }
}

juce::String ClipFxStrip::getTooltip()
{
    const auto pos = getMouseXYRelative();
    auto o = owner();
    if (! o.isValid()) return {};
    for (int i = 0; i < clipFxSlots; ++i)
        if (slotArea (i).contains (pos))
            return insertInSlot (o, i).isValid() ? "Click to open, the dot bypasses, right-click to change or remove"
                                                 : "Click to add an effect to this clip";
    if (tailArea().contains (pos)) return "Cut tail: stop reverbs and delays at the clip's end instead of letting them ring";
    if (removeArea().contains (pos)) return o.hasType (NodeType::FxRange) ? juce::String ("Take these effects off, and the range with them") : juce::String ("Take all the effects off this clip");
    return {};
}

void ClipFxStrip::mouseDown (const juce::MouseEvent& e)
{
    auto o = owner();
    if (! o.isValid()) return;
    SongEditor ed (mixer.doc());
    for (int i = 0; i < clipFxSlots; ++i)
    {
        auto r = slotArea (i);
        if (! r.contains (e.getPosition())) continue;
        auto ins = insertInSlot (o, i);
        if (ins.isValid() && ! e.mods.isPopupMenu() && e.x < r.getX() + 18)
            ed.setInsertBypass (ownerId, i, ! ins.isBypassed());    // the dot: bypass
        else if (ins.isValid() && ! e.mods.isPopupMenu())
            mixer.openInsert (ownerId, i);
        else
            mixer.showInsertMenu (ownerId, i, this);
        repaint();
        return;
    }
    if (tailArea().contains (e.getPosition()))
    {
        ed.setCutTail (ownerId, ! (bool) o[P::cutTail]);
        repaint();
        return;
    }
    if (removeArea().contains (e.getPosition()))
    {
        if (o.hasType (NodeType::FxRange)) ed.removeFxRange (ownerId);
        else ed.removeClipFx (ownerId);
    }
}
} // namespace campus
