// LKA Campus timeline panel. AGPLv3.
#include "TimelinePanel.h"
#include "Keymap.h"
#include "NameBox.h"
#include "MixerLogic.h"
#include "Processor.h"
#include "PluginPicker.h"
#include "Tips.h"

namespace campus
{
namespace
{
void help (juce::Component& c, const juce::String& text) { c.getProperties().set ("help", text); }

juce::String trackSubtitle (const Track& t)
{
    switch (t.getType())
    {
        case TrackType::instrument:
        {
            const auto inst = t.getInstrument();
            if (inst.getType() == InsertType::bass808) return "808";
            if (inst.getType() == InsertType::vst3 && inst.getPluginName().isNotEmpty()) return inst.getPluginName();
            return "Talent Show";
        }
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
        b->setTooltip (nameOf (t) + " tool (" + juce::String::charToString ((juce::juce_wchar) keyFor (t)) + "; hold the key to borrow it)");
        b->onClick = [this, t] { state.tools.setCurrent (t); state.changed(); };
        addAndMakeVisible (b);
    }
    help (snapSize, "Snap size. Auto follows zoom: bars when zoomed out, down to 1/16 when zoomed in.");
    help (pageButton, "Follow: Page. The view turns a page when the playhead reaches the edge.");
    help (smoothButton, "Follow: Smooth. The playhead stays in the middle and the song scrolls under it.");
    snapSize.setTooltip ("Snap size: click to pick one. Auto follows the zoom");
    pageButton.setTooltip ("Follow by page: the view jumps a page when the playhead reaches the edge");
    smoothButton.setTooltip ("Follow smoothly: the playhead stays in the middle and the song scrolls");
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
    help (*this, "Ruler: click to move the playhead. Top half: drag the loop range. Bottom half: drag a pink punch flag, or Shift-drag new punch markers. M adds a marker.");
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

    // Punch markers (bottom half, Spec 8): two pink flags, joined while punch is on.
    auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
    if (punch.isValid())
    {
        const bool on = punch[P::enabled];
        const float x0 = (float) view.tickToX ((double) (juce::int64) punch[P::start]);
        const float x1 = (float) view.tickToX ((double) (juce::int64) punch[P::end]);
        const auto c = on ? Pal::pink() : Pal::track();
        g.setColour (c.withAlpha (on ? 0.35f : 0.6f));
        g.fillRect (x0, (float) h - 6.0f, x1 - x0, 3.0f);
        g.setColour (c);
        juce::Path in, out;
        in.addTriangle (x0, (float) h / 2, x0, (float) h - 1.0f, x0 + 7.0f, (float) h - 1.0f);
        out.addTriangle (x1, (float) h / 2, x1, (float) h - 1.0f, x1 - 7.0f, (float) h - 1.0f);
        g.fillPath (in);
        g.fillPath (out);
    }

    // Pre- and post-roll around the recording (Spec 4): dashed lines out to where playback starts
    // and stops, with an end tick on each.
    if (const auto roll = state.shownRoll())
    {
        const float y = (float) h - 4.5f, dashes[] { 4.0f, 3.0f };
        auto stretch = [&] (juce::int64 from, juce::int64 to, juce::int64 edge)
        {
            const float a = (float) view.tickToX ((double) from), b = (float) view.tickToX ((double) to), e = (float) view.tickToX ((double) edge);
            g.drawDashedLine ({ juce::jmax (a, -10.0f), y, juce::jmin (b, (float) getWidth() + 10.0f), y }, dashes, 2, 2.0f);
            g.fillRect (e - 1.0f, (float) h / 2, 2.0f, (float) h / 2 - 2.0f);
        };
        g.setColour (Pal::pink());
        if (roll->start < roll->in) stretch (roll->start, roll->in, roll->start);
        if (roll->hasPostroll())    stretch (roll->out, roll->stop, roll->stop);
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

namespace
{
/** -1 = the punch-in flag, 1 = the punch-out flag, 0 = neither. */
int punchFlagAt (TimelineState& state, float x)
{
    auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
    if (! punch.isValid()) return 0;
    if (std::abs (state.view.tickToX ((double) (juce::int64) punch[P::start]) - x) < 7) return -1;
    if (std::abs (state.view.tickToX ((double) (juce::int64) punch[P::end]) - x) < 7) return 1;
    return 0;
}
} // namespace

juce::String Ruler::getTooltip()
{
    const auto pos = getMouseXYRelative();
    if (punchFlagAt (state, (float) pos.x) != 0) return "Punch flag: drag it to change where punch recording starts or ends";
    if (pos.y < getHeight() / 2) return "Loop range: drag to set it, drag its ends to change it. Click moves the playhead";
    return "Click to move the playhead. Shift-drag sets punch markers; M adds a marker";
}

void Ruler::mouseMove (const juce::MouseEvent& e)
{
    const bool top = e.y < getHeight() / 2;
    setMouseCursor (top || punchFlagAt (state, e.position.x) != 0 || e.mods.isShiftDown() ? juce::MouseCursor::LeftRightResizeCursor
                                                                                          : juce::MouseCursor::NormalCursor);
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
    // Punch markers (Spec 8): drag a flag, or Shift-drag a new pair.
    if (auto flag = punchFlagAt (state, e.position.x); flag != 0 || e.mods.isShiftDown())
    {
        auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
        if (flag < 0) { mode = Mode::punchStart; anchor = punch[P::end]; }
        else if (flag > 0) { mode = Mode::punchEnd; anchor = punch[P::start]; }
        else { mode = Mode::punch; anchor = tick; }
        state.getDocument().beginGesture ("Punch markers");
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
                    if (! r.noClips()) state.range.trackIds.add (r.track.getId());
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
    if (b > a && (mode == Mode::punch || mode == Mode::punchStart || mode == Mode::punchEnd))
    {
        auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
        const bool enabled = mode == Mode::punch ? true : (punch.isValid() && (bool) punch[P::enabled]);
        SongEditor (state.getDocument()).setPunch (a, b, enabled);
        return;
    }
    if (b > a)
    {
        auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
        const bool enabled = mode == Mode::loop ? true : (loop.isValid() && (bool) loop[P::enabled]);
        SongEditor (state.getDocument()).setLoop (a, b, enabled);
    }
}

void Ruler::mouseUp (const juce::MouseEvent&)
{
    if (mode == Mode::loop || mode == Mode::loopStart || mode == Mode::loopEnd
        || mode == Mode::punch || mode == Mode::punchStart || mode == Mode::punchEnd)
        state.getDocument().endGesture();
    mode = Mode::none;
}

// ---- Track headers -----------------------------------------------------------------------------

TrackHeaders::TrackHeaders (TimelineState& s) : state (s)
{
    help (*this, "Track: click to select (Ctrl or Shift adds). Double-click the name to rename. Drag it up or down to reorder. Drag the line under a track or take lane to resize it (Ctrl+drag: all of them), right-click for preset sizes, or Alt+scroll to resize everything.");
}

TrackHeaders::Buttons TrackHeaders::buttonsFor (const TimelineRow& r, int y) const
{
    Buttons b;
    const int bx = 12 + r.depth * 12, by = y + r.mainHeight - 26;
    if (r.isBusRow)
    {
        // Spec 18: a bus or the master at the bottom, only for its automation.
        const int ty = y + (r.mainHeight - 20) / 2;
        b.automation = { getWidth() - 30, ty, 22, 20 };
        if (r.track.getType() != TrackType::master)
        {
            b.mute = { getWidth() - 82, ty, 22, 20 };
            b.solo = { getWidth() - 56, ty, 22, 20 };
        }
        return b;
    }
    if (r.isGroup)
    {
        b.fold = { 8 + r.depth * 12, y + 7, 16, 16 };
        b.mute = { getWidth() - 82, y + 5, 22, 20 };
        b.solo = { getWidth() - 56, y + 5, 22, 20 };
        b.automation = { getWidth() - 30, y + 5, 22, 20 };
        return b;
    }
    // Spec 18: the A button shows the track's automation lanes.
    b.automation = { getWidth() - (r.hasTakes ? 92 : 30), y + 6, 22, 18 };
    int x = bx;
    // Instrument tracks arm too (Spec 16): the MIDI keyboard plays and records into them.
    if (r.track.getType() == TrackType::audio || r.track.getType() == TrackType::vocal || r.track.getType() == TrackType::instrument)
    {
        b.arm = { x, by, 22, 20 };
        x += 26;
    }
    b.mute = { x, by, 22, 20 };
    b.solo = { x + 26, by, 22, 20 };
    if (r.track.getType() == TrackType::vocal)
    {
        // Spec 8 track header: monitor and input beside arm; the take-lane arrow and Show filter.
        b.monitor = { x + 52, by, 44, 20 };
        b.input = { x + 100, by, juce::jmax (30, getWidth() - (x + 100) - 8), 20 };
        if (r.hasTakes)
        {
            b.takesFold = { getWidth() - 24, y + 7, 16, 16 };
            if (r.mainHeight >= secondLineHeight)
            {
                b.laneSize = { getWidth() - 24, y + 24, 16, 16 };
                b.filter = { getWidth() - 102, y + 24, 76, 15 };
            }
            b.tune = { getWidth() - 66, y + 6, 38, 18 };
        }
    }
    return b;
}

TrackHeaders::TakeParts TrackHeaders::takePartsFor (const TakeLaneRow& l, int y) const
{
    TakeParts p;
    const int cy = y + juce::jmin (l.height, sizes::defaultLane) / 2;   // near the top of a tall lane
    p.swatch = { 14, cy - 6, 12, 12 };
    p.name = { 30, cy - 9, 52, 18 };
    for (int i = 0; i < 5; ++i) p.stars[(size_t) i] = { 84 + i * 13, cy - 7, 13, 14 };
    p.listen = { getWidth() - 48, cy - 9, 40, 18 };
    return p;
}

namespace
{
juce::Path starPath (juce::Rectangle<float> r)
{
    juce::Path p;
    p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.48f, -juce::MathConstants<float>::pi * 0.5f + juce::MathConstants<float>::pi);
    return p;
}

juce::String monitorLabel (const juce::String& m) { return m == "on" ? "On" : m == "off" ? "Off" : "Auto"; }
juce::String inputLabel (const juce::String& in)
{
    if (in.isEmpty()) return "No input";
    return "In " + in.fromFirstOccurrenceOf ("in", false, false);
}
} // namespace

// ---- Track and take lane sizes -----------------------------------------------------------------

namespace
{
// Menu item ids: a preset's place in the list is added to these.
constexpr int laneSizeIds = 100, lockIds = 200, trackSizeIds = 300, unlockId = 299;

const sizes::Preset* presetFor (int choice, int firstId)
{
    const int i = choice - firstId;
    return i >= 0 && i < (int) sizes::presets().size() ? &sizes::presets()[(size_t) i] : nullptr;
}

juce::PopupMenu sizeMenu (int firstId, int heightNow)
{
    juce::PopupMenu m;
    int id = firstId;
    for (auto& p : sizes::presets()) m.addItem (id++, p.name, true, p.height == heightNow);
    return m;
}

/** A padlock when the lanes are locked to a preset; an up-down arrow when they are not. */
void paintLaneSizeIcon (juce::Graphics& g, juce::Rectangle<float> area, bool locked)
{
    const auto c = area.getCentre();
    if (locked)
    {
        g.setColour (Pal::yellow());
        g.fillRoundedRectangle (juce::Rectangle<float> (9.0f, 6.5f).withCentre ({ c.x, c.y + 2.0f }), 1.5f);
        juce::Path shackle;
        shackle.addCentredArc (c.x, c.y - 1.5f, 2.8f, 3.2f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        g.strokePath (shackle, juce::PathStrokeType (1.4f));
        return;
    }
    g.setColour (Pal::muted());
    g.fillRect (juce::Rectangle<float> (1.4f, 7.0f).withCentre (c));
    juce::Path arrows;
    arrows.addTriangle (c.x - 3.0f, c.y - 2.5f, c.x + 3.0f, c.y - 2.5f, c.x, c.y - 6.0f);
    arrows.addTriangle (c.x - 3.0f, c.y + 2.5f, c.x + 3.0f, c.y + 2.5f, c.x, c.y + 6.0f);
    g.fillPath (arrows);
}
} // namespace

juce::PopupMenu TrackHeaders::lockMenu (const juce::String& trackId, bool withTitle) const
{
    juce::PopupMenu m;
    if (withTitle) m.addSectionHeader ("Lock all take lanes to");
    const auto* now = state.trackSizes.lockedTo (trackId);
    int id = lockIds;
    for (auto& p : sizes::presets()) m.addItem (id++, p.name, true, now == &p);
    m.addSeparator();
    m.addItem (unlockId, "Not locked (drag each lane's bottom edge)", true, now == nullptr);
    return m;
}

void TrackHeaders::applyLockChoice (const juce::String& trackId, int choice)
{
    const auto* p = presetFor (choice, lockIds);
    if (p == nullptr && choice != unlockId) return;
    state.trackSizes.lockLanes (trackId, p != nullptr ? p->key : "");
    state.transientMessage = p != nullptr ? "Take lanes locked to " + juce::String (p->name) + ", new takes too. Right-click a lane to unlock."
                                          : juce::String ("Take lanes unlocked: drag a lane's bottom edge to resize it.");
}

void TrackHeaders::keepingLaneInPlace (const juce::String& takeId, const std::function<void()>& change)
{
    auto top = [this, &takeId]
    {
        for (auto& r : state.layoutRows())
            for (auto& l : r.takeLanes)
                if (l.takeId == takeId) return l.y;
        return 0;
    };
    const int before = top();
    change();
    state.verticalScroll = juce::jmax (0, state.verticalScroll + top() - before);
}

const TakeLaneRow* TrackHeaders::laneEdgeAt (const TimelineRow& r, int mouseY) const
{
    for (auto& l : r.takeLanes)
        if (std::abs (mouseY + state.verticalScroll - (l.y + l.height)) <= 3) return &l;
    return nullptr;
}

void TrackHeaders::paintTakeLane (juce::Graphics& g, const TimelineRow& r, const TakeLaneRow& l)
{
    const int y = l.y - state.verticalScroll;
    auto take = Take (state.getDocument().getSong().findById (l.takeId));
    if (! take.isValid()) return;
    const bool selected = state.selectedTake == l.takeId;
    g.setColour (selected ? Pal::raised() : Pal::bg().interpolatedWith (Pal::surface(), 0.5f));
    g.fillRect (3, y, getWidth() - 3, l.height);
    const auto colour = colourFromHex (take.getColour());
    auto p = takePartsFor (l, y);
    g.setColour (colour);
    g.fillRoundedRectangle (p.swatch.toFloat(), 3.0f);
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (12.0f, true));
    g.drawText (vocal::takeName (r.track, take), p.name, juce::Justification::centredLeft, true);
    // Spec 19: the pass number, the same on every track recorded in that pass.
    if (const auto pass = vocal::passLabel (take); pass.isNotEmpty())
    {
        const int x = p.stars[4].getRight() + 4;
        if (p.listen.getX() - x >= 22)
        {
            g.setColour (colour);
            g.setFont (lkc::Fonts::body (10.0f, true));
            g.drawText (pass, juce::Rectangle<int> (x, p.name.getY(), p.listen.getX() - x - 2, p.name.getHeight()), juce::Justification::centredLeft, true);
        }
    }
    for (int i = 0; i < 5; ++i)
    {
        const bool on = take.getRating() > i;
        g.setColour (on ? Pal::yellow() : Pal::outline());
        g.fillPath (starPath (p.stars[(size_t) i].toFloat()));
    }
    const bool listening = state.listening.count (r.track.getId()) > 0 && state.listening.at (r.track.getId()) == l.takeId;
    g.setColour (listening ? colour : Pal::raised());
    g.fillRoundedRectangle (p.listen.toFloat(), 4.0f);
    g.setColour (listening ? colour : Pal::outline());
    g.drawRoundedRectangle (p.listen.toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (listening ? Pal::ink() : Pal::text());
    g.setFont (lkc::Fonts::body (10.0f, true));
    g.drawText ("Listen", p.listen, juce::Justification::centred);
    g.setColour (Pal::outline().withAlpha (0.6f));
    g.fillRect (14, y + l.height - 1, getWidth() - 14, 1);
}

bool TrackHeaders::takeLaneMouseDown (const juce::MouseEvent& e, const TimelineRow& r, const TakeLaneRow& l)
{
    const int y = l.y - state.verticalScroll;
    auto take = Take (state.getDocument().getSong().findById (l.takeId));
    if (! take.isValid()) return false;
    SongEditor ed (state.getDocument());
    const auto trackId = r.track.getId();
    state.selectedTakeTrack = trackId;
    state.selectedTake = l.takeId;
    if (e.mods.isPopupMenu()) { showTakeMenu (trackId, l.takeId, y); state.changed(); return true; }
    auto p = takePartsFor (l, y);
    const auto pos = e.getPosition();
    for (int i = 0; i < 5; ++i)
        if (p.stars[(size_t) i].contains (pos))
        {
            // Click a star; the same star again clears the rating (Spec 8).
            ed.rateTake (l.takeId, take.getRating() == i + 1 ? 0 : i + 1);
            return true;
        }
    if (p.listen.contains (pos))
    {
        const bool on = state.listening.count (trackId) > 0 && state.listening[trackId] == l.takeId;
        state.setListen (trackId, on ? juce::String() : l.takeId);
        state.transientMessage = on ? "Listen off: the track plays its comp again."
                                    : "Listening to " + vocal::takeName (r.track, take) + " instead of the comp. Click Listen again to go back.";
        state.changed();
        return true;
    }
    if (p.swatch.contains (pos)) { showTakeMenu (trackId, l.takeId, y); state.changed(); return true; }
    state.transientMessage = "Take " + vocal::takeName (r.track, take) + " selected: press 1 to 5 to rate it, double-click its name to rename.";
    state.changed();
    return true;
}

void TrackHeaders::renameTake (const juce::String& trackId, const juce::String& takeId, int y)
{
    auto track = state.getDocument().getSong().findTrack (trackId);
    auto take = Take (state.getDocument().getSong().findById (takeId));
    if (! take.isValid()) return;
    nameEditor = std::make_unique<juce::TextEditor>();
    nameEditor->setFont (lkc::Fonts::body (12.0f, true));
    nameEditor->setText (vocal::takeName (track, take), false);
    nameEditor->setBounds (28, y + 6, 110, 22);
    addAndMakeVisible (*nameEditor);
    namebox::focusAndSelectAll (*nameEditor);
    auto finish = [this, takeId] (bool commit)
    {
        if (nameEditor == nullptr) return;
        const auto text = nameEditor->getText().trim();
        if (commit) SongEditor (state.getDocument()).renameTake (takeId, text);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TrackHeaders> (this)] { if (sp) sp->nameEditor.reset(); });
    };
    namebox::wireCommitCancel (*nameEditor, finish);
}

void TrackHeaders::showTakeMenu (const juce::String& trackId, const juce::String& takeId, int y)
{
    juce::PopupMenu m, colours;
    m.addItem (1, "Rename");
    const juce::StringArray names { "Yellow", "Pink", "Violet", "Tangerine" };
    for (int i = 0; i < Colours::accents.size(); ++i)
        colours.addItem (10 + i, names[i]);
    auto take = Take (state.getDocument().getSong().findById (takeId));
    m.addSubMenu (take.getPass().isValid() ? "Colour (whole pass; hold Alt for this lane only)" : "Colour", colours);
    m.addItem (2, "Rate...", false);
    m.addSeparator();
    auto& sizesNow = state.trackSizes;
    const bool locked = sizesNow.lockedTo (trackId) != nullptr;
    m.addSubMenu (locked ? "Lane size (locked)" : "Lane size", sizeMenu (laneSizeIds, sizesNow.laneHeight (trackId, takeId)), ! locked);
    m.addSubMenu ("Lock all take lanes to", lockMenu (trackId));
    m.addSeparator();
    m.addItem (3, "Delete take (its comp ranges go silent)");
    m.addItem (4, "Reveal the file");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, trackId, takeId, y] (int choice)
    {
        SongEditor ed (state.getDocument());
        auto take = Take (state.getDocument().getSong().findById (takeId));
        if (! take.isValid()) return;
        if (choice == 1) renameTake (trackId, takeId, y);
        keepingLaneInPlace (takeId, [&]
        {
            if (auto* p = presetFor (choice, laneSizeIds)) state.trackSizes.setLaneHeight (trackId, takeId, p->height);
            applyLockChoice (trackId, choice);
        });
        if (choice >= 10 && choice < 10 + Colours::accents.size())
        {
            // Spec 19: the colour follows the pass across tracks; Alt while picking = this lane only.
            const bool laneOnly = juce::ModifierKeys::getCurrentModifiersRealtime().isAltDown();
            ed.setTakeColour (takeId, Colours::accents[choice - 10], laneOnly);
            if (auto pass = vocal::passLabel (take); pass.isNotEmpty())
                state.transientMessage = laneOnly ? "Recoloured this lane only (Alt)." : "Recoloured " + pass + " on every track it recorded on. Hold Alt while picking to recolour one lane.";
        }
        if (choice == 3)
        {
            if (state.listening.count (trackId) > 0 && state.listening[trackId] == takeId) state.setListen (trackId, {});
            ed.deleteTake (takeId);
            state.selectedTake.clear();
            state.transientMessage = "Take deleted (Ctrl+Z brings it back). Its file stays in the song folder.";
        }
        if (choice == 4 && onRevealAudio) onRevealAudio (take.getAudioId());
        state.changed();
    });
}

void TrackHeaders::addVst3InstrumentTrack (const PluginRef& ref)
{
    juce::String made;
    {
        ScopedCommand cmd (state.getDocument(), "Add " + ref.name);
        SongEditor ed (state.getDocument());
        made = ed.addTrack (TrackType::instrument, ref.name.isNotEmpty() ? ref.name : juce::String ("Instrument"));
        if (made.isNotEmpty()) ed.setInstrument (made, ref);
    }
    if (made.isEmpty()) return;
    pluginmenu::noteUsed (ref);
    state.selectedTracks = { made };
    state.transientMessage = ref.name + " added: draw notes in the piano roll, paint the step grid, or play your MIDI keyboard.";
    state.changed();
    if (state.onOpenInstrument) state.onOpenInstrument (made);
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
        for (auto& lane : r.takeLanes) paintTakeLane (g, r, lane);
        for (auto& lane : r.autoLanes) paintAutoLane (g, r, lane);

        const int x = 12 + r.depth * 12 + (r.isGroup ? 18 : 0);
        g.setColour (colour);
        g.fillRoundedRectangle ((float) x, (float) y + 10.0f, 10.0f, 10.0f, 3.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (13.0f, true));
        auto b = buttonsFor (r, y);
        if (r.isBusRow)
            g.drawText (r.track.getName(), x + 16, y, getWidth() - x - 100, r.mainHeight, juce::Justification::centredLeft, true);
        else
            g.drawText (r.track.getName(), x + 16, y + 5, (b.automation.isEmpty() ? getWidth() - 8 : b.automation.getX() - 4) - x - 16, 20,
                        juce::Justification::centredLeft, true);
        if (! r.noClips() && r.mainHeight >= secondLineHeight)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (11.0f));
            const int right = b.filter.isEmpty() ? getWidth() - 10 : b.filter.getX() - 4;
            // A stretched waveform looks louder than it is, so the header says it is stretched.
            const int waveSteps = state.waveStepsFor (r.track.getId());
            g.drawText ((waveSteps != 0 ? "Wave " + wavezoom::label (waveSteps) + "  " : juce::String()) + trackSubtitle (r.track), x, y + 24, right - x, 14, juce::Justification::centredLeft, true);
        }

        auto drawButton = [&] (juce::Rectangle<int> area, const char* text, bool on, juce::Colour onColour)
        {
            if (area.isEmpty() || (! r.noClips() && r.mainHeight < 46)) return;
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
        if (! b.monitor.isEmpty() && r.mainHeight >= 46)
        {
            const auto mon = r.track.state[P::monitor].toString();
            drawButton (b.monitor, ("Mon " + monitorLabel (mon)).toRawUTF8(), mon == "on", Pal::violet());
            drawButton (b.input, inputLabel (r.track.state[P::input].toString()).toRawUTF8(), false, Pal::violet());
        }
        if (! b.takesFold.isEmpty())
        {
            juce::Path arrow;
            const bool folded = state.foldedTakes.count (r.track.getId()) > 0;
            auto fa = b.takesFold.toFloat().reduced (4);
            if (folded) arrow.addTriangle (fa.getX(), fa.getY(), fa.getX(), fa.getBottom(), fa.getRight(), fa.getCentreY());
            else arrow.addTriangle (fa.getX(), fa.getY(), fa.getRight(), fa.getY(), fa.getCentreX(), fa.getBottom());
            g.setColour (Pal::muted());
            g.fillPath (arrow);
            if (! b.filter.isEmpty())
            {
                g.setColour (Pal::muted());
                g.setFont (lkc::Fonts::body (10.0f, true));
                g.drawText ("Show: " + vocal::filterLabel (state.filterFor (r.track.getId())), b.filter, juce::Justification::centredRight, true);
                paintLaneSizeIcon (g, b.laneSize.toFloat(), state.trackSizes.lockedTo (r.track.getId()) != nullptr);
            }
        }
        if (! b.tune.isEmpty())
            drawButton (b.tune, "Tune", false, Pal::violet());
        if (! b.automation.isEmpty())
        {
            const bool shown = state.shownAutomation.count (r.track.getId()) > 0;
            bool hasData = false;
            for (auto& l : r.track.getAutomation()) hasData = hasData || l.hasData();
            drawButton (b.automation, "A", shown, Pal::yellow());
            if (hasData && ! shown)
            {
                g.setColour (Pal::yellow());
                g.fillEllipse ((float) b.automation.getRight() - 6.0f, (float) b.automation.getY() + 2.0f, 4.0f, 4.0f);
            }
        }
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
        g.fillRect (0, y + r.mainHeight - 1, getWidth(), 1);
        if (r.height != r.mainHeight) g.fillRect (0, y + r.height - 1, getWidth(), 1);
    }

    // Render in place (Spec 21): a progress bar with Cancel on each track that is rendering.
    for (auto& r : state.layoutRows())
    {
        auto it = state.rendering.find (r.track.getId());
        if (r.isGroup || it == state.rendering.end()) continue;
        const auto area = renderBarFor (r, r.y - state.verticalScroll);
        g.setColour (Pal::surface().withAlpha (0.92f));
        g.fillRoundedRectangle (area.toFloat(), 4.0f);
        auto bar = area.reduced (4, 0).withTrimmedRight (54).withSizeKeepingCentre (area.getWidth() - 62, 6);
        g.setColour (Pal::raised());
        g.fillRoundedRectangle (bar.toFloat(), 3.0f);
        g.setColour (Pal::yellow());
        g.fillRoundedRectangle (bar.toFloat().withWidth ((float) bar.getWidth() * (float) juce::jlimit (0.0, 1.0, it->second)), 3.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (11.0f, true));
        g.drawText ("Cancel", area.withTrimmedLeft (area.getWidth() - 54), juce::Justification::centred);
    }

    // Reordering: the moving headers dim and a line shows where they land (indented = in a group).
    if (moveStarted)
    {
        for (auto& r : state.layoutRows())
            if (moving.contains (r.track.getId()) || moving.contains (r.track.getGroupId()))
            {
                g.setColour (Pal::surface().withAlpha (0.6f));
                g.fillRect (0, r.y - state.verticalScroll, getWidth(), r.height);
            }
        if (drop.valid)
        {
            const int x = drop.group.isNotEmpty() ? 20 : 0;
            const int ly = juce::jlimit (1, juce::jmax (1, getHeight() - 2), drop.lineY - state.verticalScroll);
            g.setColour (Pal::yellow());
            g.fillRect (x, ly - 1, getWidth() - x, 3);
            g.fillEllipse ((float) x, (float) ly - 3.5f, 8.0f, 8.0f);
        }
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

juce::Rectangle<int> TrackHeaders::renderBarFor (const TimelineRow& r, int y) const
{
    return { 8, y + r.mainHeight - 20, getWidth() - 16, 16 };
}

juce::String TrackHeaders::getTooltip()
{
    const auto pos = getMouseXYRelative();
    if (addButtonArea().contains (pos)) return "Add a track: audio, vocal, instrument (Talent Show, 808 or VST3), bus or group";
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (laneEdgeAt (r, pos.y) != nullptr)
        {
            if (auto* p = state.trackSizes.lockedTo (r.track.getId())) return "Take lanes are locked to " + juce::String (p->name) + ": right-click the lane to change that";
            return "Drag to resize this take lane (Ctrl+drag resizes all of this track's lanes)";
        }
        if (pos.y < y || pos.y >= y + r.height) continue;
        if (! r.isGroup && std::abs (pos.y - (y + r.mainHeight)) <= 3) return "Drag to resize this track (Ctrl+drag resizes them all)";
        if (! r.isGroup && state.rendering.count (r.track.getId()) > 0 && renderBarFor (r, y).contains (pos))
            return pos.x >= renderBarFor (r, y).getRight() - 54 ? "Cancel this render" : "Rendering in place";
        if (auto* lane = r.takeLaneAt (pos.y + state.verticalScroll))
        {
            auto p = takePartsFor (*lane, lane->y - state.verticalScroll);
            for (auto& star : p.stars)
                if (star.contains (pos)) return "Rate this take (or press 1 to 5); click the same star again to clear it";
            if (p.listen.contains (pos)) return "Listen: hear this take on its own instead of the comp";
            if (p.swatch.contains (pos)) return "Take options: colour, rename, reveal the file and more (or right-click)";
            if (p.name.contains (pos)) return "Double-click to rename this take";
            return {};
        }
        if (auto* lane = r.autoLaneAt (pos.y + state.verticalScroll))
        {
            auto p = autoPartsFor (lane->y - state.verticalScroll);
            if (p.remove.contains (pos)) return "Remove this automation lane";
            if (p.mode.contains (pos)) return "Automation mode: Off, Read, Touch, Latch or Write";
            if (p.name.contains (pos)) return "The control this lane moves: click to pick another";
            return {};
        }
        auto b = buttonsFor (r, y);
        if (b.automation.contains (pos)) return "Show or hide this track's automation lanes (a dot means it has some)";
        if (b.arm.contains (pos)) return "Record arm: Ctrl+Space records into armed tracks";
        if (b.mute.contains (pos)) return tips::withKeys ("Mute", Command::muteTrack);
        if (b.solo.contains (pos)) return "Solo: hear only this track and others soloed";
        if (b.fold.contains (pos)) return "Fold or unfold this group";
        if (b.takesFold.contains (pos)) return "Show or hide this track's take lanes";
        if (b.laneSize.contains (pos))
        {
            if (auto* p = state.trackSizes.lockedTo (r.track.getId())) return "Take lanes are locked to " + juce::String (p->name) + ": click to change or unlock";
            return "Lock all of this track's take lanes to one size";
        }
        if (b.tune.contains (pos)) return tips::withKeys ("Tune the comp in the pitch editor", Command::showPitch);
        if (b.filter.contains (pos)) return "Which take lanes to show (the comp is unchanged): click to cycle";
        if (b.monitor.contains (pos)) return "Input monitoring: Auto, On or Off (Off when your interface's direct monitor is on)";
        if (b.input.contains (pos)) return "The interface input this track records from: click to change it";
        if (pos.y < y + 28) return r.isBusRow ? (r.track.getType() == TrackType::master || r.track.getBusKind() == BusKind::mix ? juce::String() : juce::String ("Drag up or down to reorder the buses"))
                                               : juce::String ("Click to select, drag up or down to reorder, double-click to rename, right-click for more");
        if (r.track.getType() == TrackType::instrument && ! r.isGroup && pos.y < y + 42) return "Double-click to open the instrument";
        return {};
    }
    return {};
}

void TrackHeaders::mouseMove (const juce::MouseEvent& e)
{
    for (auto& r : state.layoutRows())
    {
        const int bottom = r.y - state.verticalScroll + r.mainHeight;
        if (! r.isGroup && std::abs (e.y - bottom) <= 3)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            return;
        }
        if (laneEdgeAt (r, e.y) != nullptr && state.trackSizes.lockedTo (r.track.getId()) == nullptr)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            return;
        }
    }
    setMouseCursor (addButtonArea().contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void TrackHeaders::mouseDown (const juce::MouseEvent& e)
{
    moving.clear();
    moveStarted = false;
    collapseTo.clear();
    if (addButtonArea().contains (e.getPosition())) { showAddTrackMenu(); return; }
    SongEditor editor (state.getDocument());
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (! r.isGroup && std::abs (e.y - (y + r.mainHeight)) <= 3)
        {
            resizing = r.track.getId();
            resizeStartHeight = r.mainHeight;
            resizeStartY = e.y;
            resizeAll = e.mods.isCtrlDown();
            return;
        }
        if (auto* lane = laneEdgeAt (r, e.y); lane != nullptr && ! e.mods.isPopupMenu())
        {
            if (auto* p = state.trackSizes.lockedTo (r.track.getId()))
            {
                state.transientMessage = "This track's take lanes are locked to " + juce::String (p->name) + ". Right-click a lane to unlock them or pick another size.";
                state.changed();
                return;
            }
            resizing = r.track.getId();
            resizingTake = lane->takeId;
            resizeStartHeight = lane->height;
            resizeStartY = e.y + state.verticalScroll;
            resizeAll = e.mods.isCtrlDown();
            return;
        }
        if (e.y < y || e.y >= y + r.height) continue;
        if (! r.isGroup && state.rendering.count (r.track.getId()) > 0 && renderBarFor (r, y).contains (e.getPosition()))
        {
            if (e.x >= renderBarFor (r, y).getRight() - 54 && state.onCancelRender) state.onCancelRender (r.track.getId());
            return;
        }
        if (auto* lane = r.takeLaneAt (e.y + state.verticalScroll))
            if (takeLaneMouseDown (e, r, *lane)) return;
        if (auto* lane = r.autoLaneAt (e.y + state.verticalScroll))
        {
            autoLaneMouseDown (e, r, *lane);
            return;
        }
        auto b = buttonsFor (r, y);
        const auto id = r.track.getId();
        if (b.automation.contains (e.getPosition())) { toggleAutomation (r); return; }
        if (r.isBusRow)
        {
            if (b.mute.contains (e.getPosition())) editor.setMute (id, ! r.track.isMuted());
            else if (b.solo.contains (e.getPosition())) editor.setSolo (id, ! r.track.isSoloed());
            else if (! e.mods.isPopupMenu() && e.y < y + r.mainHeight) moving = { id };
            return;
        }
        if (b.takesFold.contains (e.getPosition()))
        {
            if (state.foldedTakes.count (id)) state.foldedTakes.erase (id); else state.foldedTakes.insert (id);
            state.changed();
            return;
        }
        if (b.laneSize.contains (e.getPosition()))
        {
            auto m = lockMenu (id, true);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (b.laneSize)), [this, id] (int c)
            {
                applyLockChoice (id, c);
                state.changed();
            });
            return;
        }
        if (b.tune.contains (e.getPosition()))
        {
            if (onTune) onTune (id);
            return;
        }
        if (b.filter.contains (e.getPosition()))
        {
            state.takeFilters[id] = vocal::nextFilter (state.filterFor (id));
            state.transientMessage = "Show " + vocal::filterLabel (state.takeFilters[id]) + ": hides take lanes from view only. The comp is unchanged.";
            state.changed();
            return;
        }
        if (b.monitor.contains (e.getPosition()))
        {
            juce::PopupMenu m;
            const auto mon = r.track.state[P::monitor].toString();
            m.addItem (1, "Auto: hear the input when armed and stopped, or punched in", true, mon == "auto" || mon.isEmpty());
            m.addItem (2, "On: always hear the input", true, mon == "on");
            m.addItem (3, "Off: for the interface's direct monitor", true, mon == "off");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (b.monitor)), [this, id] (int c)
            {
                if (c > 0) SongEditor (state.getDocument()).setMonitor (id, c == 1 ? "auto" : c == 2 ? "on" : "off");
            });
            return;
        }
        if (b.input.contains (e.getPosition()))
        {
            juce::StringArray labels;
            const auto ids = vocal::inputChoices (state.getTransport().getInputChannelNames(), &labels);
            juce::PopupMenu m;
            const auto current = r.track.state[P::input].toString();
            for (int i = 0; i < ids.size(); ++i) m.addItem (i + 1, labels[i], true, ids[i] == current);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (b.input)), [this, id, ids] (int c)
            {
                if (c > 0) SongEditor (state.getDocument()).setInput (id, ids[c - 1]);
            });
            return;
        }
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
            else
            {
                m.addSeparator();
                m.addSubMenu ("Track size", sizeMenu (trackSizeIds, r.mainHeight));
                if (r.hasTakes) m.addSubMenu ("Lock all take lanes to", lockMenu (id));
            }
            if (TimelineState::hasWaveforms (r.track))
            {
                const int steps = state.waveStepsFor (id);
                juce::PopupMenu wave;
                auto add = [&wave] (int itemId, const juce::String& text, Command c, bool enabled)
                {
                    juce::PopupMenu::Item i (text);
                    i.itemID = itemId;
                    i.isEnabled = enabled;
                    i.shortcutKeyDescription = bindingFor (c).keyText;
                    wave.addItem (i);
                };
                add (20, "Taller", Command::waveTaller, steps < wavezoom::maxSteps);
                add (21, "Shorter", Command::waveShorter, steps > wavezoom::minSteps);
                add (22, "Back to normal", Command::waveReset, steps != 0);
                wave.addSeparator();
                for (int s = wavezoom::minSteps; s <= wavezoom::maxSteps; s += wavezoom::stepsPerDouble)
                    wave.addItem (waveMenuBase + s, wavezoom::label (s), true, s == steps);
                m.addSubMenu ("Waveform height (picture only)", wave);
            }
            if (r.track.getType() == TrackType::instrument)
            {
                m.addSeparator();
                m.addItem (7, "Open instrument (" + trackSubtitle (r.track) + ")");
                m.addItem (8, "Change instrument (Talent Show, 808, VST3)...");
            }
            if (! r.isGroup && ! r.isBusRow)
            {
                // Spec 21
                m.addSeparator();
                juce::PopupMenu::Item ri ("Render in place...");
                ri.itemID = 5;
                ri.shortcutKeyDescription = "Ctrl+Alt+B";
                m.addItem (ri);
                if (r.track.isRender())
                {
                    const auto source = state.getDocument().getSong().findTrack (r.track.getRenderedFrom()["track"].toString());
                    m.addItem (6, source.isValid() ? "Unrender (back to " + source.getName() + ")" : juce::String ("Unrender"));
                }
            }
            m.showMenuAsync (juce::PopupMenu::Options(), [this, id, y, row = r] (int choice)
            {
                SongEditor ed (state.getDocument());
                if (choice == 5 && state.onRender)
                {
                    render::Request req;
                    req.trackId = id;
                    if (! state.range.isEmpty() && state.range.trackIds.contains (id)) { req.startTick = state.range.start; req.endTick = state.range.end; }
                    state.onRender (req, false);
                }
                if (choice == 6)
                {
                    const auto source = row.track.getRenderedFrom()["track"].toString();
                    if (auto res = ed.unrender (id); res.failed()) state.transientMessage = res.getErrorMessage();
                    else
                    {
                        state.selectedTracks = { source };
                        state.trackSizes.resetTrack (source);
                    }
                }
                if (choice == 20) state.setWaveSteps (id, state.waveStepsFor (id) + 1);
                if (choice == 21) state.setWaveSteps (id, state.waveStepsFor (id) - 1);
                if (choice == 22) state.setWaveSteps (id, 0);
                if (choice >= waveMenuBase + wavezoom::minSteps && choice <= waveMenuBase + wavezoom::maxSteps) state.setWaveSteps (id, choice - waveMenuBase);
                if (choice == 7 && state.onOpenInstrument) state.onOpenInstrument (id);
                if (choice == 8 && state.onChangeInstrument) state.onChangeInstrument (id);
                if (auto* p = presetFor (choice, trackSizeIds))
                {
                    // One of several selected tracks: they all take the size.
                    const auto ids = state.selectedTracks.contains (id) ? state.selectedTracks : juce::StringArray (id);
                    for (auto& each : ids) state.trackSizes.setTrackHeight (each, p->height);
                }
                applyLockChoice (id, choice);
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
        else if (state.selectedTracks.size() > 1 && state.selectedTracks.contains (id))
        {
            collapseTo = id;   // may be the start of dragging them all; a plain click selects this one
        }
        else
        {
            state.selectedTracks = { id };
        }
        if (e.y < y + r.mainHeight && state.selectedTracks.contains (id)) moving = state.selectedTracks;
        state.changed();
        return;
    }
    state.selectedTracks.clear();
    state.changed();
}

void TrackHeaders::mouseDrag (const juce::MouseEvent& e)
{
    if (resizing.isEmpty()) { dragHeaders (e); return; }
    if (resizingTake.isNotEmpty())
    {
        // Content coordinates: the wheel may scroll the lanes during the drag.
        const int laneHeight = resizeStartHeight + e.y + state.verticalScroll - resizeStartY;
        if (resizeAll)
        {
            juce::StringArray takes;
            for (auto& t : state.getDocument().getSong().findTrack (resizing).getTakes()) takes.add (t.getId());
            state.trackSizes.setAllLanes (resizing, takes, laneHeight);
        }
        else
            state.trackSizes.setLaneHeight (resizing, resizingTake, laneHeight);
        state.changed();
        return;
    }
    const int h = resizeStartHeight + e.y - resizeStartY;
    if (resizeAll)
        for (auto& r : state.layoutRows())
        {
            if (! r.isGroup) state.trackSizes.setTrackHeight (r.track.getId(), h);
        }
    else
        state.trackSizes.setTrackHeight (resizing, h);
    state.changed();
}

order::Drop TrackHeaders::dropAt (int mouseY) const
{
    std::vector<order::Row> rows;
    for (auto& r : state.layoutRows())
        rows.push_back ({ r.track.getId(), r.depth > 0 ? r.track.getGroupId() : juce::String(), r.isGroup, r.isBusRow,
                          r.track.getType() == TrackType::master || r.track.getBusKind() == BusKind::mix, r.y, r.height });
    return order::planDrop (rows, moving, mouseY + state.verticalScroll);
}

void TrackHeaders::dragHeaders (const juce::MouseEvent& e)
{
    if (moving.isEmpty()) return;
    if (! moveStarted)
    {
        if (std::abs (e.getDistanceFromDragStartY()) < moveThreshold) return;
        moveStarted = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    beginDragAutoRepeat (40);   // keeps scrolling while the mouse is held at the edge
    const int edge = 24, over = e.y < edge ? e.y - edge : e.y > getHeight() - edge ? e.y - (getHeight() - edge) : 0;
    if (over != 0)
    {
        const int last = juce::jmax (0, state.contentHeight() + addRowHeight + 20 - getHeight());
        state.verticalScroll = juce::jlimit (0, last, state.verticalScroll + juce::jlimit (-24, 24, over));
        state.changed();
    }
    drop = dropAt (e.y);
    repaint();
}

void TrackHeaders::mouseUp (const juce::MouseEvent& e)
{
    resizing.clear();
    resizingTake.clear();
    const auto ids = moving;
    const auto alone = collapseTo;
    const bool dragged = moveStarted;
    moving.clear();
    collapseTo.clear();
    moveStarted = false;
    if (dragged)
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);
        moving = ids;
        const auto d = dropAt (e.y);   // the rows as they are now
        moving.clear();
        if (d.valid) SongEditor (state.getDocument()).moveTracks (ids, d.targetId, d.after, d.group);
        state.changed();
    }
    else if (alone.isNotEmpty())
    {
        state.selectedTracks = { alone };
        state.changed();
    }
}

void TrackHeaders::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (auto& r : state.layoutRows())
    {
        const int y = r.y - state.verticalScroll;
        if (auto* lane = r.takeLaneAt (e.y + state.verticalScroll))
        {
            const int ly = lane->y - state.verticalScroll;
            if (takePartsFor (*lane, ly).name.contains (e.getPosition())) renameTake (r.track.getId(), lane->takeId, ly);
            return;
        }
        if (e.y >= y && e.y < y + 28) { renameTrack (r, y); return; }
        // The instrument's name under the track name: open it.
        if (r.track.getType() == TrackType::instrument && ! r.isGroup && e.y >= y + 28 && e.y < y + 42 && state.onOpenInstrument)
        {
            state.onOpenInstrument (r.track.getId());
            return;
        }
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
    namebox::focusAndSelectAll (*nameEditor);
    auto finish = [this, id = r.track.getId()] (bool commit)
    {
        if (nameEditor == nullptr) return;
        const auto text = nameEditor->getText().trim();
        if (commit && text.isNotEmpty()) SongEditor (state.getDocument()).renameTrack (id, text);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TrackHeaders> (this)] { if (sp) sp->nameEditor.reset(); });
    };
    namebox::wireCommitCancel (*nameEditor, finish);
}

void TrackHeaders::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isAltDown() && ! e.mods.isCtrlDown()) { state.scrollTrackSizes (w.deltaY, e.y); return; }
    state.verticalScroll = juce::jlimit (0, juce::jmax (0, state.contentHeight() - getHeight() + 40),
                                         state.verticalScroll - (int) (w.deltaY * 300.0f));
    state.viewChanged();
}

// ---- Automation lane headers (Spec 18) -----------------------------------------------------------

TrackHeaders::AutoParts TrackHeaders::autoPartsFor (int y) const
{
    AutoParts p;
    p.name = { 14, y + 4, getWidth() - 44, 18 };
    p.remove = { getWidth() - 26, y + 4, 18, 18 };
    p.mode = { 14, y + 25, 56, 17 };
    p.value = { 76, y + 25, getWidth() - 84, 17 };
    return p;
}

void TrackHeaders::paintAutoLane (juce::Graphics& g, const TimelineRow& r, const AutoLaneRow& l)
{
    const int y = l.y - state.verticalScroll;
    if (y > getHeight() || y + l.height < 0) return;
    auto lane = AutoLane (state.getDocument().getSong().findById (l.laneId));
    if (! lane.isValid()) return;
    g.setColour (Pal::bg().withAlpha (0.55f));
    g.fillRect (3, y, getWidth() - 3, l.height);
    g.setColour (Pal::outline());
    g.fillRect (3, y + l.height - 1, getWidth() - 3, 1);
    const ParamRef ref { r.track.getId(), lane.getParam(), lane.getInsertId() };
    auto p = autoPartsFor (y);
    // Name, with a small arrow: click to pick another parameter.
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (11.0f, true));
    g.drawText (state.paramName (ref) + juce::String (juce::CharPointer_UTF8 (" \xe2\x96\xbe")), p.name, juce::Justification::centredLeft, true);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (13.0f, true));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("\xc3\x97")), p.remove, juce::Justification::centred);
    // Mode chip: Read is quiet, writing modes are lit.
    const auto mode = lane.getMode();
    const bool writing = mode == autom::Mode::touch || mode == autom::Mode::latch || mode == autom::Mode::write;
    const auto chip = mode == autom::Mode::off ? Pal::raised() : writing ? Pal::pink() : Pal::yellow().withAlpha (0.8f);
    g.setColour (chip);
    g.fillRoundedRectangle (p.mode.toFloat(), 4.0f);
    g.setColour (mode == autom::Mode::off ? Pal::muted() : Pal::ink());
    g.setFont (lkc::Fonts::body (10.0f, true));
    g.drawText (autom::modeName (mode) + juce::String (juce::CharPointer_UTF8 (" \xe2\x96\xbe")), p.mode, juce::Justification::centred);
    // The value at the playhead.
    const double v = state.getAutomation().displayValue (ref, state.getAutomation().ownValue (ref));
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (10.0f));
    g.drawText (state.valueText (ref, v), p.value, juce::Justification::centredLeft, true);
}

bool TrackHeaders::autoLaneMouseDown (const juce::MouseEvent& e, const TimelineRow& r, const AutoLaneRow& l)
{
    const int y = l.y - state.verticalScroll;
    auto p = autoPartsFor (y);
    auto lane = AutoLane (state.getDocument().getSong().findById (l.laneId));
    if (! lane.isValid()) return false;
    const auto laneId = l.laneId;
    if (p.remove.contains (e.getPosition()))
    {
        SongEditor (state.getDocument()).removeAutoLane (laneId);
        state.changed();
        return true;
    }
    if (p.mode.contains (e.getPosition()))
    {
        juce::PopupMenu m;
        const auto mode = lane.getMode();
        const char* tips[] = { "Off: the lane is ignored", "Read: plays the lane", "Touch: writes while you hold a control",
                               "Latch: writes from your first touch until stop", "Write: writes the whole pass" };
        for (int i = 0; i < 5; ++i) m.addItem (1 + i, tips[i], true, (int) mode == i);
        m.addSeparator();
        m.addItem (10, "Set every lane on this track");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (p.mode)),
                         [this, laneId, trackId = r.track.getId(), mode] (int c)
        {
            SongEditor ed (state.getDocument());
            if (c >= 1 && c <= 5) ed.setAutoMode (laneId, (autom::Mode) (c - 1));
            if (c == 10) ed.setTrackAutoMode (trackId, mode);
            state.changed();
        });
        return true;
    }
    if (p.name.contains (e.getPosition()) || e.mods.isPopupMenu())
    {
        showParamPicker (r.track.getId(), laneId, p.name);
        return true;
    }
    return true;
}

void TrackHeaders::showParamPicker (const juce::String& trackId, const juce::String& laneId, juce::Rectangle<int> area)
{
    auto song = state.getDocument().getSong();
    auto track = song.findTrack (trackId);
    if (! track.isValid()) return;
    std::vector<ParamRef> refs;
    juce::PopupMenu m;
    auto add = [&] (juce::PopupMenu& menu, const ParamRef& ref, const juce::String& label)
    {
        refs.push_back (ref);
        const bool has = track.findAutoLane (ref.param, ref.insertId).isValid();
        menu.addItem ((int) refs.size(), label, true, has);
    };
    add (m, { trackId, autom::ParamId::fader, {} }, "Fader");
    if (track.getType() != TrackType::master)
    {
        add (m, { trackId, autom::ParamId::pan, {} }, "Pan");
        add (m, { trackId, autom::ParamId::mute, {} }, "Mute");
    }
    const auto sends = track.getStrip().getSends();
    if (! sends.empty())
    {
        juce::PopupMenu sm;
        for (auto& s : sends) add (sm, { trackId, autom::ParamId::sendPrefix + s.getId(), {} }, mixer::sendLabel (song, s));
        m.addSubMenu ("Sends", sm);
    }
    auto insertMenu = [&] (const Insert& ins, bool canBypass)
    {
        if (! ins.isValid() || ins.getType() == InsertType::duck) return;   // Duck is keyed, not automated
        juce::PopupMenu im;
        if (canBypass) add (im, { trackId, autom::ParamId::bypass, ins.getId() }, "Bypass");
        bool any = false;
        if (auto* a = state.mixerAudio())
            if (auto proc = a->findProcessor (ins.getId()))
                for (auto& ap : proc->automatableParameters())
                {
                    add (im, { trackId, ap.id, ins.getId() }, ap.name);
                    any = true;
                }
        if (! any && ins.isBuiltIn())   // no engine yet: the saved parameters
            if (auto* obj = ins.getParams().getDynamicObject())
                for (auto& prop : obj->getProperties())
                    add (im, { trackId, prop.name.toString(), ins.getId() }, prop.name.toString());
        const auto name = state.paramName ({ trackId, autom::ParamId::bypass, ins.getId() }).upToLastOccurrenceOf (":", false, false);
        m.addSubMenu (name, im);
    };
    if (track.getType() == TrackType::instrument || track.getInstrument().isValid())
    {
        m.addSeparator();
        insertMenu (track.getInstrument(), false);
    }
    const auto inserts = track.getStrip().getInserts();
    if (! inserts.empty()) m.addSeparator();
    for (auto& ins : inserts) insertMenu (ins, true);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (area)), [this, refs, laneId, trackId] (int c)
    {
        if (c <= 0 || c > (int) refs.size()) return;
        const auto& ref = refs[(size_t) c - 1];
        auto track = state.getDocument().getSong().findTrack (trackId);
        // An untouched lane (one flat point, no clips) becomes the new parameter; otherwise both stay.
        auto old = AutoLane (state.getDocument().getSong().findById (laneId));
        const bool replace = old.isValid() && ! track.findAutoLane (ref.param, ref.insertId).isValid()
                          && old.getPoints().size() <= 1 && old.getClips().empty();
        state.getDocument().beginGesture ("Pick automation parameter");
        if (replace) SongEditor (state.getDocument()).removeAutoLane (laneId);
        state.showAutomationFor (ref);
        state.getDocument().endGesture();
        state.changed();
    });
}

void TrackHeaders::toggleAutomation (const TimelineRow& r)
{
    const auto id = r.track.getId();
    if (state.shownAutomation.count (id) > 0) { state.shownAutomation.erase (id); state.changed(); return; }
    if (r.track.getAutomation().empty())
        state.showAutomationFor ({ id, autom::ParamId::fader, {} });   // a first lane: the fader
    else
        state.shownAutomation.insert (id);
    state.changed();
}

void TrackHeaders::showAddTrackMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Instrument (Talent Show)");
    m.addItem (6, "808 (gliding bass)");
    // A track playing a VST3 instrument: the scanned instruments by vendor, Recent, Search.
    enum { vstSearchId = 99, vstBase = 100 };
    juce::PopupMenu vstMenu;
    auto vst3 = pluginmenu::addVst3Items (vstMenu, true, vstBase, vstSearchId);
    m.addSubMenu ("Instrument (VST3)", vstMenu);
    m.addItem (2, "Audio");
    m.addItem (3, "Vocal (same as Add vocal booth)");
    m.addSeparator();
    m.addItem (4, "Bus");
    m.addItem (5, "FX bus");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (addButtonArea())), [this, vst3] (int id)
    {
        if (id >= vstBase && id < vstBase + (int) vst3.size()) { addVst3InstrumentTrack (vst3[(size_t) (id - vstBase)]); return; }
        if (id == vstSearchId)
        {
            auto sp = juce::Component::SafePointer<TrackHeaders> (this);
            PluginPicker::show (*this, addButtonArea(), {}, true, [sp] (const PluginChoice& c)
            {
                if (sp != nullptr && c.vst3.classId.isNotEmpty()) sp->addVst3InstrumentTrack (c.vst3);
            });
            return;
        }
        SongEditor ed (state.getDocument());
        auto song = state.getDocument().getSong();
        auto count = [&] (TrackType t) { int n = 0; for (auto& tr : song.getTracks()) if (tr.getType() == t) ++n; return n; };
        juce::String made;
        switch (id)
        {
            case 1: made = ed.addTrack (TrackType::instrument, "Instrument " + juce::String (count (TrackType::instrument) + 1)); break;
            case 2: made = ed.addTrack (TrackType::audio, "Audio " + juce::String (count (TrackType::audio) + 1)); break;
            case 6: made = ed.add808Track ("808");
                    state.transientMessage = "808 added: paint steps on its row, or double-click the row for the piano roll. Slide notes glide."; break;
            case 3: if (state.onAddVocalBooth) state.onAddVocalBooth(); return;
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
    for (size_t i = 0; i < rs.size(); ++i)
    {
        if (rs[i].isGroup) continue;
        g.setColour (colourFromHex (rs[i].track.getColour()).withAlpha (0.8f));
        for (auto& c : rs[i].lane (rs[i].laneId).getClips())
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
    state.viewChanged();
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
    state.viewChanged();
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
    // Each fills its whole area, so nothing behind it needs drawing when it redraws.
    for (juce::Component* c : { (juce::Component*) &toolbar, (juce::Component*) &ruler, (juce::Component*) &headers,
                                (juce::Component*) &canvas, (juce::Component*) &overview })
        c->setOpaque (true);
}

void TimelinePanel::syncScrollBar()
{
    const int visible = canvas.getHeight();
    const int total = state.contentHeight() + TrackHeaders::addRowHeight + 20;
    state.verticalScroll = juce::jlimit (0, juce::jmax (0, total - visible), state.verticalScroll);
    vScroll.setRangeLimits (0, juce::jmax (total, visible));
    vScroll.setCurrentRange (state.verticalScroll, visible, juce::dontSendNotification);
}

void TimelinePanel::refresh()
{
    toolbar.refresh();
    syncScrollBar();
    shownZoom = state.view.getPixelsPerTick();
    shownScroll = state.verticalScroll;
    ruler.repaint();
    headers.repaint();
    canvas.repaint();
    overview.repaint();
}

bool TimelinePanel::refreshView (bool headersToo)
{
    syncScrollBar();
    const bool zoomed = ! juce::exactlyEqual (shownZoom, state.view.getPixelsPerTick());
    if (zoomed)
    {
        toolbar.refresh();
        repaint (0, getHeight() - overviewHeight, headerWidth, overviewHeight);   // "Zoom 1/16 grid"
    }
    if (headersToo || shownScroll != state.verticalScroll) headers.repaint();
    shownZoom = state.view.getPixelsPerTick();
    shownScroll = state.verticalScroll;
    ruler.repaint();
    canvas.repaint();
    overview.repaint();
    return zoomed;
}

void TimelinePanel::scrollBarMoved (juce::ScrollBar*, double start)
{
    state.verticalScroll = (int) start;
    state.viewChanged();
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
