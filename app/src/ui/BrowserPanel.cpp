// LKA Campus sound browser (Phase 1). AGPLv3.
#include "BrowserPanel.h"

namespace campus
{
BrowserPanel::BrowserPanel (TimelineState& s) : state (s)
{
    getProperties().set ("help", "Sound browser: drag a pattern or sound onto the timeline, or click it so Draw (P) and Paint (B) lay it down. F8 folds it.");
    rebuild();
}

void BrowserPanel::rebuild()
{
    items.clear();
    auto song = state.getDocument().getSong();
    items.push_back ({ Item::heading, "Starter kit", "", {}, {}, {} });
    items.push_back ({ Item::note, "Arrives with the step grid", "", {}, {}, {} });

    items.push_back ({ Item::heading, "This song", "", {}, {}, {} });
    for (auto& p : song.getPatterns())
    {
        auto t = song.findTrack (p.getTrackId());
        const auto bars = p.getLengthTicks() / juce::jmax<juce::int64> (1, song.getTempoMap().ticksPerBar());
        items.push_back ({ Item::pattern, p.getName(), juce::String (bars) + (bars == 1 ? " bar" : " bars"), p.getId(),
                           p.getTrackId(), colourFromHex (t.getColour()) });
    }
    for (auto& a : song.getAudioFiles())
        items.push_back ({ Item::audio, juce::File::createFileWithoutCheckingPath (a.getFile()).getFileNameWithoutExtension(),
                           formatTime (a.getLength(), song.getSampleRate()), a.getId(), {}, Pal::muted() });
    items.push_back ({ Item::action, "Import audio...", "", {}, {}, {} });

    items.push_back ({ Item::heading, "Plug-ins", "", {}, {}, {} });
    for (auto* name : { "VStrip", "Assembly", "Honor Roll", "Talent Show" })
        items.push_back ({ Item::plugin, name, "LKA", {}, {}, {} });
    items.push_back ({ Item::note, "VST3 scan comes with the mixer", "", {}, {}, {} });
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (getWidth() - 1, 0, 1, getHeight());

    auto search = juce::Rectangle<int> (10, 10, getWidth() - 20, 28);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (search.toFloat(), 7.0f);
    g.setColour (Pal::outline());
    g.drawRoundedRectangle (search.toFloat().reduced (0.5f), 7.0f, 1.0f);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (12.0f));
    g.drawText ("Search sounds (Phase 2)", search.reduced (9, 0), juce::Justification::centredLeft);

    int y = top;
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& it = items[i];
        const int h = it.kind == Item::heading ? headingHeight : itemHeight;
        auto r = juce::Rectangle<int> (6, y, getWidth() - 12, h);
        if (it.kind == Item::heading)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f, true));
            g.drawText (it.text, r.withTrimmedLeft (4).withTrimmedTop (8), juce::Justification::centredLeft);
        }
        else
        {
            const bool interactive = it.kind == Item::pattern || it.kind == Item::audio || it.kind == Item::action;
            bool current = false;
            for (auto& [track, src] : state.currentSource)
                if (src == it.id && it.id.isNotEmpty()) current = true;
            if ((interactive && (int) i == hover) || current)
            {
                g.setColour (Pal::raised());
                g.fillRoundedRectangle (r.toFloat(), 6.0f);
            }
            auto text = r.reduced (8, 0);
            if (it.kind == Item::pattern || it.kind == Item::audio)
            {
                g.setColour (it.colour);
                g.fillRoundedRectangle (text.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat(), 2.0f);
                text.removeFromLeft (6);
            }
            g.setFont (lkc::Fonts::body (12.0f, it.kind == Item::action));
            g.setColour (it.kind == Item::note ? Pal::muted() : it.kind == Item::action ? Pal::yellow() : Pal::text());
            g.drawText (it.text, text, juce::Justification::centredLeft, true);
            if (it.detail.isNotEmpty())
            {
                g.setColour (Pal::muted());
                g.setFont (lkc::Fonts::body (10.0f));
                g.drawText (it.detail, text, juce::Justification::centredRight);
            }
        }
        y += h;
    }
}

int BrowserPanel::itemAt (int py) const
{
    int y = top;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int h = items[i].kind == Item::heading ? headingHeight : itemHeight;
        if (py >= y && py < y + h) return (int) i;
        y += h;
    }
    return -1;
}

void BrowserPanel::mouseMove (const juce::MouseEvent& e)
{
    const int i = itemAt (e.y);
    if (i != hover) { hover = i; repaint(); }
}

void BrowserPanel::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

void BrowserPanel::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    const int i = itemAt (e.y);
    if (i < 0) return;
    auto& it = items[(size_t) i];
    if (it.kind == Item::action) { if (onImportAudio) onImportAudio(); return; }
    if (it.kind == Item::pattern)
    {
        state.noteSourceUsed (it.trackId, it.id);
        state.transientMessage = "Draw (P) now places " + it.text + " on its track.";
    }
    else if (it.kind == Item::audio)
    {
        state.lastAudioSource = it.id;
        for (auto& [track, src] : state.currentSource)
            if (src.startsWith (IdPrefix::audioFile)) src = it.id;
        state.transientMessage = "Draw (P) now places " + it.text + " on audio tracks.";
    }
    state.changed();
}

void BrowserPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5) return;
    const int i = itemAt (e.getMouseDownY());
    if (i < 0) return;
    auto& it = items[(size_t) i];
    if (it.kind != Item::pattern && it.kind != Item::audio) return;
    if (auto* dnd = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragStarted = true;
        juce::Image img (juce::Image::ARGB, 120, 22, true);
        {
            juce::Graphics g (img);
            g.setColour (it.colour);
            g.fillRoundedRectangle (0, 0, 120, 22, 5);
            g.setColour (Pal::ink());
            g.setFont (lkc::Fonts::body (11.0f, true));
            g.drawText (it.text, 6, 0, 110, 22, juce::Justification::centredLeft, true);
        }
        dnd->startDragging ("source:" + it.id, this, juce::ScaledImage (img));
    }
}
} // namespace campus
