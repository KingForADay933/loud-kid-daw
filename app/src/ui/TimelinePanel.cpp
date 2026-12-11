// LKA Campus timeline panel. AGPLv3.
#include "TimelinePanel.h"

namespace campus
{
namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }

juce::String trackSubtitle (const Track& t)
{
    switch (t.getType())
    {
        case TrackType::instrument: return "Talent Show";
        case TrackType::vocal:      return "Vocal, VStrip";
        case TrackType::audio:      return "Audio track";
        case TrackType::group:      return "Group";
        case TrackType::bus:
        case TrackType::master:     return {};
    }
    return {};
}
} // namespace

// ---- Toolbar -----------------------------------------------------------------------------------

TimelineToolbar::TimelineToolbar (TimelineState& s) : state (s)
{
    int i = 0;
    for (auto t : allTools)
    {
        auto* b = toolButtons.add (new ChipButton ({}));
        b->setIcon (Icons::tool (i++));
        b->setSmallText (juce::String::charToString ((juce::juce_wchar) keyFor (t)));
        b->setWantsKeyboardFocus (false);
        help (*b, helpFor (t) + " Tap the letter to switch; hold it to borrow the tool.");
        b->onClick = [this, t] { state.tools.setCurrent (t); state.changed(); };
        addAndMakeVisible (b);
    }
    help (snapSize, "Snap size. Auto follows zoom: bars when zoomed out, down to 1/16 when zoomed in.");
    help (pageButton, "Follow: Page. The view turns a page when the playhead reaches the edge.");
    help (smoothButton, "Follow: Smooth. The playhead stays in the middle and the song scrolls under it.");
    snapSize.setFilledWhenOn (false);
    snapSize.onClick = [this]
    {
        juce::PopupMenu m;
        const auto bar = state.map().ticksPerBar();
        const juce::int64 sizes[] { 0, bar, ticksPerQuarter * 2, ticksPerQuarter, ticksPerQuarter / 2, ticksPerQuarter / 4 };
        for (int k = 0; k < 6; ++k)
            m.addItem (k + 1, k == 0 ? juce::String ("Auto (follows zoom)") : gridName (sizes[k], bar), true, state.snap.fixedTicks == sizes[k]);
        m.addSeparator();
        m.addItem (10, "Snap on", true, state.snap.enabled);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (snapSize), [this, sizes = std::vector<juce::int64> (std::begin (sizes), std::end (sizes))] (int id)
        {
            if (id >= 1 && id <= 6) state.snap.fixedTicks = sizes[(size_t) id - 1];
            if (id == 10) state.snap.enabled = ! state.snap.enabled;
            state.changed();
        });
    };
    pageButton.onClick = [this] { state.follow = FollowMode::page; state.changed(); };
    smoothButton.onClick = [this] { state.follow = FollowMode::smooth; state.changed(); };
    for (auto* b : { &snapSize, &pageButton, &smoothButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    refresh();
}

void TimelineToolbar::refresh()
{
    const auto active = state.tools.getActive();
    for (int i = 0; i < toolButtons.size(); ++i)
        toolButtons[i]->setToggleState (allTools[i] == active, juce::dontSendNotification);
    const auto bar = state.map().ticksPerBar();
    snapSize.setButtonText (state.snap.fixedTicks == 0 ? "Auto" : gridName (state.snap.fixedTicks, bar));
    snapSize.setSmallText (state.snap.enabled ? (state.snap.fixedTicks == 0 ? gridName (state.gridTicks(), bar) : juce::String()) : "off");
    pageButton.setToggleState (state.follow == FollowMode::page, juce::dontSendNotification);
    smoothButton.setToggleState (state.follow == FollowMode::smooth, juce::dontSendNotification);
    resized();
    repaint();
}

void TimelineToolbar::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (11.0f, true));
    g.drawText ("TOOLS", 12, 0, 60, getHeight(), juce::Justification::centredLeft);
    g.drawText (nameOf (state.tools.getActive()) + (state.tools.isHolding() ? " (held)" : ""),
                toolButtons.getLast()->getRight() + 10, 0, 110, getHeight(), juce::Justification::centredLeft);
    g.drawText ("SNAP", snapSize.getX() - 44, 0, 40, getHeight(), juce::Justification::centredRight);
    g.drawText ("FOLLOW", pageButton.getX() - 58, 0, 54, getHeight(), juce::Justification::centredRight);
}

void TimelineToolbar::resized()
{
    auto r = getLocalBounds().reduced (8, 5);
    r.removeFromLeft (56);
    for (auto* b : toolButtons)
    {
        b->setBounds (r.removeFromLeft (52));
        r.removeFromLeft (4);
    }
    auto right = r;
    smoothButton.setBounds (right.removeFromRight (smoothButton.idealWidth()));
    pageButton.setBounds (right.removeFromRight (pageButton.idealWidth()));
    right.removeFromRight (64);
    snapSize.setBounds (right.removeFromRight (juce::jmax (90, snapSize.idealWidth())));
}

// ---- Ruler -------------------------------------------------------------------------------------

Ruler::Ruler (TimelineState& s) : state (s)
{
    help (*this, "Ruler: click to move the playhead. Drag in the top half to set the loop range. Markers: M adds one; numpad period, number, period jumps to it.");
}

void Ruler::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    const auto map = state.map();
    const auto& view = state.view;
    const auto bar = map.ticksPerBar();
    const int h = getHeight();

    // Loop range (top half)
    auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
    if (loop.isValid())
    {
        const bool on = loop[P::enabled];
        const float x0 = (float) view.tickToX ((double) (juce::int64) loop[P::start]);
        const float x1 = (float) view.tickToX ((double) (juce::int64) loop[P::end]);
        g.setColour (on ? Pal::yellow().withAlpha (0.85f) : Pal::track());
        g.fillRoundedRectangle (x0, 1.0f, x1 - x0, (float) h / 2 - 3.0f, 3.0f);
    }

    // Bar numbers: every bar, or every 2/4/8... when zoomed out.
    auto loopNode = state.getDocument().getTree().getChildWithName (NodeType::Loop);
    auto inLoop = [&] (juce::int64 t)
    {
        return loopNode.isValid() && (bool) loopNode[P::enabled] && t >= (juce::int64) loopNode[P::start] && t < (juce::int64) loopNode[P::end];
    };
    juce::int64 step = bar;
    while ((double) step * view.getPixelsPerTick() < 36.0) step *= 2;
    g.setFont (lkc::Fonts::body (10.0f));
    for (auto t = SnapSetting::floorTo (view.visibleStart(), step); t <= view.visibleEnd(); t += step)
    {
        const int x = (int) view.tickToX ((double) t);
        g.setColour (Pal::outline());
        g.fillRect (x, 0, 1, h);
        g.setColour (inLoop (t) ? Pal::ink() : Pal::muted());
        g.drawText (juce::String (t / bar + 1), x + 4, 2, 40, 12, juce::Justification::centredLeft);
    }
    if ((double) ticksPerQuarter * view.getPixelsPerTick() >= 12.0)
        for (auto t = SnapSetting::floorTo (view.visibleStart(), ticksPerQuarter); t <= view.visibleEnd(); t += ticksPerQuarter)
            if (t % bar != 0)
            {
                g.setColour (Pal::outline());
                g.fillRect ((int) view.tickToX ((double) t), h / 2 - 3, 1, 5);
            }

    // Markers (bottom half)
    for (auto mk : state.getDocument().getTree().getChildWithName (P::markers))
    {
        const float x = (float) view.tickToX ((double) (juce::int64) mk[P::tick]);
        juce::Path flag;
        flag.addTriangle (x, (float) h - 12.0f, x, (float) h - 2.0f, x + 6.0f, (float) h - 7.0f);
        g.setColour (Pal::violet());
        g.fillPath (flag);
        g.setFont (lkc::Fonts::body (10.0f, true));
        g.drawText (juce::String ((int) mk[P::number]) + " " + mk[P::name].toString(), (int) x + 8, h - 14, 120, 12,
                    juce::Justification::centredLeft);
    }

    // Playhead
    const float px = (float) view.tickToX ((double) state.playheadTick());
    juce::Path tri;
    tri.addTriangle (px - 5.0f, (float) h - 9.0f, px + 5.0f, (float) h - 9.0f, px, (float) h - 1.0f);
    g.setColour (Pal::yellow());
    g.fillPath (tri);

    g.setColour (Pal::outline());
    g.fillRect (0, h - 1, getWidth(), 1);
}

void Ruler::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (e.y < getHeight() / 2 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void Ruler::mouseDown (const juce::MouseEvent& e)
{
    const auto tick = state.snapTick ((juce::int64) state.view.xToTick (e.position.x), e.mods.isAltDown());
    auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
    if (e.y < getHeight() / 2)
    {
        mode = Mode::loop;
        anchor = tick;
        if (loop.isValid())
        {
            const float x0 = (float) state.view.tickToX ((double) (juce::int64) loop[P::start]);
            const float x1 = (float) state.view.tickToX ((double) (juce::int64) loop[P::end]);
            if (std::abs (e.position.x - x0) < 6) { mode = Mode::loopStart; anchor = loop[P::end]; }
            else if (std::abs (e.position.x - x1) < 6) { mode = Mode::loopEnd; anchor = loop[P::start]; }
        }
        state.getDocument().beginGesture ("Loop range");
        return;
    }
    // Ctrl-click a marker: select from it to the next marker (Spec 9).
    if (e.mods.isCtrlDown())
    {
        auto markers = state.getDocument().getTree().getChildWithName (P::markers);
        for (int i = 0; i < markers.getNumChildren(); ++i)
        {
            const auto t = (juce::int64) markers.getChild (i)[P::tick];
            if (std::abs (state.view.tickToX ((double) t) - e.position.x) < 8)
            {
                const auto end = i + 1 < markers.getNumChildren() ? (juce::int64) markers.getChild (i + 1)[P::tick]
                                                                  : state.getEdits().songEndTick();
                state.range = { t, end, {} };
                for (auto& r : state.layoutRows())
                    if (! r.isGroup) state.range.trackIds.add (r.track.getId());
                state.selectedClips.clear();
                state.changed();
                return;
            }
        }
    }
    mode = Mode::playhead;
    state.setPlayheadTick (tick);
}

void Ruler::mouseDrag (const juce::MouseEvent& e)
{
    const auto tick = state.snapTick ((juce::int64) state.view.xToTick (e.position.x), e.mods.isAltDown());
    if (mode == Mode::playhead) { state.setPlayheadTick (tick); return; }
    if (mode == Mode::none) return;
    const auto a = juce::jmin (anchor, tick), b = juce::jmax (anchor, tick);
    if (b > a)
    {
        auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
        const bool enabled = mode == Mode::loop ? true : (loop.isValid() && (bool) loop[P::enabled]);
        SongEditor (state.getDocument()).setLoop (a, b, enabled);
    }
}

void Ruler::mouseUp (const juce::MouseEvent&)
{
    if (mode == Mode::loop || mode == Mode::loopStart || mode == Mode::loopEnd)
        state.getDocument().endGesture();
    mode = Mode::none;
}

// ---- Track headers -----------------------------------------------------------------------------

TrackHeaders::TrackHeaders (TimelineState& s) : state (s)
{
    help (*this, "Track: click to select (Ctrl or Shift adds). Double-click the name to rename. Drag the line under a track to resize it; Ctrl+drag resizes every track.");
}

TrackHeaders::Buttons TrackHeaders::buttonsFor (const TimelineRow& r, int y) const
{
    Buttons b;
    const int bx = 12 + r.depth * 12, by = y + r.height - 26;
    if (r.isGroup)
    {
        b.fold = { 8 + r.depth * 12, y + 7, 16, 16 };
        b.mute = { getWidth() - 56, y + 5, 22, 20 };
        b.solo = { getWidth() - 30, y + 5, 22, 20 };
        return b;
    }
    int x = bx;
    if (r.track.getType() == TrackType::audio || r.track.getType() == TrackType::vocal)
    {
        b.arm = { x, by, 22, 20 };
        x += 26;
    }
    b.mute = { x, by, 22, 20 };
    b.solo = { x + 26, by, 22, 20 };
    return b;
}

juce::Rectangle<int> TrackHeaders::addButtonArea() const
{
    const int y = state.contentHeight() - state.verticalScroll;
    return { 10, y + 6, getWidth() - 20, addRowHeight - 12 };
}

void TrackHeaders::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (y > getHeight() || y + r.height < 0) continue;
        const bool selected = state.selectedTracks.contains (r.track.getId());
        if (selected)
        {
            g.setColour (Pal::raised());
            g.fillRect (0, y, getWidth(), r.height);
        }
        const auto colour = colourFromHex (r.track.getColour());
        g.setColour (colour);
        g.fillRect (0, y, 3, r.height - 1);

        const int x = 12 + r.depth * 12 + (r.isGroup ? 18 : 0);
        g.setColour (colour);
        g.fillRoundedRectangle ((float) x, (float) y + 10.0f, 10.0f, 10.0f, 3.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (13.0f, true));
        g.drawText (r.track.getName(), x + 16, y + 5, getWidth() - x - 24, 20, juce::Justification::centredLeft, true);
        if (! r.isGroup && r.height >= 50)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f));
            g.drawText (trackSubtitle (r.track), x, y + 24, getWidth() - x - 10, 14, juce::Justification::centredLeft, true);
        }

        auto b = buttonsFor (r, y);
        auto drawButton = [&] (juce::Rectangle<int> area, const char* text, bool on, juce::Colour onColour)
        {
            if (area.isEmpty() || (! r.isGroup && r.height < 46)) return;
            g.setColour (on ? onColour : Pal::raised());
            g.fillRoundedRectangle (area.toFloat(), 4.0f);
            g.setColour (on ? onColour : Pal::outline());
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setColour (on ? Pal::ink() : Pal::text());
            g.setFont (lkc::Fonts::body (10.0f, true));
            g.drawText (text, area, juce::Justification::centred);
        };
        drawButton (b.arm, "R", r.track.isArmed(), Pal::pink());
        drawButton (b.mute, "M", r.track.isMuted(), Pal::tangerine());
        drawButton (b.solo, "S", r.track.isSoloed(), Pal::yellow());
        if (r.isGroup)
        {
            juce::Path arrow;
            const bool folded = state.foldedGroups.count (r.track.getId()) > 0;
            auto fa = b.fold.toFloat().reduced (4);
            if (folded) arrow.addTriangle (fa.getX(), fa.getY(), fa.getX(), fa.getBottom(), fa.getRight(), fa.getCentreY());
            else arrow.addTriangle (fa.getX(), fa.getY(), fa.getRight(), fa.getY(), fa.getCentreX(), fa.getBottom());
            g.setColour (Pal::muted());
            g.fillPath (arrow);
        }
        g.setColour (Pal::outline());
        g.fillRect (0, y + r.height - 1, getWidth(), 1);
    }

    auto add = addButtonArea();
    g.setColour (Pal::raised());
    g.fillRoundedRectangle (add.toFloat(), 7.0f);
    g.setColour (Pal::outline());
    g.drawRoundedRectangle (add.toFloat().reduced (0.5f), 7.0f, 1.0f);
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (12.0f, true));
    g.drawText ("+  Add track", add, juce::Justification::centred);

    g.setColour (Pal::outline());
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

void TrackHeaders::mouseMove (const juce::MouseEvent& e)
{
    for (auto& r : state.layoutRows())
    {
        const int bottom = r.y - state.verticalScroll + r.height;
        if (! r.isGroup && std::abs (e.y - bottom) <= 3)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            return;
        }
    }
    setMouseCursor (addButtonArea().contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void TrackHeaders::mouseDown (const juce::MouseEvent& e)
{
    if (addButtonArea().contains (e.getPosition())) { showAddTrackMenu(); return; }
    SongEditor editor (state.getDocument());
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (! r.isGroup && std::abs (e.y - (y + r.height)) <= 3)
        {
            resizing = r.track.getId();
            resizeStartHeight = r.height;
            resizeStartY = e.y;
            resizeAll = e.mods.isCtrlDown();
            return;
        }
        if (e.y < y || e.y >= y + r.height) continue;
        auto b = buttonsFor (r, y);
        const auto id = r.track.getId();
        if (b.arm.contains (e.getPosition())) { editor.setArmed (id, ! r.track.isArmed()); return; }
        if (b.mute.contains (e.getPosition())) { editor.setMute (id, ! r.track.isMuted()); return; }
        if (b.solo.contains (e.getPosition())) { editor.setSolo (id, ! r.track.isSoloed()); return; }
        if (b.fold.contains (e.getPosition()))
        {
            if (state.foldedGroups.count (id)) state.foldedGroups.erase (id); else state.foldedGroups.insert (id);
            state.changed();
            return;
        }
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Rename");
            m.addItem (2, "Duplicate track");
            m.addItem (3, "Delete track");
            if (r.isGroup) m.addItem (4, "Ungroup");
            m.showMenuAsync (juce::PopupMenu::Options(), [this, id, y, row = r] (int choice)
            {
                SongEditor ed (state.getDocument());
                if (choice == 1) renameTrack (row, y);
                if (choice == 2) ed.duplicateTrack (id);
                if (choice == 3) { ed.deleteTrack (id); state.selectedTracks.removeString (id); }
                if (choice == 4)
                {
                    ScopedCommand cmd (state.getDocument(), "Ungroup");
                    for (auto& t : state.getDocument().getSong().getTracks())
                        if (t.getGroupId() == id)
                        {
                            ed.setOutput (t.getId(), state.getDocument().getSong().getMixBus().getId());
                            t.state.setProperty (P::group, juce::var(), cmd.um());
                        }
                    ed.deleteTrack (id);
                }
                state.changed();
            });
            return;
        }
        if (e.mods.isCtrlDown() || e.mods.isShiftDown())
        {
            if (state.selectedTracks.contains (id)) state.selectedTracks.removeString (id);
            else state.selectedTracks.add (id);
        }
        else
        {
            state.selectedTracks = { id };
        }
        state.changed();
        return;
    }
    state.selectedTracks.clear();
    state.changed();
}

void TrackHeaders::mouseDrag (const juce::MouseEvent& e)
{
    if (resizing.isEmpty()) return;
    const int h = juce::jlimit (TimelineState::minTrackHeight, TimelineState::maxTrackHeight, resizeStartHeight + e.y - resizeStartY);
    if (resizeAll)
        for (auto& r : state.layoutRows())
        {
            if (! r.isGroup) state.trackHeights[r.track.getId()] = h;
        }
    else
        state.trackHeights[resizing] = h;
    state.changed();
}

void TrackHeaders::mouseUp (const juce::MouseEvent&) { resizing.clear(); }

void TrackHeaders::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (e.y >= y && e.y < y + 28) { renameTrack (r, y); return; }
    }
}

void TrackHeaders::renameTrack (const TimelineRow& r, int y)
{
    nameEditor = std::make_unique<juce::TextEditor>();
    nameEditor->setFont (lkc::Fonts::body (13.0f, true));
    nameEditor->setText (r.track.getName(), false);
    const int x = 24 + r.depth * 12;
    nameEditor->setBounds (x, y + 4, getWidth() - x - 8, 22);
    addAndMakeVisible (*nameEditor);
    nameEditor->selectAll();
    nameEditor->grabKeyboardFocus();
    auto finish = [this, id = r.track.getId()] (bool commit)
    {
        if (nameEditor == nullptr) return;
        const auto text = nameEditor->getText().trim();
        if (commit && text.isNotEmpty()) SongEditor (state.getDocument()).renameTrack (id, text);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TrackHeaders> (this)] { if (sp) sp->nameEditor.reset(); });
    };
    nameEditor->onReturnKey = [finish] { finish (true); };
    nameEditor->onEscapeKey = [finish] { finish (false); };
    nameEditor->onFocusLost = [finish] { finish (true); };
}

void TrackHeaders::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    state.verticalScroll = juce::jlimit (0, juce::jmax (0, state.contentHeight() - getHeight() + 40),
                                         state.verticalScroll - (int) (w.deltaY * 300.0f));
    state.changed();
}

void TrackHeaders::showAddTrackMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Instrument (Talent Show)");
    m.addItem (2, "Audio");
    m.addItem (3, "Vocal (same as Add vocal booth)");
    m.addSeparator();
    m.addItem (4, "Bus");
    m.addItem (5, "FX bus");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (addButtonArea())), [this] (int id)
    {
        SongEditor ed (state.getDocument());
        auto song = state.getDocument().getSong();
        auto count = [&] (TrackType t) { int n = 0; for (auto& tr : song.getTracks()) if (tr.getType() == t) ++n; return n; };
        juce::String made;
        switch (id)
        {
            case 1: made = ed.addTrack (TrackType::instrument, "Instrument " + juce::String (count (TrackType::instrument) + 1)); break;
            case 2: made = ed.addTrack (TrackType::audio, "Audio " + juce::String (count (TrackType::audio) + 1)); break;
            case 3: made = ed.addVocalBooth ("Vocal " + juce::String (count (TrackType::vocal) + 1), {}, false, false); break;
            case 4: ed.addTrack (TrackType::bus, "Bus", BusKind::plain); state.transientMessage = "Bus added. Buses show in the mixer, not the timeline."; break;
            case 5: ed.addTrack (TrackType::bus, "FX bus", BusKind::fx); state.transientMessage = "FX bus added: every track now has a send to it in the mixer."; break;
            default: return;
        }
        if (made.isNotEmpty()) state.selectedTracks = { made };
        state.changed();
    });
}

// ---- Overview strip ----------------------------------------------------------------------------

OverviewStrip::OverviewStrip (TimelineState& s) : state (s)
{
    help (*this, "Song overview: drag the window's middle to scroll, its ends to zoom.");
}

juce::int64 OverviewStrip::songSpan() const
{
    return juce::jmax (state.getEdits().songEndTick() + state.map().ticksPerBar() * 4,
                       (juce::int64) state.view.xToTick (state.view.getWidth()));
}

void OverviewStrip::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    const auto span = (double) songSpan();
    const float w = (float) getWidth(), h = (float) getHeight();
    const auto map = state.map();
    const auto rs = state.layoutRows();
    const float rowH = rs.empty() ? h : juce::jmax (1.0f, (h - 4.0f) / (float) rs.size());
    auto song = state.getDocument().getSong();
    for (size_t i = 0; i < rs.size(); ++i)
    {
        if (rs[i].isGroup) continue;
        g.setColour (colourFromHex (rs[i].track.getColour()).withAlpha (0.8f));
        for (auto& c : Lane (song.findById (rs[i].laneId)).getClips())
        {
            const auto s = spanOf (c, map);
            g.fillRect ((float) (s.start / span) * w, 2.0f + (float) i * rowH, juce::jmax (1.0f, (float) (s.length() / span) * w),
                        juce::jmax (1.0f, rowH - 1.0f));
        }
    }
    const float x0 = (float) (state.view.getScrollTick() / span) * w;
    const float x1 = (float) (state.view.xToTick (state.view.getWidth()) / span) * w;
    g.setColour (Pal::text().withAlpha (0.12f));
    g.fillRoundedRectangle (x0, 1.0f, juce::jmax (6.0f, x1 - x0), h - 2.0f, 4.0f);
    g.setColour (Pal::text().withAlpha (0.6f));
    g.drawRoundedRectangle (x0, 1.0f, juce::jmax (6.0f, x1 - x0), h - 2.0f, 4.0f, 1.0f);
    const float ph = (float) (state.playheadTick() / span) * w;
    g.setColour (Pal::yellow());
    g.fillRect (ph, 0.0f, 1.0f, h);
}

void OverviewStrip::mouseDown (const juce::MouseEvent& e)
{
    const auto span = (double) songSpan();
    const float w = (float) getWidth();
    startTick = state.view.getScrollTick();
    endTick = state.view.xToTick (state.view.getWidth());
    const float x0 = (float) (startTick / span) * w, x1 = (float) (endTick / span) * w;
    if (std::abs (e.position.x - x0) < 6) mode = Mode::left;
    else if (std::abs (e.position.x - x1) < 6) mode = Mode::right;
    else
    {
        mode = Mode::scroll;
        if (e.position.x < x0 || e.position.x > x1)
        {
            // Click outside the window: centre it there.
            const double centre = (double) e.position.x / w * span;
            state.view.setScrollTick (centre - (endTick - startTick) / 2);
            startTick = state.view.getScrollTick();
            endTick = state.view.xToTick (state.view.getWidth());
        }
    }
    state.followPaused = true;
    state.changed();
}

void OverviewStrip::mouseDrag (const juce::MouseEvent& e)
{
    const auto span = (double) songSpan();
    const double dt = (double) e.getDistanceFromDragStartX() / getWidth() * span;
    if (mode == Mode::scroll) state.view.setScrollTick (startTick + dt);
    else if (mode == Mode::left)
    {
        const double s = juce::jmin (endTick - 240.0, startTick + dt);
        state.view.showRange ((juce::int64) s, (juce::int64) endTick);
        state.view.setScrollTick (s);
    }
    else if (mode == Mode::right)
    {
        const double end = juce::jmax (startTick + 240.0, endTick + dt);
        state.view.setPixelsPerTick (state.view.getWidth() / (end - startTick));
        state.view.setScrollTick (startTick);
    }
    state.changed();
}

// ---- Panel -------------------------------------------------------------------------------------

TimelinePanel::TimelinePanel (TimelineState& s, WaveformCache& w)
    : state (s), toolbar (s), ruler (s), headers (s), canvas (s, w), overview (s)
{
    addAndMakeVisible (toolbar);
    addAndMakeVisible (ruler);
    addAndMakeVisible (headers);
    addAndMakeVisible (canvas);
    addAndMakeVisible (overview);
    addAndMakeVisible (vScroll);
    vScroll.addListener (this);
    vScroll.setAutoHide (false);
}

void TimelinePanel::refresh()
{
    toolbar.refresh();
    const int visible = canvas.getHeight();
    const int total = state.contentHeight() + TrackHeaders::addRowHeight + 20;
    state.verticalScroll = juce::jlimit (0, juce::jmax (0, total - visible), state.verticalScroll);
    vScroll.setRangeLimits (0, juce::jmax (total, visible));
    vScroll.setCurrentRange (state.verticalScroll, visible, juce::dontSendNotification);
    ruler.repaint();
    headers.repaint();
    canvas.repaint();
    overview.repaint();
}

void TimelinePanel::scrollBarMoved (juce::ScrollBar*, double start)
{
    state.verticalScroll = (int) start;
    state.changed();
}

void TimelinePanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (headerWidth - 1, toolbarHeight, 1, rulerHeight);
    g.fillRect (0, toolbarHeight + rulerHeight - 1, headerWidth, 1);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (11.0f, true));
    g.drawText ("TRACKS", 12, toolbarHeight, headerWidth - 20, rulerHeight, juce::Justification::centredLeft);
    g.fillRect (0, getHeight() - overviewHeight, headerWidth, overviewHeight);
    g.setColour (Pal::surface());
    g.fillRect (0, getHeight() - overviewHeight, headerWidth, overviewHeight);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (10.0f));
    g.drawText ("Zoom " + gridName (state.gridTicks(), state.map().ticksPerBar()) + " grid", 12, getHeight() - overviewHeight,
                headerWidth - 20, overviewHeight, juce::Justification::centredLeft);
}

void TimelinePanel::resized()
{
    auto r = getLocalBounds();
    toolbar.setBounds (r.removeFromTop (toolbarHeight));
    auto bottom = r.removeFromBottom (overviewHeight);
    overview.setBounds (bottom.withTrimmedLeft (headerWidth).withTrimmedRight (12));
    auto top = r.removeFromTop (rulerHeight);
    vScroll.setBounds (r.removeFromRight (12));
    top.removeFromRight (12);
    ruler.setBounds (top.withTrimmedLeft (headerWidth));
    headers.setBounds (r.removeFromLeft (headerWidth));
    canvas.setBounds (r);
    state.view.setWidth (canvas.getWidth());
    refresh();
}
} // namespace campus
