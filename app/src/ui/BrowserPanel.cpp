// LKA Campus sound browser (Phase 1). AGPLv3.
#include "BrowserPanel.h"
#include "PluginHost.h"
#include "StarterKit.h"
#include <SongFolder.h>

namespace campus
{
BrowserPanel::BrowserPanel (TimelineState& s) : state (s)
{
    getProperties().set ("help", "Sound browser: drag a starter kit sound onto a step grid row, or a pattern or audio onto the timeline. F8 folds it.");
    openGroups = { "Kicks", "Snares", "808s" };
    rebuild();
}

juce::File BrowserPanel::capturesFolder()
{
    return SongFolder::defaultSongsDirectory().getSiblingFile ("Captures");
}

void BrowserPanel::rebuild()
{
    items.clear();
    auto song = state.getDocument().getSong();
    items.push_back ({ Item::heading, "Starter kit", "", {}, {}, {} });
    const auto sounds = kit::sounds();
    if (sounds.empty())
        items.push_back ({ Item::note, "Kit folder not found", "", {}, {}, {} });
    juce::String group;
    for (auto& snd : sounds)
    {
        if (snd.group != group)
        {
            group = snd.group;
            int n = 0;
            for (auto& o : sounds) if (o.group == group) ++n;
            items.push_back ({ Item::kitGroup, group, juce::String (n), group, {}, {} });
        }
        if (openGroups.count (group) > 0)
            items.push_back ({ Item::kitSound, snd.label.fromFirstOccurrenceOf (" ", false, false), snd.chromatic ? "note" : "",
                               snd.file, {}, snd.chromatic ? Pal::violet() : Pal::yellow() });
    }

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

    // Spec 19: what Capture kept while stopped, newest first (the full browser is Spec 20).
    items.push_back ({ Item::heading, "Captures", "", {}, {}, {} });
    auto captures = capturesFolder().findChildFiles (juce::File::findFiles, false, "*.wav");
    std::sort (captures.begin(), captures.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() > b.getLastModificationTime(); });
    if (captures.isEmpty())
        items.push_back ({ Item::note, "Ctrl+Shift+C while stopped", "", {}, {}, {} });
    for (int i = 0; i < juce::jmin (12, captures.size()); ++i)
    {
        const auto& f = captures.getReference (i);
        items.push_back ({ Item::capture, f.getFileNameWithoutExtension(), f.getLastModificationTime().formatted ("%H:%M"),
                           f.getFullPathName(), {}, Pal::pink() });
    }

    items.push_back ({ Item::heading, "Plug-ins", "", {}, {}, {} });
    for (auto* name : { "VStrip", "Assembly", "Honor Roll", "Talent Show" })
        items.push_back ({ Item::plugin, name, "LKA", {}, {}, {} });
    // VST3s (Spec 11) load from an insert or instrument slot; the full browser with tags is Phase 2.
    if (auto* host = plugins::PluginHost::instance())
    {
        const auto& cat = host->getCatalog();
        for (auto& d : cat.instruments()) items.push_back ({ Item::plugin, d.name, "VST3i", {}, {}, {} });
        for (auto& d : cat.effects())     items.push_back ({ Item::plugin, d.name, "VST3", {}, {}, {} });
        if (cat.getPlugins().empty())
            items.push_back ({ Item::note, host->isScanning() ? "Scanning for VST3 plug-ins..." : "No VST3s found (Options > Plug-ins)", "", {}, {}, {} });
    }
    items.push_back ({ Item::note, "Add a plug-in from a mixer slot", "", {}, {}, {} });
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

    g.saveState();
    g.reduceClipRegion (0, top - 4, getWidth(), getHeight() - top + 4);
    int y = top - scroll;
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& it = items[i];
        const int h = it.kind == Item::heading ? headingHeight : itemHeight;
        if (y + h < top - 4 || y > getHeight()) { y += h; continue; }
        auto r = juce::Rectangle<int> (6, y, getWidth() - 12, h);
        if (it.kind == Item::heading)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f, true));
            g.drawText (it.text, r.withTrimmedLeft (4).withTrimmedTop (8), juce::Justification::centredLeft);
        }
        else
        {
            const bool interactive = it.kind == Item::pattern || it.kind == Item::audio || it.kind == Item::action
                                  || it.kind == Item::kitGroup || it.kind == Item::kitSound || it.kind == Item::capture;
            bool current = false;
            for (auto& [track, src] : state.currentSource)
                if (src == it.id && it.id.isNotEmpty()) current = true;
            if ((interactive && (int) i == hover) || current)
            {
                g.setColour (Pal::raised());
                g.fillRoundedRectangle (r.toFloat(), 6.0f);
            }
            auto text = r.reduced (8, 0);
            if (it.kind == Item::kitGroup)
            {
                juce::Path tri;
                const auto c = text.removeFromLeft (10).toFloat().withSizeKeepingCentre (8, 8);
                if (openGroups.count (it.id) > 0) tri.addTriangle (c.getX(), c.getY() + 1, c.getRight(), c.getY() + 1, c.getCentreX(), c.getBottom() - 1);
                else tri.addTriangle (c.getX() + 1, c.getY(), c.getX() + 1, c.getBottom(), c.getRight() - 1, c.getCentreY());
                g.setColour (Pal::muted());
                g.fillPath (tri);
                text.removeFromLeft (4);
            }
            if (it.kind == Item::kitSound)
            {
                text.removeFromLeft (12);
                g.setColour (it.colour);
                g.fillEllipse (text.removeFromLeft (6).withSizeKeepingCentre (6, 6).toFloat());
                text.removeFromLeft (6);
            }
            if (it.kind == Item::pattern || it.kind == Item::audio || it.kind == Item::capture)
            {
                g.setColour (it.colour);
                g.fillRoundedRectangle (text.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat(), 2.0f);
                text.removeFromLeft (6);
            }
            g.setFont (lkc::Fonts::body (12.0f, it.kind == Item::action || it.kind == Item::kitGroup));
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
    g.restoreState();
}

int BrowserPanel::contentHeight() const
{
    int h = 0;
    for (auto& it : items) h += it.kind == Item::heading ? headingHeight : itemHeight;
    return h;
}

void BrowserPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    scroll = juce::jlimit (0, juce::jmax (0, contentHeight() - (getHeight() - top) + 10), scroll - juce::roundToInt (w.deltaY * 120.0f));
    repaint();
}

int BrowserPanel::itemAt (int py) const
{
    if (py < top - 4) return -1;
    int y = top - scroll;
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
    if (it.kind == Item::kitGroup)
    {
        if (openGroups.count (it.id) > 0) openGroups.erase (it.id); else openGroups.insert (it.id);
        refresh();
        return;
    }
    if (it.kind == Item::capture)
    {
        state.transientMessage = "Drag " + it.text + " onto the timeline: it is copied into the song like an import.";
        state.changed();
        return;
    }
    if (it.kind == Item::kitSound)
    {
        state.transientMessage = "Drag " + it.id + " onto a step grid row to give that row this sound, or below the rows to add a row.";
        state.changed();
        return;
    }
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
    if (it.kind != Item::pattern && it.kind != Item::audio && it.kind != Item::kitSound && it.kind != Item::capture) return;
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
        dnd->startDragging ((it.kind == Item::kitSound ? "kit:" : it.kind == Item::capture ? "file:" : "source:") + it.id, this, juce::ScaledImage (img));
    }
}
} // namespace campus
