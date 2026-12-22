// LKA Campus arrangement lanes: clip gain line and clip FX marks (Spec 17). AGPLv3.
//
//   View > Clip gain line (Ctrl+Shift+Minus) shows the line on audio clips. With it on, the upper
//   half of a clip edits the line in the Draw and Smart tools: click adds a point, drag moves it,
//   Alt-click deletes it, the dot in the middle of a segment bends it, and dragging inside a
//   Ctrl-drag range moves the whole range up or down (points are added at its edges).
//   On a Vocal track's comp lane, editing the line edits the take clip playing there.
//   The readout in a clip's top-left corner is its overall gain: drag it up or down, double-click
//   resets it to 0 dB. A clip with clip FX shows an "FX" badge; comp FX ranges show as a bar
//   along the comp lane's top edge.
#include "LaneCanvas.h"
#include "ClipGain.h"
#include <cmath>

namespace campus
{
namespace
{
constexpr float pointGrab = 6.0f, readoutW = 58.0f, readoutH = 14.0f;
constexpr double dbPerPixel = 0.2;

juce::Rectangle<float> bodyOf (juce::Rectangle<float> clipRect, bool take)
{
    return clipRect.withTrimmedTop (take ? 13.0f : 16.0f).withTrimmedBottom (2.0f);
}
} // namespace

// ---- Geometry ------------------------------------------------------------------------------------

LaneCanvas::GainTarget LaneCanvas::gainTargetFor (const Clip& c, juce::Rectangle<float> area) const
{
    GainTarget t;
    if (! c.isValid() || c.getKind() != ClipKind::audio) return t;
    t.clipId = c.getId();
    t.area = area;
    t.startSamples = c.getStartSamples (state.map());
    t.offset = c.getOffset();
    t.length = c.getLength();
    return t;
}

float LaneCanvas::gainX (const GainTarget& t, juce::int64 fileSample) const
{
    const auto map = state.map();
    return (float) state.view.tickToX ((double) map.samplesToTicks (t.startSamples + (fileSample - t.offset)));
}

juce::int64 LaneCanvas::gainFileAt (const GainTarget& t, float x) const
{
    const auto s = state.map().ticksToSamples ((juce::int64) std::llround (state.view.xToTick ((double) x)));
    return juce::jlimit (t.offset, t.offset + juce::jmax<juce::int64> (0, t.length - 1), t.offset + (s - t.startSamples));
}

float LaneCanvas::gainY (const GainTarget& t, double db) const
{
    return t.area.getBottom() - (float) clipgain::dbToFrac (db) * t.area.getHeight();
}

double LaneCanvas::gainDbAt (const GainTarget& t, float y) const
{
    return gain::clampDb (clipgain::fracToDb ((double) (t.area.getBottom() - y) / juce::jmax (1.0f, t.area.getHeight())));
}

LaneCanvas::GainTarget LaneCanvas::compGainTargetAt (const TimelineRow& row, juce::Point<float> p) const
{
    const auto map = state.map();
    const auto pos = map.ticksToSamples (juce::jmax<juce::int64> (0, tickAt (p.x)));
    const auto comp = row.track.getComp();
    const int si = Comp::segmentAt (comp, pos);
    if (si < 0 || comp[(size_t) si].take.isEmpty()) return {};
    const auto& seg = comp[(size_t) si];
    auto clip = Take (state.getDocument().getSong().findById (seg.take)).clipAt (pos);
    if (! clip.isValid()) return {};
    auto area = clipRect (row, map.samplesToTicks (seg.start), map.samplesToTicks (seg.end())).withTrimmedTop (14.0f).withTrimmedBottom (2.0f);
    return gainTargetFor (clip, area);
}

LaneCanvas::GainTarget LaneCanvas::gainTargetAt (juce::Point<float> p) const
{
    const auto tool = state.tools.getActive();
    if (! state.showGainLine || ! (tool == Tool::draw || tool == Tool::smart)) return {};
    auto hit = hitTestClip (p);
    if (hit.isValid())
    {
        Clip c (hit.clip);
        if (c.getKind() != ClipKind::audio || (hit.take && hit.inNameBar (p))) return {};
        bool curveIn = false; // the fades' own handles come first where they cross the line
        if (zoneOf (hit, p) != ClipZone::upperHalf || hitsCurveDot (hit, p, curveIn)) return {};
        auto t = gainTargetFor (c, bodyOf (hit.rect, hit.take));
        return p.y >= t.area.getY() ? t : GainTarget {};
    }
    auto rs = rows();
    const int ri = rowIndexAtY (rs, p.y);
    if (ri < 0) return {};
    const auto& row = rs[(size_t) ri];
    const int contentY = (int) p.y + state.verticalScroll;
    if (row.isGroup || row.track.getType() != TrackType::vocal || contentY >= row.y + row.mainHeight) return {};
    auto t = compGainTargetAt (row, p);
    if (! t.isValid() || p.y < t.area.getY() || p.y > t.area.getCentreY()) return {};
    return t;
}

juce::Rectangle<float> LaneCanvas::readoutRect (juce::Rectangle<float> clipRect, bool take) const
{
    auto body = bodyOf (clipRect, take);
    return { body.getX() + 3.0f, body.getY() + 1.0f, juce::jmin (readoutW, juce::jmax (0.0f, clipRect.getWidth() - 6.0f)), readoutH };
}

bool LaneCanvas::readoutHit (juce::Point<float> p, juce::String& clipId) const
{
    auto hit = hitTestClip (p);
    if (! hit.isValid()) return false;
    Clip c (hit.clip);
    if (c.getKind() != ClipKind::audio) return false;
    const bool shown = state.showGainLine || std::abs (c.getGainDb()) >= 0.05;
    if (! shown || hit.rect.getWidth() < readoutW + 10.0f) return false;
    if (! readoutRect (hit.rect, hit.take).contains (p)) return false;
    clipId = c.getId();
    return true;
}

juce::String LaneCanvas::fxRangeAt (const TimelineRow& row, juce::Point<float> p) const
{
    if (row.track.getType() != TrackType::vocal) return {};
    const auto pos = state.map().ticksToSamples (juce::jmax<juce::int64> (0, tickAt (p.x)));
    for (auto& r : row.track.getFxRanges())
        if (pos >= r.getStart() && pos < r.getEnd()) return r.getId();
    return {};
}

// ---- Painting ------------------------------------------------------------------------------------

void LaneCanvas::drawGainLine (juce::Graphics& g, const Clip& c, const GainTarget& t)
{
    const auto line = gain::fromVar (c.getGainLine());
    const float x0 = juce::jmax (t.area.getX(), gainX (t, t.offset)), x1 = juce::jmin (t.area.getRight(), gainX (t, t.offset + t.length));
    if (x1 <= x0) return;
    juce::Path path;
    for (float x = x0;; x += 2.0f)
    {
        const float xx = juce::jmin (x, x1);
        const float y = gainY (t, gain::valueAt (line, (double) gainFileAt (t, xx)));
        if (xx == x0) path.startNewSubPath (xx, y); else path.lineTo (xx, y);
        if (xx >= x1) break;
    }
    g.setColour (Pal::ink().withAlpha (line.empty() ? 0.45f : 0.85f));
    if (line.empty())
    {
        const float dashes[] { 4.0f, 3.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, path, dashes, 2);
        g.fillPath (dashed);
        return;
    }
    g.strokePath (path, juce::PathStrokeType (1.5f));
    for (size_t i = 0; i < line.size(); ++i)
    {
        const float px = gainX (t, line[i].pos), py = gainY (t, line[i].db);
        if (px < x0 - 4 || px > x1 + 4) continue;
        auto sq = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ px, py });
        g.setColour (Pal::text());
        g.fillRect (sq);
        g.setColour (Pal::ink());
        g.drawRect (sq, 1.0f);
        // The curve dot in the middle of each segment wide enough to grab.
        if (i + 1 < line.size())
        {
            const float nx = gainX (t, line[i + 1].pos);
            if (nx - px >= 16.0f)
            {
                const auto mid = (line[i].pos + line[i + 1].pos) / 2;
                const float my = gainY (t, gain::valueAt (line, (double) mid));
                const float mx = gainX (t, mid);
                g.setColour (Pal::text().withAlpha (0.9f));
                g.fillEllipse (mx - 3.0f, my - 3.0f, 6.0f, 6.0f);
                g.setColour (Pal::ink());
                g.drawEllipse (mx - 3.0f, my - 3.0f, 6.0f, 6.0f, 1.0f);
            }
        }
    }
}

void LaneCanvas::drawGainReadout (juce::Graphics& g, const Clip& c, juce::Rectangle<float> clipRect, bool take)
{
    if (c.getKind() != ClipKind::audio || clipRect.getWidth() < readoutW + 10.0f) return;
    if (! state.showGainLine && std::abs (c.getGainDb()) < 0.05) return;
    auto r = readoutRect (clipRect, take);
    g.setColour (Pal::ink().withAlpha (0.55f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Pal::text());
    g.setFont (lkc::Fonts::body (10.0f, true));
    g.drawText (clipgain::readout (c.getGainDb()), r, juce::Justification::centred, false);
}

void LaneCanvas::drawFxBadge (juce::Graphics& g, juce::Rectangle<float> clipRect)
{
    if (clipRect.getWidth() < 40.0f) return;
    auto r = juce::Rectangle<float> (clipRect.getRight() - 24.0f, clipRect.getY() + 2.0f, 20.0f, 11.0f);
    g.setColour (Pal::violet());
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Pal::ink());
    g.setFont (lkc::Fonts::body (9.0f, true));
    g.drawText ("FX", r, juce::Justification::centred, false);
}

void LaneCanvas::drawCompGainAndFx (juce::Graphics& g, const Track& track, const TimelineRow& row)
{
    auto song = state.getDocument().getSong();
    const auto map = state.map();
    if (state.showGainLine)
        for (auto& seg : track.getComp())
        {
            if (seg.take.isEmpty()) continue;
            auto segRect = clipRect (row, map.samplesToTicks (seg.start), map.samplesToTicks (seg.end()));
            for (auto& c : Take (song.findById (seg.take)).getClips())
            {
                if (c.getKind() != ClipKind::audio || c.isMuted()) continue;
                const auto a = juce::jmax (seg.start, c.getStart()), b = juce::jmin (seg.end(), c.getStart() + c.getLength());
                if (b <= a) continue;
                auto piece = clipRect (row, map.samplesToTicks (a), map.samplesToTicks (b)).getIntersection (segRect);
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (piece.toNearestInt());
                drawGainLine (g, c, gainTargetFor (c, segRect.withTrimmedTop (14.0f).withTrimmedBottom (2.0f)));
            }
        }
    // Comp FX ranges: a bar along the lane's top edge (Spec 17).
    for (auto& r : track.getFxRanges())
    {
        auto bar = clipRect (row, map.samplesToTicks (r.getStart()), map.samplesToTicks (r.getEnd()));
        bar = bar.withHeight (4.0f).translated (0.0f, -2.0f);
        g.setColour (Pal::text()); // light on any take colour
        g.fillRoundedRectangle (bar, 2.0f);
        if (bar.getWidth() >= 26.0f)
        {
            auto tag = juce::Rectangle<float> (bar.getX(), bar.getY(), 20.0f, 11.0f);
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (Pal::ink());
            g.setFont (lkc::Fonts::body (9.0f, true));
            g.drawText ("FX", tag, juce::Justification::centred, false);
        }
    }
}

// ---- Mouse ---------------------------------------------------------------------------------------

bool LaneCanvas::gainHover (juce::Point<float> p, const juce::ModifierKeys& mods, juce::MouseCursor& cursor, juce::String& help)
{
    if (mods.isCtrlDown()) return false;
    juce::String id;
    if (readoutHit (p, id))
    {
        cursor = juce::MouseCursor::UpDownResizeCursor;
        help = "Clip gain: drag up or down. Double-click resets it to 0 dB. Ctrl+Shift+Up / Down nudge 1 dB.";
        return true;
    }
    // The FX bar on a comp lane opens its strip.
    auto rs = rows();
    const int ri = rowIndexAtY (rs, p.y);
    if (ri >= 0 && ! rs[(size_t) ri].isGroup)
    {
        const auto& row = rs[(size_t) ri];
        const auto top = clipRect (row, 0, 1).getY();
        if (p.y < top + 5.0f && fxRangeAt (row, p).isNotEmpty())
        {
            cursor = juce::MouseCursor::PointingHandCursor;
            help = "Clip FX on this stretch of the comp: click to open them. Whichever take plays here goes through them.";
            return true;
        }
    }
    auto t = gainTargetAt (p);
    if (! t.isValid()) return false;
    cursor = juce::MouseCursor::CrosshairCursor;
    help = "Gain line: click adds a point, drag moves one, Alt-click deletes, the middle dot bends a segment."
           " Drag inside a Ctrl-drag range to move the whole range.";
    return true;
}

bool LaneCanvas::gainMouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isCtrlDown() || e.mods.isPopupMenu() || e.mods.isMiddleButtonDown()) return false;
    auto& doc = state.getDocument();
    auto song = doc.getSong();
    juce::String id;
    if (readoutHit (e.position, id))
    {
        drag = Drag::gainReadout;
        gainEdit = {};
        gainEdit.clipId = id;
        gainDbAtDown = Clip (song.findById (id)).getGainDb();
        doc.beginGesture ("Clip gain");
        return true;
    }
    {
        auto rs = rows();
        const int ri = rowIndexAtY (rs, e.position.y);
        if (ri >= 0 && ! rs[(size_t) ri].isGroup)
        {
            const auto& row = rs[(size_t) ri];
            const auto rangeId = fxRangeAt (row, e.position);
            if (rangeId.isNotEmpty() && e.position.y < clipRect (row, 0, 1).getY() + 5.0f)
            {
                openClipFx (rangeId, e.position);
                return true;
            }
        }
    }
    auto t = gainTargetAt (e.position);
    if (! t.isValid()) return false;
    Clip c (song.findById (t.clipId));
    const auto tick = tickAt (e.position.x);
    const auto rs = rows();
    const int ri = rowIndexAtY (rs, e.position.y);
    const auto trackId = ri >= 0 ? rs[(size_t) ri].track.getId() : juce::String();

    // Inside a Ctrl-drag range: move the whole range up or down (the Pro Tools gesture).
    if (! state.range.isEmpty() && state.range.trackIds.contains (trackId) && tick >= state.range.start && tick < state.range.end)
    {
        drag = Drag::gainRange;
        gainEdit = t;
        gainRangeTrack = trackId;
        rangeOriginals.clear();
        for (auto& rc : clipgain::audioClipsIn (song, { state.range.start, state.range.end, { trackId } }))
            rangeOriginals[rc.getId()] = gain::fromVar (rc.getGainLine());
        doc.beginGesture ("Clip gain");
        return true;
    }

    auto line = gain::fromVar (c.getGainLine());
    gainEdit = t;
    // A point under the mouse?
    int idx = -1;
    for (size_t i = 0; i < line.size(); ++i)
        if (e.position.getDistanceFrom ({ gainX (t, line[i].pos), gainY (t, line[i].db) }) <= pointGrab) idx = (int) i;
    if (idx >= 0 && e.mods.isAltDown())
    {
        line.erase (line.begin() + idx);
        SongEditor (doc).setClipGainLine (t.clipId, gain::toVar (line));
        state.changed();
        drag = Drag::none;
        return true;
    }
    if (idx < 0)
    {
        // The curve dot of a segment?
        for (size_t i = 0; i + 1 < line.size(); ++i)
        {
            const float px = gainX (t, line[i].pos), nx = gainX (t, line[i + 1].pos);
            if (nx - px < 16.0f) continue;
            const auto mid = (line[i].pos + line[i + 1].pos) / 2;
            if (e.position.getDistanceFrom ({ gainX (t, mid), gainY (t, gain::valueAt (line, (double) mid)) }) <= pointGrab)
            {
                if (e.mods.isAltDown())
                {
                    line[i].curve = 0.0;
                    SongEditor (doc).setClipGainLine (t.clipId, gain::toVar (line));
                    state.changed();
                    return true;
                }
                drag = Drag::gainCurve;
                gainIndex = (int) i;
                gainLineAtDown = line;
                doc.beginGesture ("Clip gain");
                return true;
            }
        }
    }
    if (e.mods.isAltDown()) return true; // Alt-click off a point: nothing to delete
    doc.beginGesture ("Clip gain");
    if (idx < 0)
    {
        // A new point. On a clip with no line yet, the ends hold 0 dB so only this part moves.
        if (line.empty())
        {
            line.push_back ({ t.offset, 0.0, 0.0 });
            line.push_back ({ t.offset + juce::jmax<juce::int64> (0, t.length - 1), 0.0, 0.0 });
        }
        idx = gain::addPoint (line, gainFileAt (t, e.position.x), gainDbAt (t, e.position.y));
        SongEditor (doc).setClipGainLine (t.clipId, gain::toVar (line));
        line = gain::fromVar (Clip (song.findById (t.clipId)).getGainLine());
    }
    drag = Drag::gainPoint;
    gainIndex = idx;
    gainLineAtDown = line;
    state.changed();
    return true;
}

bool LaneCanvas::gainMouseDrag (const juce::MouseEvent& e)
{
    auto& doc = state.getDocument();
    auto song = doc.getSong();
    SongEditor ed (doc);
    const float dy = downPos.y - e.position.y;
    switch (drag)
    {
        case Drag::gainReadout:
        {
            const double step = e.mods.isShiftDown() ? 0.05 : dbPerPixel;
            ed.setClipGain (gainEdit.clipId, gain::clampDb (gainDbAtDown + dy * step));
            state.transientMessage = "Clip gain " + clipgain::readout (Clip (song.findById (gainEdit.clipId)).getGainDb());
            state.changed();
            return true;
        }
        case Drag::gainPoint:
        {
            auto line = gainLineAtDown;
            if (! juce::isPositiveAndBelow (gainIndex, (int) line.size())) return true;
            auto& pt = line[(size_t) gainIndex];
            const auto lo = gainIndex > 0 ? line[(size_t) gainIndex - 1].pos + 1 : gainEdit.offset;
            const auto hi = gainIndex + 1 < (int) line.size() ? line[(size_t) gainIndex + 1].pos - 1
                                                              : gainEdit.offset + juce::jmax<juce::int64> (0, gainEdit.length - 1);
            pt.pos = juce::jlimit (lo, juce::jmax (lo, hi), gainFileAt (gainEdit, e.position.x));
            pt.db = gainDbAt (gainEdit, e.position.y);
            ed.setClipGainLine (gainEdit.clipId, gain::toVar (line));
            state.transientMessage = "Gain point " + clipgain::readout (pt.db);
            state.changed();
            return true;
        }
        case Drag::gainCurve:
        {
            auto line = gainLineAtDown;
            if (! juce::isPositiveAndBelow (gainIndex, (int) line.size() - 1)) return true;
            // Up bends the segment towards its higher end.
            const bool rising = line[(size_t) gainIndex + 1].db >= line[(size_t) gainIndex].db;
            const double amount = (double) dy / 60.0 * (rising ? 1.0 : -1.0);
            line[(size_t) gainIndex].curve = juce::jlimit (-1.0, 1.0, gainLineAtDown[(size_t) gainIndex].curve + amount);
            ed.setClipGainLine (gainEdit.clipId, gain::toVar (line));
            state.changed();
            return true;
        }
        case Drag::gainRange:
        {
            // Each step starts from the lines as they were at mouse-down, so the range moves by
            // exactly the distance dragged (one undo step for the whole drag).
            const double delta = std::round (dy * dbPerPixel * 10.0) / 10.0;
            const auto map = state.map();
            const auto a = map.ticksToSamples (state.range.start), b = map.ticksToSamples (state.range.end);
            const auto ramp = (juce::int64) (0.01 * song.getSampleRate());
            for (auto& [cid, original] : rangeOriginals)
            {
                Clip c (song.findById (cid));
                if (! c.isValid()) continue;
                const auto s = c.getStartSamples (map);
                const auto from = c.getOffset() + juce::jmax<juce::int64> (0, a - s);
                const auto to = c.getOffset() + juce::jmin (c.getLength(), b - s);
                auto line = original;
                if (to > from && std::abs (delta) >= 0.05) gain::raiseRange (line, from, to, delta, ramp);
                ed.setClipGainLine (cid, gain::toVar (line));
            }
            state.transientMessage = "Range gain " + clipgain::readout (delta);
            state.changed();
            return true;
        }
        default: return false;
    }
}

bool LaneCanvas::gainMouseUp (const juce::MouseEvent&)
{
    if (drag != Drag::gainReadout && drag != Drag::gainPoint && drag != Drag::gainCurve && drag != Drag::gainRange)
        return false;
    auto& doc = state.getDocument();
    if (doc.isInGesture()) doc.endGesture();
    drag = Drag::none;
    gainIndex = -1;
    state.changed();
    return true;
}

bool LaneCanvas::gainDoubleClick (const juce::MouseEvent& e)
{
    juce::String id;
    if (! readoutHit (e.position, id)) return false;
    SongEditor (state.getDocument()).setClipGain (id, 0.0);
    state.changed();
    return true;
}

// ---- Menus ---------------------------------------------------------------------------------------

void LaneCanvas::openClipFx (const juce::String& ownerId, juce::Point<float> at)
{
    if (onOpenClipFx)
        onOpenClipFx (ownerId, localAreaToGlobal (juce::Rectangle<float> (12.0f, 12.0f).withCentre (at).toNearestInt()));
}

void LaneCanvas::showCompMenu (const TimelineRow& row, juce::Point<float> p)
{
    const auto trackId = row.track.getId();
    const auto map = state.map();
    const auto pos = map.ticksToSamples (juce::jmax<juce::int64> (0, tickAt (p.x)));
    const auto tick = tickAt (p.x);
    const bool inRange = ! state.range.isEmpty() && state.range.trackIds.contains (trackId) && tick >= state.range.start && tick < state.range.end;
    const auto existing = fxRangeAt (row, p);
    const auto comp = row.track.getComp();
    const int seg = Comp::segmentAt (comp, pos);

    juce::PopupMenu m;
    m.addSectionHeader (row.track.getName() + " comp");
    m.addItem (1, existing.isNotEmpty() ? "Clip FX..." : (inRange ? "Clip FX on the selected range..." : "Clip FX on this comp segment..."),
               existing.isNotEmpty() || inRange || seg >= 0);
    if (existing.isNotEmpty()) m.addItem (2, "Remove these clip FX");
    m.addSeparator();
    m.addItem (3, inRange ? "Clear clip gain in the range" : "Clear clip gain on this take clip", inRange || compGainTargetAt (row, p).isValid());
    m.addItem (4, "Show clip gain line", true, state.showGainLine);
    // Spec 21: the comp as it plays, over the range (or the segment clicked, else the whole comp).
    m.addSeparator();
    m.addItem (5, inRange ? "Render the range in place..." : (seg >= 0 ? "Render this comp segment in place..." : "Render the comp in place..."), ! comp.empty());
    m.addItem (6, inRange ? "Consolidate the range" : "Consolidate this comp segment", inRange || seg >= 0);
    auto sp = juce::Component::SafePointer<LaneCanvas> (this);
    const auto target = compGainTargetAt (row, p);
    m.showMenuAsync (juce::PopupMenu::Options(), [this, sp, trackId, existing, inRange, seg, comp, target, p] (int id)
    {
        if (sp == nullptr) return;
        auto& doc = state.getDocument();
        SongEditor ed (doc);
        const auto map = state.map();
        switch (id)
        {
            case 1:
            {
                auto owner = existing;
                if (owner.isEmpty())
                {
                    juce::int64 a = 0, b = 0;
                    if (inRange) { a = map.ticksToSamples (state.range.start); b = map.ticksToSamples (state.range.end); }
                    else if (seg >= 0) { a = comp[(size_t) seg].start; b = comp[(size_t) seg].end(); }
                    owner = ed.addFxRange (trackId, a, b - a);
                }
                if (owner.isNotEmpty()) openClipFx (owner, p);
                break;
            }
            case 2: ed.removeFxRange (existing); break;
            case 3:
                if (inRange)
                {
                    // The line inside the range back to 0 dB on every take clip there.
                    ScopedCommand cmd (doc, "Clear clip gain");
                    for (auto& c : clipgain::audioClipsIn (doc.getSong(), { state.range.start, state.range.end, { trackId } }))
                    {
                        const auto s = c.getStartSamples (map);
                        const auto from = c.getOffset() + juce::jmax<juce::int64> (0, map.ticksToSamples (state.range.start) - s);
                        const auto to = c.getOffset() + juce::jmin (c.getLength(), map.ticksToSamples (state.range.end) - s);
                        auto line = gain::fromVar (c.getGainLine());
                        if (line.empty() || to <= from) continue;
                        const auto ramp = (juce::int64) (0.01 * doc.getSong().getSampleRate());
                        const double before = gain::valueAt (line, (double) (from - ramp)), after = gain::valueAt (line, (double) (to - 1 + ramp));
                        gain::Line kept;
                        for (auto& pt : line) if (pt.pos < from - ramp || pt.pos > to - 1 + ramp) kept.push_back (pt);
                        if (from > 0) kept.push_back ({ juce::jmax<juce::int64> (0, from - ramp), before, 0.0 });
                        kept.push_back ({ from, 0.0, 0.0 });
                        kept.push_back ({ to - 1, 0.0, 0.0 });
                        kept.push_back ({ to - 1 + ramp, after, 0.0 });
                        gain::normalise (kept);
                        ed.setClipGainLine (c.getId(), gain::toVar (kept));
                    }
                }
                else if (target.isValid())
                    ed.clearClipGain ({ target.clipId });
                break;
            case 4: state.showGainLine = ! state.showGainLine; break;
            case 5: case 6:
            {
                render::Request r;
                r.trackId = trackId;
                if (inRange) { r.startTick = state.range.start; r.endTick = state.range.end; }
                else if (seg >= 0) { r.startTick = map.samplesToTicks (comp[(size_t) seg].start); r.endTick = map.samplesToTicks (comp[(size_t) seg].end()); }
                if (state.onRender) state.onRender (r, id == 6);
                break;
            }
            default: break;
        }
        state.changed();
    });
}
} // namespace campus
