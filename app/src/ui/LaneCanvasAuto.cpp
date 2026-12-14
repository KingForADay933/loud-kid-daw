// LKA Campus arrangement lanes: automation lanes (Spec 18, "Drawing", "Automation clips"). AGPLv3.
//
//   Click adds a point, drag moves it (snapped; Alt for no snap), Alt-click deletes it. Dragging
//   the line between two points moves both; the dot in a segment's middle bends it. Alt-drag with
//   the Draw tool draws freehand, one point per snap step. A drag in the lane's upper half selects
//   a range; dragging inside the range moves it up or down (points are added at its edges).
//   Right-click: a range's menu (Clear, Make clip, Repeat as LFO, shapes at the snap value), a
//   segment's shape, or a clip's menu. Automation clips move by their name bar (Shift copies);
//   inside one, the same gestures edit its shape (and every linked copy's).
#include "LaneCanvas.h"
#include <cmath>

namespace campus
{
namespace
{
constexpr float grab = 6.0f, clipBar = 12.0f, inset = 5.0f;
}

// ---- Geometry ------------------------------------------------------------------------------------

LaneCanvas::AutoHit LaneCanvas::autoHitAt (juce::Point<float> p) const
{
    AutoHit h;
    const auto rs = rows();
    const int contentY = (int) p.y + state.verticalScroll;
    for (size_t i = 0; i < rs.size(); ++i)
        if (auto* l = rs[i].autoLaneAt (contentY))
        {
            AutoLane lane (state.getDocument().getSong().findById (l->laneId));
            if (! lane.isValid()) return h;
            h.row = (int) i;
            h.laneId = l->laneId;
            h.ref = { rs[i].track.getId(), lane.getParam(), lane.getInsertId() };
            h.area = { 0.0f, (float) (l->y - state.verticalScroll), (float) getWidth(), (float) l->height };
            return h;
        }
    return h;
}

LaneCanvas::AutoHit LaneCanvas::autoHitForLane (const juce::String& laneId) const
{
    const auto rs = rows();
    for (size_t i = 0; i < rs.size(); ++i)
        for (auto& l : rs[i].autoLanes)
            if (l.laneId == laneId)
                return autoHitAt ({ 1.0f, (float) (l.y - state.verticalScroll + 1) });
    return {};
}

float LaneCanvas::autoY (const AutoHit& h, double norm) const
{
    const float top = h.area.getY() + inset, bottom = h.area.getBottom() - inset;
    return bottom - (float) juce::jlimit (0.0, 1.0, norm) * (bottom - top);
}

double LaneCanvas::autoNormAt (const AutoHit& h, float y) const
{
    const float top = h.area.getY() + inset, bottom = h.area.getBottom() - inset;
    return juce::jlimit (0.0, 1.0, (double) ((bottom - y) / juce::jmax (1.0f, bottom - top)));
}

LaneCanvas::AutoTarget LaneCanvas::autoTargetAt (const AutoHit& h, double tick) const
{
    AutoTarget t;
    AutoLane lane (state.getDocument().getSong().findById (h.laneId));
    for (auto& c : lane.getClips())
        if (tick >= (double) c.getStart() && tick < (double) c.getEnd())
        {
            t.clipId = c.getId();
            t.offset = (double) c.getStart();
            t.points = c.getPoints();
            return t;
        }
    t.points = lane.getPoints();
    return t;
}

void LaneCanvas::writeAutoTarget (const AutoHit& h, const AutoTarget& t, const juce::String& what)
{
    SongEditor ed (state.getDocument());
    if (t.clipId.isNotEmpty()) ed.setAutoClipShape (t.clipId, t.points);
    else ed.setAutoPoints (h.laneId, t.points, what);
}

// ---- Drawing -------------------------------------------------------------------------------------

void LaneCanvas::drawAutoLanes (juce::Graphics& g)
{
    const auto rs = rows();
    for (auto& r : rs)
    {
        const int y = r.y - state.verticalScroll;
        if (y > getHeight() || y + r.height < 0) continue;
        if (r.isBusRow)
        {
            g.setColour (Pal::surface().withAlpha (0.35f));
            g.fillRect (0, y, getWidth(), r.mainHeight - 1);
            g.setColour (Pal::muted().withAlpha (0.7f));
            g.setFont (lkc::Fonts::body (11.0f));
            g.drawText (r.track.getAutomation().empty() ? "Bus row: automation only. Click A on its header to add a lane."
                                                        : "Bus row: automation only",
                        8, y, getWidth() - 16, r.mainHeight - 1, juce::Justification::centredLeft, true);
        }
        for (auto& l : r.autoLanes)
        {
            const int ly = l.y - state.verticalScroll;
            if (ly > getHeight() || ly + l.height < 0) continue;
            auto h = autoHitAt ({ 1.0f, (float) ly + 1.0f });
            if (h.isValid()) drawAutoLane (g, h);
        }
    }
}

void LaneCanvas::drawAutoLane (juce::Graphics& g, const AutoHit& h)
{
    auto song = state.getDocument().getSong();
    AutoLane lane (song.findById (h.laneId));
    auto track = song.findTrack (h.ref.trackId);
    const auto colour = colourFromHex (track.getColour());
    const auto range = state.rangeOf (h.ref);
    const auto data = lane.read (range);
    const auto& view = state.view;
    const bool off = lane.getMode() == autom::Mode::off || song.isAutomationSuspended();

    g.setColour (Pal::bg().interpolatedWith (Pal::surface(), 0.35f));
    g.fillRect (h.area.withTrimmedBottom (1.0f));
    g.setColour (Pal::outline().withAlpha (0.5f));
    g.fillRect (h.area.getX(), autoY (h, range.toNorm (range.def)), h.area.getWidth(), 1.0f);   // the default value, faint

    // Selected range
    if (state.autoSel.laneId == h.laneId && state.autoSel.hasRange())
    {
        const float x0 = (float) view.tickToX ((double) state.autoSel.start), x1 = (float) view.tickToX ((double) state.autoSel.end);
        g.setColour (Pal::yellow().withAlpha (0.14f));
        g.fillRect (x0, h.area.getY(), x1 - x0, h.area.getHeight() - 1.0f);
        g.setColour (Pal::yellow().withAlpha (0.7f));
        g.fillRect (x0, h.area.getY(), 1.0f, h.area.getHeight() - 1.0f);
        g.fillRect (x1, h.area.getY(), 1.0f, h.area.getHeight() - 1.0f);
    }

    // Automation clips
    for (auto& c : lane.getClips())
    {
        const float x0 = (float) view.tickToX ((double) c.getStart()), x1 = (float) view.tickToX ((double) c.getEnd());
        if (x1 < 0 || x0 > (float) getWidth()) continue;
        auto cr = juce::Rectangle<float> (x0, h.area.getY() + 1.0f, x1 - x0, h.area.getHeight() - 3.0f);
        const bool sel = state.autoSel.clipId == c.getId();
        g.setColour (colour.withAlpha (0.16f));
        g.fillRoundedRectangle (cr, 4.0f);
        g.setColour (sel ? Pal::yellow() : colour.withAlpha (0.8f));
        g.drawRoundedRectangle (cr.reduced (0.5f), 4.0f, sel ? 1.5f : 1.0f);
        auto bar = cr.removeFromTop (clipBar);
        g.setColour (colour.withAlpha (0.45f));
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (9.5f, true));
        juce::String label = c.getLfo().on ? "LFO " + autom::waveName (c.getLfo().wave) : juce::String ("Clip");
        if (c.getLink().isNotEmpty()) label << "  (linked)";
        g.drawText (label, bar.reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
    }

    // The line: the clips' shapes inside them, the points elsewhere.
    juce::Path line;
    const double own = state.getAutomation().ownValue (h.ref);
    bool started = false;
    const int x0 = juce::jmax (0, (int) view.tickToX (0.0));
    for (int x = x0; x <= getWidth(); x += 2)
    {
        double v = autom::valueAt (data, view.xToTick ((double) x));
        if (std::isnan (v)) v = own;
        const float y = autoY (h, range.toNorm (v));
        if (! started) { line.startNewSubPath ((float) x, y); started = true; }
        else line.lineTo ((float) x, y);
    }
    const bool hasData = lane.hasData();
    g.setColour ((off || ! hasData) ? Pal::muted().withAlpha (0.6f) : colour.brighter (0.2f));
    g.strokePath (line, juce::PathStrokeType (hasData ? 1.6f : 1.0f));

    // Points and curve dots, of the lane and of each clip's shape
    auto drawPoints = [&] (const autom::Points& pts, double offset, bool dim)
    {
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const float px = (float) view.tickToX (pts[i].tick + offset);
            if (px < -8 || px > (float) getWidth() + 8) continue;
            const float py = autoY (h, range.toNorm (pts[i].value));
            g.setColour (dim ? Pal::muted() : Pal::text());
            g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
            g.setColour (colour);
            g.drawEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f, 1.2f);
            if (i + 1 < pts.size() && pts[i].shape == autom::Shape::linear && ! range.isToggle()
                && ! juce::approximatelyEqual (pts[i].value, pts[i + 1].value))
            {
                const double mid = 0.5 * (pts[i].tick + pts[i + 1].tick);
                const float mx = (float) view.tickToX (mid + offset);
                if (std::abs (mx - px) > 14.0f)
                {
                    const float my = autoY (h, range.toNorm (autom::valueAt (pts, mid)));
                    g.setColour (Pal::yellow().withAlpha (dim ? 0.4f : 0.85f));
                    g.drawEllipse (mx - 3.0f, my - 3.0f, 6.0f, 6.0f, 1.2f);
                }
            }
        }
    };
    drawPoints (data.points, 0.0, ! data.clips.empty() && false);
    for (auto& c : data.clips)
        if (! c.lfo.on) drawPoints (c.points, c.start, false);

    // Hover readout
    if (autoHoverText.isNotEmpty() && h.area.contains (autoHoverPos))
    {
        auto box = juce::Rectangle<float> (autoHoverPos.x + 10.0f, h.area.getY() + 3.0f, 92.0f, 15.0f);
        if (box.getRight() > (float) getWidth()) box.setX (autoHoverPos.x - 102.0f);
        g.setColour (Pal::raised().withAlpha (0.95f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (Pal::text());
        g.setFont (lkc::Fonts::body (10.0f, true));
        g.drawText (autoHoverText, box, juce::Justification::centred, true);
    }
}

// ---- Mouse ---------------------------------------------------------------------------------------

bool LaneCanvas::autoHover (juce::Point<float> p, const juce::ModifierKeys& mods, juce::MouseCursor& cursor, juce::String& help)
{
    auto h = autoHitAt (p);
    const auto oldText = autoHoverText;
    autoHoverText.clear();
    if (! h.isValid())
    {
        if (oldText.isNotEmpty()) repaint();
        return false;
    }
    const auto tick = state.view.xToTick (p.x);
    const auto range = state.rangeOf (h.ref);
    AutoLane lane (state.getDocument().getSong().findById (h.laneId));
    double v = autom::valueAt (lane.read (range), tick);
    if (std::isnan (v)) v = state.getAutomation().ownValue (h.ref);
    autoHoverText = state.valueText (h.ref, v);
    autoHoverPos = p;
    repaint();
    const auto t = autoTargetAt (h, tick);
    const double pxPerTick = state.view.getPixelsPerTick();
    const int near = autom::pointNear (t.points, tick - t.offset, grab / pxPerTick);
    if (p.y < h.area.getY() + clipBar + 1 && t.clipId.isNotEmpty())
    {
        cursor = juce::MouseCursor::DraggingHandCursor;
        help = "Automation clip: drag to move it, Shift-drag to copy it, right-click for Make unique, Repeat as LFO, Delete.";
    }
    else if (near >= 0)
    {
        cursor = juce::MouseCursor::UpDownLeftRightResizeCursor;
        help = "Point: drag to move it (Alt: no snap). Alt-click deletes it.";
    }
    else if (mods.isAltDown() && state.tools.getActive() == Tool::draw)
    {
        cursor = juce::MouseCursor::CrosshairCursor;
        help = "Alt-drag: draw freehand, one point per snap step.";
    }
    else
    {
        cursor = juce::MouseCursor::CrosshairCursor;
        help = "Automation (" + state.paramName (h.ref) + ", " + autom::modeName (lane.getMode())
             + "): click adds a point, drag in the upper half selects a range, right-click a range or segment for shapes.";
    }
    return true;
}

bool LaneCanvas::autoMouseDown (const juce::MouseEvent& e)
{
    auto h = autoHitAt (e.position);
    autoDrag = AutoDrag::none;
    if (! h.isValid()) return false;
    autoEdit = h;
    auto& doc = state.getDocument();
    const double tick = state.view.xToTick (e.position.x);
    const double pxPerTick = state.view.getPixelsPerTick();
    const auto range = state.rangeOf (h.ref);
    auto t = autoTargetAt (h, tick);
    autoAtDown = t;
    state.selectedTracks = { h.ref.trackId };

    const bool inRange = state.autoSel.laneId == h.laneId && state.autoSel.hasRange()
                         && tick >= (double) state.autoSel.start && tick <= (double) state.autoSel.end;

    if (e.mods.isPopupMenu())
    {
        if (inRange) { showAutoRangeMenu (h); return true; }
        if (t.clipId.isNotEmpty() && e.position.y < h.area.getY() + clipBar + 1) { showAutoClipMenu (h, t.clipId); return true; }
        if (const int seg = autom::segmentAt (t.points, tick - t.offset); seg >= 0) { showAutoSegmentMenu (h, t, seg); return true; }
        if (t.clipId.isNotEmpty()) { showAutoClipMenu (h, t.clipId); return true; }
        showAutoLaneMenu (h);
        return true;
    }

    // Clip name bar: move (Shift: copy)
    if (t.clipId.isNotEmpty() && e.position.y < h.area.getY() + clipBar + 1)
    {
        state.autoSel = { h.laneId, 0, 0, t.clipId };
        autoClipStartAtDown = AutoClip (doc.getSong().findById (t.clipId)).getStart();
        autoDrag = e.mods.isShiftDown() ? AutoDrag::clipCopy : AutoDrag::clipMove;
        if (autoDrag == AutoDrag::clipMove) doc.beginGesture ("Move automation clip");
        state.changed();
        return true;
    }

    const int near = autom::pointNear (t.points, tick - t.offset, grab / pxPerTick);
    if (near >= 0 && e.mods.isAltDown() && ! (state.tools.getActive() == Tool::draw && e.mods.isAltDown() && false))
    {
        t.points.erase (t.points.begin() + near);
        writeAutoTarget (h, t, "Delete automation point");
        return true;
    }
    if (near >= 0)
    {
        autoDrag = AutoDrag::point;
        autoIndex = near;
        doc.beginGesture ("Move automation point");
        return true;
    }
    // Curve dot
    for (int i = 0; i + 1 < (int) t.points.size(); ++i)
    {
        const auto& a = t.points[(size_t) i];
        const auto& b = t.points[(size_t) i + 1];
        if (a.shape != autom::Shape::linear || range.isToggle() || juce::approximatelyEqual (a.value, b.value)) continue;
        const double mid = 0.5 * (a.tick + b.tick);
        const float mx = (float) state.view.tickToX (mid + t.offset);
        const float my = autoY (h, range.toNorm (autom::valueAt (t.points, mid)));
        if (e.position.getDistanceFrom ({ mx, my }) <= grab)
        {
            autoDrag = AutoDrag::curve;
            autoIndex = i;
            autoCurveAtDown = a.curve;
            doc.beginGesture ("Bend automation");
            return true;
        }
    }
    if (state.tools.getActive() == Tool::draw && e.mods.isAltDown())
    {
        autoDrag = AutoDrag::freehand;
        freehand.clear();
        doc.beginGesture ("Draw automation");
        return true;
    }
    if (inRange)
    {
        autoDrag = AutoDrag::rangeMove;
        autoNormAtDown = autoNormAt (h, e.position.y);
        doc.beginGesture ("Move automation range");
        return true;
    }
    // On the line between two points: moves both.
    if (const int seg = autom::segmentAt (t.points, tick - t.offset); seg >= 0)
    {
        const double v = autom::valueAt (t.points, tick - t.offset, range.isToggle());
        if (std::abs (autoY (h, range.toNorm (v)) - e.position.y) <= 4.0f)
        {
            autoDrag = AutoDrag::line;
            autoIndex = seg;
            autoNormAtDown = autoNormAt (h, e.position.y);
            doc.beginGesture ("Move automation segment");
            return true;
        }
    }
    // Empty: a click adds a point; a drag in the upper half selects a range, in the lower half
    // places a point and drags it.
    state.autoSel = { h.laneId, 0, 0, {} };
    autoDrag = e.position.y < h.area.getCentreY() ? AutoDrag::range : AutoDrag::newPoint;
    state.changed();
    return true;
}

bool LaneCanvas::autoMouseDrag (const juce::MouseEvent& e)
{
    if (autoDrag == AutoDrag::none) return false;
    const auto& h = autoEdit;
    const auto range = state.rangeOf (h.ref);
    const bool alt = e.mods.isAltDown();
    const double tick = state.view.xToTick (e.position.x);
    const auto snapped = (double) state.snapTick ((juce::int64) std::llround (tick), alt);
    auto t = autoAtDown;
    auto& doc = state.getDocument();
    switch (autoDrag)
    {
        case AutoDrag::newPoint:
        {
            if (e.getDistanceFromDragStart() < 3) return true;
            const auto at = (double) state.snapTick ((juce::int64) std::llround (state.view.xToTick (downPos.x)), alt);
            doc.beginGesture ("Add automation point");
            autoIndex = autom::addPoint (t.points, at - t.offset, range.fromNorm (autoNormAt (h, downPos.y)), range.isToggle());
            if (range.isToggle()) t.points[(size_t) autoIndex].shape = autom::Shape::hold;
            autoAtDown = t;
            autoDrag = AutoDrag::point;
            [[fallthrough]];
        }
        case AutoDrag::point:
        {
            if (autoIndex < 0 || autoIndex >= (int) t.points.size()) return true;
            auto& pt = t.points[(size_t) autoIndex];
            double nt = snapped - t.offset;
            // Points keep their order: a point stays between its neighbours.
            const double lo = autoIndex > 0 ? t.points[(size_t) autoIndex - 1].tick + 1 : 0.0;
            const double hi = autoIndex + 1 < (int) t.points.size() ? t.points[(size_t) autoIndex + 1].tick - 1 : 1.0e15;
            if (t.clipId.isNotEmpty()) nt = juce::jlimit (0.0, AutoClip (doc.getSong().findById (t.clipId)).getLength() * 1.0, nt);
            pt.tick = juce::jlimit (lo, juce::jmax (lo, hi), nt);
            pt.value = range.fromNorm (autoNormAt (h, e.position.y));
            writeAutoTarget (h, t, "Move automation point");
            autoHoverText = state.valueText (h.ref, pt.value);
            autoHoverPos = e.position;
            return true;
        }
        case AutoDrag::curve:
        {
            auto& a = t.points[(size_t) autoIndex];
            const bool up = t.points[(size_t) autoIndex + 1].value > a.value;
            const double d = (downPos.y - e.position.y) / 60.0;
            a.curve = juce::jlimit (-1.0, 1.0, autoCurveAtDown + (up ? d : -d));
            writeAutoTarget (h, t, "Bend automation");
            return true;
        }
        case AutoDrag::line:
        {
            const double d = autoNormAt (h, e.position.y) - autoNormAtDown;
            for (int k : { autoIndex, autoIndex + 1 })
            {
                auto& pt = t.points[(size_t) k];
                pt.value = range.fromNorm (range.toNorm (autoAtDown.points[(size_t) k].value) + d);
            }
            writeAutoTarget (h, t, "Move automation segment");
            return true;
        }
        case AutoDrag::range:
        {
            const auto a = state.snapTick ((juce::int64) std::llround (state.view.xToTick (downPos.x)), alt);
            const auto b = state.snapTick ((juce::int64) std::llround (tick), alt);
            state.autoSel = { h.laneId, juce::jmax<juce::int64> (0, juce::jmin (a, b)), juce::jmax (a, b), {} };
            repaint();
            return true;
        }
        case AutoDrag::rangeMove:
        {
            const double d = autoNormAt (h, e.position.y) - autoNormAtDown;
            auto lane = AutoLane (doc.getSong().findById (h.laneId));
            auto pts = autoAtDown.clipId.isEmpty() ? autoAtDown.points : lane.getPoints();
            if (pts.empty()) pts.push_back ({ 0.0, state.getAutomation().ownValue (h.ref) });
            const double ramp = (double) state.map().ticksPerBar() / 64.0;   // short edges
            autom::raiseRange (pts, (double) state.autoSel.start, (double) state.autoSel.end, d, range, ramp);
            SongEditor (doc).setAutoPoints (h.laneId, pts, "Move automation range");
            autoHoverText = (d >= 0 ? "+" : "") + juce::String (d * 100.0, 0) + " %";
            autoHoverPos = e.position;
            return true;
        }
        case AutoDrag::clipMove:
        {
            const auto delta = state.snapTick ((juce::int64) std::llround (tick - state.view.xToTick (downPos.x)), alt);
            auto c = AutoClip (doc.getSong().findById (state.autoSel.clipId));
            if (c.isValid())
                SongEditor (doc).setAutoClipBounds (c.getId(), juce::jmax<juce::int64> (0, autoClipStartAtDown + delta), c.getLength());
            return true;
        }
        case AutoDrag::clipCopy:
            repaint();
            return true;
        case AutoDrag::freehand:
        {
            const auto grid = state.gridTicks();
            const auto cell = SnapSetting::floorTo ((juce::int64) std::llround (tick), grid);
            freehand[cell] = range.fromNorm (autoNormAt (h, e.position.y));
            auto lanePts = AutoLane (doc.getSong().findById (h.laneId)).getPoints();
            auto pts = autoAtDown.clipId.isEmpty() ? autoAtDown.points : lanePts;
            const double from = (double) freehand.begin()->first, to = (double) freehand.rbegin()->first;
            if (! pts.empty() && to > from) autom::clearRange (pts, from, to, range.isToggle());
            for (auto& [ft, fv] : freehand)
            {
                const int i = autom::addPoint (pts, (double) ft, fv, range.isToggle());
                if (range.isToggle() && i >= 0) pts[(size_t) i].shape = autom::Shape::hold;
            }
            SongEditor (doc).setAutoPoints (h.laneId, pts, "Draw automation");
            return true;
        }
        case AutoDrag::none: break;
    }
    return true;
}

bool LaneCanvas::autoMouseUp (const juce::MouseEvent& e)
{
    if (autoDrag == AutoDrag::none) return false;
    auto& doc = state.getDocument();
    const auto h = autoEdit;
    const auto range = state.rangeOf (h.ref);
    if (autoDrag == AutoDrag::newPoint)
    {
        // A click: a point where it was clicked.
        auto t = autoAtDown;
        const auto at = (double) state.snapTick ((juce::int64) std::llround (state.view.xToTick (e.position.x)), e.mods.isAltDown());
        const int i = autom::addPoint (t.points, at - t.offset, range.fromNorm (autoNormAt (h, e.position.y)), range.isToggle());
        if (range.isToggle() && i >= 0) t.points[(size_t) i].shape = autom::Shape::hold;
        writeAutoTarget (h, t, "Add automation point");
        state.autoSel = {};
    }
    else if (autoDrag == AutoDrag::range && ! e.mouseWasDraggedSinceMouseDown())
    {
        auto t = autoAtDown;
        const auto at = (double) state.snapTick ((juce::int64) std::llround (state.view.xToTick (e.position.x)), e.mods.isAltDown());
        const int i = autom::addPoint (t.points, at - t.offset, range.fromNorm (autoNormAt (h, e.position.y)), range.isToggle());
        if (range.isToggle() && i >= 0) t.points[(size_t) i].shape = autom::Shape::hold;
        writeAutoTarget (h, t, "Add automation point");
        state.autoSel = {};
    }
    else if (autoDrag == AutoDrag::clipCopy && e.mouseWasDraggedSinceMouseDown())
    {
        const auto delta = state.snapTick ((juce::int64) std::llround (state.view.xToTick (e.position.x) - state.view.xToTick (downPos.x)), e.mods.isAltDown());
        const auto id = SongEditor (doc).duplicateAutoClip (state.autoSel.clipId, juce::jmax<juce::int64> (0, autoClipStartAtDown + delta));
        if (id.isEmpty()) state.transientMessage = "Automation clips cannot overlap: the copy needs empty space on the lane.";
        else state.autoSel.clipId = id;
    }
    if (doc.isInGesture()) doc.endGesture();
    autoDrag = AutoDrag::none;
    state.changed();
    return true;
}

bool LaneCanvas::autoDoubleClick (const juce::MouseEvent& e)
{
    auto h = autoHitAt (e.position);
    if (! h.isValid()) return false;
    // Double-click a point: back to the parameter's default value.
    const double tick = state.view.xToTick (e.position.x);
    auto t = autoTargetAt (h, tick);
    const int near = autom::pointNear (t.points, tick - t.offset, grab / state.view.getPixelsPerTick());
    if (near >= 0)
    {
        t.points[(size_t) near].value = state.rangeOf (h.ref).def;
        writeAutoTarget (h, t, "Reset automation point");
    }
    return true;
}

// ---- Menus ---------------------------------------------------------------------------------------

void LaneCanvas::showAutoRangeMenu (const AutoHit& h)
{
    juce::PopupMenu m, shapes;
    m.addItem (1, "Clear");
    m.addItem (2, "Make clip");
    m.addItem (3, "Repeat as LFO");
    const autom::RangeShape all[] { autom::RangeShape::rampUp, autom::RangeShape::rampDown, autom::RangeShape::hold, autom::RangeShape::stairs,
                                    autom::RangeShape::pulse, autom::RangeShape::sine, autom::RangeShape::square };
    for (int i = 0; i < 7; ++i) shapes.addItem (10 + i, autom::rangeShapeName (all[i]));
    m.addSubMenu ("Draw shape (at the snap value)", shapes);
    const auto sel = state.autoSel;
    m.showMenuAsync (juce::PopupMenu::Options(), [this, h, sel, all] (int r)
    {
        if (r == 0) return;
        auto& doc = state.getDocument();
        SongEditor ed (doc);
        const auto range = state.rangeOf (h.ref);
        auto lane = AutoLane (doc.getSong().findById (h.laneId));
        auto pts = lane.getPoints();
        if (pts.empty()) pts.push_back ({ 0.0, range.round (state.getAutomation().ownValue (h.ref)) });
        if (r == 1)
        {
            autom::clearRange (pts, (double) sel.start, (double) sel.end, range.isToggle());
            ed.setAutoPoints (h.laneId, pts, "Clear automation");
        }
        else if (r == 2 || r == 3)
        {
            doc.beginGesture (r == 2 ? "Make automation clip" : "Repeat as LFO");
            ed.setAutoPoints (h.laneId, pts);
            const auto id = ed.makeAutoClip (h.laneId, sel.start, sel.end);
            if (id.isNotEmpty() && r == 3)
            {
                autom::Lfo lfo;
                lfo.on = true;
                lfo.rateTicks = (double) state.gridTicks();
                lfo.depth = 0.5;
                ed.setAutoClipLfo (id, lfo);
            }
            doc.endGesture();
            if (id.isEmpty()) state.transientMessage = "An automation clip is already in that range.";
            else state.autoSel = { h.laneId, 0, 0, id };
        }
        else if (r >= 10)
        {
            // Between the lowest and highest the range reaches now (or around a flat line).
            double lo = 1.0, hi = 0.0;
            for (auto t = sel.start; t <= sel.end; t += juce::jmax<juce::int64> (1, (sel.end - sel.start) / 64))
            {
                const double n = range.toNorm (autom::valueAt (pts, (double) t, range.isToggle()));
                lo = juce::jmin (lo, n); hi = juce::jmax (hi, n);
            }
            if (range.isToggle()) { lo = 0.0; hi = 1.0; }
            else if (hi - lo < 0.1) { const double c = 0.5 * (lo + hi); lo = juce::jmax (0.0, c - 0.25); hi = juce::jmin (1.0, c + 0.25); }
            autom::drawRangeShape (pts, (double) sel.start, (double) sel.end, all[r - 10], (double) state.gridTicks(), lo, hi, range);
            ed.setAutoPoints (h.laneId, pts, autom::rangeShapeName (all[r - 10]));
        }
        state.changed();
    });
}

void LaneCanvas::showAutoSegmentMenu (const AutoHit& h, const AutoTarget& t, int segment)
{
    juce::PopupMenu m;
    const auto current = t.points[(size_t) segment].shape;
    for (int i = 0; i < autom::numShapes; ++i)
        m.addItem (1 + i, autom::shapeName ((autom::Shape) i), true, current == (autom::Shape) i);
    m.addSeparator();
    m.addItem (20, "Delete both points");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, h, target = t, segment] (int r)
    {
        if (r == 0) return;
        auto t = target;
        if (r == 20)
        {
            t.points.erase (t.points.begin() + segment, t.points.begin() + segment + 2);
            writeAutoTarget (h, t, "Delete automation points");
            return;
        }
        t.points[(size_t) segment].shape = (autom::Shape) (r - 1);
        if (t.points[(size_t) segment].shape != autom::Shape::linear) t.points[(size_t) segment].curve = 0;
        writeAutoTarget (h, t, "Segment shape");
    });
}

void LaneCanvas::showAutoClipMenu (const AutoHit& h, const juce::String& clipId)
{
    auto clip = AutoClip (state.getDocument().getSong().findById (clipId));
    if (! clip.isValid()) return;
    state.autoSel = { h.laneId, 0, 0, clipId };
    state.changed();
    const auto lfo = clip.getLfo();
    juce::PopupMenu m, lfoMenu, rates, waves, depths;
    lfoMenu.addItem (1, "Repeat as LFO", true, lfo.on);
    const auto rateList = autom::lfoRates();
    for (int i = 0; i < (int) rateList.size(); ++i)
        rates.addItem (100 + i, rateList[(size_t) i].first, true, std::abs (rateList[(size_t) i].second - lfo.rateTicks) < 0.5);
    for (int i = 0; i < 5; ++i) waves.addItem (200 + i, autom::waveName ((autom::Wave) i), true, lfo.wave == (autom::Wave) i);
    for (int i = 1; i <= 4; ++i) depths.addItem (300 + i, juce::String (i * 25) + " %", true, std::abs (lfo.depth - i * 0.25) < 0.01);
    lfoMenu.addSubMenu ("Rate", rates);
    lfoMenu.addSubMenu ("Shape", waves);
    lfoMenu.addSubMenu ("Depth", depths);
    lfoMenu.addItem (2, "Phase: start half a cycle later", true, lfo.phase >= 0.5);
    m.addSubMenu ("LFO", lfoMenu);
    m.addItem (3, "Make unique", clip.getLink().isNotEmpty());
    m.addItem (4, "Duplicate (Ctrl+D)");
    m.addSeparator();
    m.addItem (5, "Delete clip");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, clipId, lfo, rateList] (int r)
    {
        if (r == 0) return;
        SongEditor ed (state.getDocument());
        auto l = lfo;
        if (r == 1) { l.on = ! l.on; ed.setAutoClipLfo (clipId, l); }
        else if (r == 2) { l.phase = l.phase >= 0.5 ? 0.0 : 0.5; ed.setAutoClipLfo (clipId, l); }
        else if (r == 3) ed.makeAutoClipUnique (clipId);
        else if (r == 4)
        {
            auto c = AutoClip (state.getDocument().getSong().findById (clipId));
            const auto id = ed.duplicateAutoClip (clipId, c.getEnd());
            if (id.isEmpty()) state.transientMessage = "Automation clips cannot overlap: there is no room right after this one.";
            else state.autoSel.clipId = id;
        }
        else if (r == 5) { ed.removeAutoClip (clipId); state.autoSel = {}; }
        else if (r >= 100 && r < 200) { l.on = true; l.rateTicks = rateList[(size_t) (r - 100)].second; ed.setAutoClipLfo (clipId, l); }
        else if (r >= 200 && r < 300) { l.on = true; l.wave = (autom::Wave) (r - 200); ed.setAutoClipLfo (clipId, l); }
        else if (r >= 300) { l.on = true; l.depth = (r - 300) * 0.25; ed.setAutoClipLfo (clipId, l); }
        state.changed();
    });
}

void LaneCanvas::showAutoLaneMenu (const AutoHit& h)
{
    auto lane = AutoLane (state.getDocument().getSong().findById (h.laneId));
    juce::PopupMenu m, modes;
    for (int i = 0; i < 5; ++i)
        modes.addItem (10 + i, autom::modeName ((autom::Mode) i), true, lane.getMode() == (autom::Mode) i);
    m.addSubMenu ("Mode", modes);
    m.addItem (1, "Clear lane", lane.hasData());
    m.addItem (2, "Remove lane");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, h] (int r)
    {
        SongEditor ed (state.getDocument());
        if (r >= 10) ed.setAutoMode (h.laneId, (autom::Mode) (r - 10));
        else if (r == 1)
        {
            state.getDocument().beginGesture ("Clear automation lane");
            ed.setAutoPoints (h.laneId, {});
            for (auto& c : AutoLane (state.getDocument().getSong().findById (h.laneId)).getClips()) ed.removeAutoClip (c.getId());
            state.getDocument().endGesture();
        }
        else if (r == 2) ed.removeAutoLane (h.laneId);
        state.changed();
    });
}
} // namespace campus
