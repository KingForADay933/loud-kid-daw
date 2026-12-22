// LKA Campus arrangement lanes. AGPLv3.
#include "LaneCanvas.h"
#include "AudioImport.h"
#include "ClipGain.h"
#include "StarterKit.h"
#include <cmath>

namespace campus
{
namespace
{
constexpr float clipInset = 3.0f;

juce::MouseCursor makeToolCursor (int toolIndex)
{
    juce::Image img (juce::Image::ARGB, 24, 24, true);
    {
        juce::Graphics g (img);
        auto p = Icons::tool (toolIndex);
        auto t = p.getTransformToScaleToFit (juce::Rectangle<float> (6, 6, 16, 16), true);
        juce::Path outline;
        juce::PathStrokeType (2.5f).createStrokedPath (outline, p, t);
        g.setColour (juce::Colours::black);
        g.fillPath (outline);
        g.setColour (juce::Colours::white);
        g.fillPath (p, t);
        // small arrow tip at the hotspot
        juce::Path tip;
        tip.addTriangle (0, 0, 7, 2, 2, 7);
        g.setColour (juce::Colours::black);
        g.strokePath (tip, juce::PathStrokeType (1.5f));
        g.setColour (juce::Colours::white);
        g.fillPath (tip);
    }
    return juce::MouseCursor (img, 0, 0);
}

int toolIndex (Tool t)
{
    for (int i = 0; i < (int) std::size (allTools); ++i)
        if (allTools[i] == t) return i;
    return 0;
}

double fadeGain (double t, double curve)
{
    // Drawing only: curve -1 (slow) .. 0 (linear) .. 1 (fast). The engine owns the real law.
    return std::pow (juce::jlimit (0.0, 1.0, t), std::pow (4.0, -curve));
}

juce::String sourceName (const Song& song, const Clip& c)
{
    if (c.getKind() == ClipKind::pattern) return song.findPattern (c.getSource()).getName();
    auto a = song.findAudioFile (c.getSource());
    return juce::File::createFileWithoutCheckingPath (a.getFile()).getFileNameWithoutExtension();
}
} // namespace

LaneCanvas::LaneCanvas (TimelineState& s, WaveformCache& w) : state (s), waveforms (w)
{
    for (int i = 0; i < (int) toolCursors.size(); ++i)
        toolCursors[(size_t) i] = makeToolCursor (i);
    setWantsKeyboardFocus (false);
    getProperties().set ("help", helpFor (Tool::draw));
}

// ---- Geometry ----------------------------------------------------------------------------------

int LaneCanvas::rowIndexAtY (const std::vector<TimelineRow>& rs, float y) const
{
    const int contentY = (int) y + state.verticalScroll;
    for (size_t i = 0; i < rs.size(); ++i)
        if (contentY >= rs[i].y && contentY < rs[i].y + rs[i].height) return (int) i;
    return -1;
}

juce::Rectangle<float> LaneCanvas::clipRect (const TimelineRow& r, juce::int64 start, juce::int64 end) const
{
    const float x0 = (float) state.view.tickToX ((double) start);
    const float x1 = (float) state.view.tickToX ((double) end);
    const float y = (float) (r.y - state.verticalScroll) + clipInset;
    return { x0, y, juce::jmax (2.0f, x1 - x0), (float) r.mainHeight - 2.0f * clipInset - 1.0f };
}

std::vector<LaneCanvas::Slot> LaneCanvas::slotsOf (const std::vector<TimelineRow>& rs) const
{
    std::vector<Slot> out;
    for (size_t i = 0; i < rs.size(); ++i)
    {
        const auto& r = rs[i];
        if (r.isGroup || r.laneId.isEmpty()) continue;
        out.push_back ({ (int) i, r.laneId, r.y, r.mainHeight, false });
        for (auto& l : r.takeLanes)
            out.push_back ({ (int) i, l.takeId, l.y, l.height, true });
    }
    return out;
}

int LaneCanvas::slotIndexAtY (const std::vector<Slot>& slots, float y) const
{
    const int contentY = (int) y + state.verticalScroll;
    for (size_t i = 0; i < slots.size(); ++i)
        if (contentY >= slots[i].y && contentY < slots[i].y + slots[i].height) return (int) i;
    return -1;
}

int LaneCanvas::slotOfLane (const std::vector<Slot>& slots, const juce::String& laneId) const
{
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].laneId == laneId) return (int) i;
    return -1;
}

juce::Rectangle<float> LaneCanvas::slotRect (const std::vector<TimelineRow>& rs, const Slot& slot, juce::int64 start, juce::int64 end) const
{
    if (! slot.take) return clipRect (rs[(size_t) slot.row], start, end);
    const float x0 = (float) state.view.tickToX ((double) start);
    const float x1 = (float) state.view.tickToX ((double) end);
    const float y = (float) (slot.y - state.verticalScroll) + 2.0f;
    return { x0, y, juce::jmax (2.0f, x1 - x0), (float) slot.height - 5.0f };
}

LaneCanvas::Hit LaneCanvas::hitTestClip (juce::Point<float> p) const
{
    Hit h;
    auto rs = rows();
    const int ri = rowIndexAtY (rs, p.y);
    if (ri < 0 || rs[(size_t) ri].noClips()) return h;
    h.row = ri;
    const auto slots = slotsOf (rs);
    const int si = slotIndexAtY (slots, p.y);
    if (si < 0) return h;
    h.slot = si;
    h.take = slots[(size_t) si].take;
    const auto map = state.map();
    auto lane = Lane (state.getDocument().getSong().findById (slots[(size_t) si].laneId));
    auto clips = lane.getClips();
    // Later clips draw on top, so test from the end.
    for (auto it = clips.rbegin(); it != clips.rend(); ++it)
    {
        const auto span = spanOf (*it, map);
        auto rect = slotRect (rs, slots[(size_t) si], span.start, span.end);
        if (rect.contains (p))
        {
            h.clip = it->state;
            h.rect = rect;
            return h;
        }
    }
    return h;
}

FadeWidths LaneCanvas::fadeWidths (const Clip& c) const
{
    const auto map = state.map();
    auto width = [&] (const Fade& f)
    {
        return f.isValid() ? (float) (map.samplesToTicks (f.getLength()) * state.view.getPixelsPerTick()) : 0.0f;
    };
    return { width (c.getFadeIn()), width (c.getFadeOut()) };
}

ClipZone LaneCanvas::zoneOf (const Hit& h, juce::Point<float> p) const
{
    const Clip c (h.clip);
    return c.getKind() == ClipKind::audio ? zoneAt (h.rect, p, fadeWidths (c)) : zoneAt (h.rect, p, false);
}

bool LaneCanvas::hitsCurveDot (const Hit& h, juce::Point<float> p, bool& isFadeIn) const
{
    if (! h.isValid()) return false;
    Clip c (h.clip);
    if (c.getKind() != ClipKind::audio) return false;
    const auto map = state.map();
    for (int side = 0; side < 2; ++side)
    {
        auto f = side == 0 ? c.getFadeIn() : c.getFadeOut();
        if (! f.isValid() || f.getLength() <= 0) continue;
        const float w = (float) (map.samplesToTicks (f.getLength()) * state.view.getPixelsPerTick());
        if (w < 14.0f) continue;
        const float g = (float) fadeGain (0.5, f.getCurve());
        const float x = side == 0 ? h.rect.getX() + w * 0.5f : h.rect.getRight() - w * 0.5f;
        const float y = h.rect.getBottom() - g * h.rect.getHeight();
        if (p.getDistanceFrom ({ x, y }) <= 6.0f)
        {
            isFadeIn = side == 0;
            return true;
        }
    }
    return false;
}

// ---- Painting ----------------------------------------------------------------------------------

void LaneCanvas::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg());
    auto song = state.getDocument().getSong();
    const auto map = state.map();
    const auto& view = state.view;
    const auto rs = rows();
    const int w = getWidth();

    // Lanes and the grid
    const auto grid = state.gridTicks();
    const auto bar = map.ticksPerBar();
    const auto first = SnapSetting::floorTo (view.visibleStart(), grid);
    for (auto& r : rs)
    {
        const int y = r.y - state.verticalScroll;
        if (y > getHeight() || y + r.height < 0) continue;
        if (r.isGroup)
        {
            g.setColour (Pal::surface().withAlpha (0.6f));
            g.fillRect (0, y, w, r.height);
        }
        g.setColour (Pal::outline());
        g.fillRect (0, y + r.height - 1, w, 1);
        if (r.mainHeight != r.height) g.fillRect (0, y + r.mainHeight - 1, w, 1);
    }
    const int contentBottom = juce::jmin (getHeight(), state.contentHeight() - state.verticalScroll);
    for (auto t = first; t <= view.visibleEnd(); t += grid)
    {
        const int x = (int) std::floor (view.tickToX ((double) t));
        g.setColour (t % bar == 0 ? juce::Colour (0xff2a2a2a) : Pal::laneGrid());
        g.fillRect (x, 0, 1, contentBottom);
    }

    // Loop range (faint) and the Ctrl-drag range
    auto loop = state.getDocument().getTree().getChildWithName (NodeType::Loop);
    if (loop.isValid() && (bool) loop[P::enabled])
    {
        const float x0 = (float) view.tickToX ((double) (juce::int64) loop[P::start]);
        const float x1 = (float) view.tickToX ((double) (juce::int64) loop[P::end]);
        g.setColour (Pal::yellow().withAlpha (0.04f));
        g.fillRect (x0, 0.0f, x1 - x0, (float) contentBottom);
    }
    // Punch markers' range (Spec 8), faint pink while punch is on
    auto punch = state.getDocument().getTree().getChildWithName (NodeType::Punch);
    if (punch.isValid() && (bool) punch[P::enabled])
    {
        const float x0 = (float) view.tickToX ((double) (juce::int64) punch[P::start]);
        const float x1 = (float) view.tickToX ((double) (juce::int64) punch[P::end]);
        g.setColour (Pal::pink().withAlpha (0.06f));
        g.fillRect (x0, 0.0f, x1 - x0, (float) contentBottom);
        g.setColour (Pal::pink().withAlpha (0.5f));
        g.fillRect (x0, 0.0f, 1.0f, (float) contentBottom);
        g.fillRect (x1, 0.0f, 1.0f, (float) contentBottom);
    }
    // How many clips play each pattern (drawClip marks the shared ones): counted once per paint.
    patternUses.clear();
    for (auto& t : song.getTracks())
        if (t.getType() == TrackType::instrument)
            for (auto& lane : t.getLanes())
                for (auto& c : lane.getClips())
                    if (c.getKind() == ClipKind::pattern) ++patternUses[c.getSource()];

    // Clips, on every lane: a track's own lane and each take lane (format 3: take lanes hold clips)
    bool anyClip = false;
    for (auto& r : rs)
    {
        const int y = r.y - state.verticalScroll;
        if (r.isGroup || y > getHeight() || y + r.height < 0) continue;
        if (r.track.getType() == TrackType::vocal) { drawComp (g, r.track, r); drawCompGainAndFx (g, r.track, r); drawTakeLanes (g, r); }
    }
    const auto slots = slotsOf (rs);
    for (auto& slot : slots)
    {
        const int y = slot.y - state.verticalScroll;
        if (y > getHeight() || y + slot.height < 0) continue;
        const auto& r = rs[(size_t) slot.row];
        const auto lane = r.lane (slot.laneId);
        Take take (slot.take ? lane.state : juce::ValueTree());
        for (auto& c : lane.getClips())
        {
            anyClip = true;
            auto it = previews.find (c.getId());
            if (drag == Drag::move && it != previews.end()) continue; // drawn where it is going, below
            const auto span = spanOf (c, map);
            if (span.end < view.visibleStart() || span.start > view.visibleEnd()) continue;
            const bool editing = it != previews.end() && drag != Drag::copy;
            drawClip (g, c, r, slotRect (rs, slot, editing ? it->second.start : span.start, editing ? it->second.end : span.end),
                      editing ? &it->second : nullptr, false, slot.take ? &take : nullptr);
        }
    }
    for (auto& r : rs)
        if (! r.isGroup && r.track.getType() == TrackType::vocal) drawSwipePreview (g, r);
    // Clips being moved, and copies being made, draw on their target lane.
    if (drag == Drag::move || drag == Drag::copy)
        for (auto& [id, pv] : previews)
        {
            if (pv.row < 0 || pv.row >= (int) slots.size()) continue;
            Clip c (state.getEdits().findClip (id));
            if (! c.isValid()) continue;
            const auto& slot = slots[(size_t) pv.row];
            Take take (slot.take ? song.findById (slot.laneId) : juce::ValueTree());
            drawClip (g, c, rs[(size_t) slot.row], slotRect (rs, slot, pv.start, pv.end), &pv, drag == Drag::copy,
                      slot.take ? &take : nullptr);
        }

    // Automation lanes under each track, and the bus/master rows (Spec 18)
    drawAutoLanes (g);

    // The Ctrl-drag range, over the clips so it reads on them
    if (! state.range.isEmpty())
    {
        const float x0 = (float) view.tickToX ((double) state.range.start);
        const float x1 = (float) view.tickToX ((double) state.range.end);
        for (auto& r : rs)
            if (state.range.trackIds.contains (r.track.getId()))
            {
                g.setColour (Pal::text().withAlpha (0.22f));
                g.fillRect (x0, (float) (r.y - state.verticalScroll), x1 - x0, (float) r.height - 1.0f);
            }
        g.setColour (Pal::text().withAlpha (0.9f));
        g.fillRect (x0, 0.0f, 1.0f, (float) contentBottom);
        g.fillRect (x1, 0.0f, 1.0f, (float) contentBottom);
    }

    // Drop target from the browser
    if (dropTick >= 0 && dropRow >= 0 && dropRow < (int) rs.size())
    {
        auto r = clipRect (rs[(size_t) dropRow], dropTick, dropTick + map.ticksPerBar());
        g.setColour (Pal::yellow().withAlpha (0.25f));
        g.fillRoundedRectangle (r, 6.0f);
    }

    // Empty song hint
    if (! anyClip && drag == Drag::none)
    {
        g.setColour (Pal::muted());
        g.setFont (lkc::Fonts::body (13.0f));
        g.drawFittedText ("Click a lane with Draw (P) to place Beat 1, or drag a sound or pattern from the browser.",
                          getLocalBounds().withTrimmedTop (juce::jmin (getHeight() - 40, contentBottom + 20)).withHeight (40).reduced (20, 0),
                          juce::Justification::centredTop, 2);
    }

    // Box select, slice line, zoom box
    if (drag == Drag::box || drag == Drag::zoomBox)
    {
        g.setColour (Pal::yellow().withAlpha (0.12f));
        g.fillRect (dragRect);
        g.setColour (Pal::yellow());
        g.drawRect (dragRect, 1.0f);
    }
    if (drag == Drag::slice)
    {
        g.setColour (Pal::pink());
        g.drawLine ({ downPos, lastPos }, 2.0f);
    }

    // Playhead
    const float px = (float) view.tickToX ((double) state.playheadTick());
    if (px >= -2 && px <= (float) w + 2)
    {
        g.setColour (Pal::yellow());
        g.fillRect (px - 0.75f, 0.0f, 1.5f, (float) getHeight());
    }
}

void LaneCanvas::drawClip (juce::Graphics& g, const Clip& c, const TimelineRow& row, juce::Rectangle<float> r,
                           const Preview* pv, bool ghost, const Take* take)
{
    auto song = state.getDocument().getSong();
    const auto map = state.map();
    const bool selected = state.selectedClips.count (c.getId()) > 0;
    const bool missing = c.getKind() == ClipKind::audio && song.findAudioFile (c.getSource()).isMissing();
    auto base = colourFromHex (take != nullptr && take->getColour().isNotEmpty() ? take->getColour() : row.track.getColour());
    if (c.isMuted()) base = Pal::track();
    if (ghost) base = base.withAlpha (0.55f);

    if (take != nullptr)
    {
        // A take lane clip: dim, with the parts the comp plays from it bright (Spec 8).
        g.setColour (base.withMultipliedAlpha (0.32f));
        g.fillRoundedRectangle (r, 4.0f);
        if (! ghost && pv == nullptr && ! c.isMuted())
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (r.toNearestInt());
            for (auto& seg : row.track.getComp())
                if (seg.take == take->getId())
                {
                    const float x0 = (float) state.view.tickToX ((double) map.samplesToTicks (seg.start));
                    const float x1 = (float) state.view.tickToX ((double) map.samplesToTicks (seg.end()));
                    g.setColour (base.withAlpha (0.85f));
                    g.fillRect (juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()));
                }
        }
        // The name bar: grab it to move the clip (the body swipes the comp).
        g.setColour (Pal::ink().withAlpha (0.18f));
        g.fillRoundedRectangle (r.withHeight (nameBarHeight), 4.0f);
    }
    else
    {
        g.setColour (base);
        g.fillRoundedRectangle (r, 6.0f);
    }

    {
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());

    auto span = spanOf (c, map);
    juce::int64 start = span.start, end = span.end;
    if (pv != nullptr) { start = pv->start; end = pv->end; }

    const auto ink = c.isMuted() ? Pal::muted() : Pal::ink();
    auto body = r.withTrimmedTop (take != nullptr ? nameBarHeight : 16.0f);
    if (c.getKind() == ClipKind::pattern) drawPatternMiniature (g, c, row.track, body.reduced (0, 2), start, end);
    else if (! missing) drawWaveform (g, c, body, start, end, ink, wavezoom::scaleFor (state.waveStepsFor (row.track.getId())));
    else
    {
        g.setColour (Pal::ink().withAlpha (0.3f));
        for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 8.0f)
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.0f);
    }
    if (c.getKind() == ClipKind::audio) drawFades (g, c, r, pv);
    // Spec 17: the gain line, the overall gain readout and the clip FX badge.
    if (c.getKind() == ClipKind::audio && pv == nullptr && ! ghost)
    {
        if (state.showGainLine)
            drawGainLine (g, c, gainTargetFor (c, r.withTrimmedTop (take != nullptr ? nameBarHeight : 16.0f).withTrimmedBottom (2.0f)));
        drawGainReadout (g, c, r, take != nullptr);
    }
    if (c.hasClipFx()) drawFxBadge (g, r);

    // Name
    juce::String name = sourceName (song, c);
    if (c.getKind() == ClipKind::pattern)
    {
        const auto uses = patternUses.find (c.getSource());
        if (uses != patternUses.end() && uses->second > 1) name += juce::String (juce::CharPointer_UTF8 (" \xe2\x86\xbb")); // linked clips share a pattern
    }
    if (missing) name << " (missing)";
    if (c.isMuted()) name << " (muted)";
    g.setColour (ink);
    g.setFont (lkc::Fonts::body (take != nullptr ? 10.0f : 11.0f, true));
    g.drawText (name, r.reduced (6.0f, take != nullptr ? 0.0f : 2.0f).withHeight (take != nullptr ? nameBarHeight : 14.0f),
                juce::Justification::centredLeft, true);
    }

    if (selected)
    {
        g.setColour (Pal::text());
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 2.0f);
    }
    else if (c.getId() == hoverClipId && drag == Drag::none)
    {
        g.setColour (Pal::text().withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    }
}

void LaneCanvas::drawPatternMiniature (juce::Graphics& g, const Clip& c, const Track& track, juce::Rectangle<float> r,
                                       juce::int64 start, juce::int64 end)
{
    auto song = state.getDocument().getSong();
    auto pattern = song.findPattern (c.getSource());
    const auto plen = pattern.getLengthTicks();
    if (! pattern.isValid() || plen <= 0) return;
    const auto rowsList = track.getRows();
    std::map<juce::String, int> rowIndex;
    for (size_t i = 0; i < rowsList.size(); ++i) rowIndex[rowsList[i].getId()] = (int) i;
    const int nRows = juce::jmax (1, (int) rowsList.size());
    const float rowH = juce::jmax (1.5f, r.getHeight() / (float) nRows);
    const auto notes = pattern.getNotes();
    const double ppt = state.view.getPixelsPerTick();

    // Repeat the pattern across the clip, starting `offset` into it.
    const bool trimmingLeft = drag == Drag::trimStart && previews.count (c.getId()) > 0;
    const auto offset = juce::jmax<juce::int64> (0, c.getOffset() + (trimmingLeft ? start - spanOf (c, state.map()).start : 0));
    for (juce::int64 loopStart = start - (offset % plen); loopStart < end; loopStart += plen)
    {
        if (loopStart > start)
        {
            const float x = (float) state.view.tickToX ((double) loopStart);
            g.setColour (Pal::ink().withAlpha (0.25f));
            g.fillRect (x, r.getY() - 14.0f, 1.0f, r.getHeight() + 14.0f);
        }
        if ((double) plen * ppt < 3.0) continue;
        g.setColour (Pal::ink().withAlpha (0.5f));
        for (auto& n : notes)
        {
            const auto t0 = loopStart + n.getTick();
            if (t0 < start || t0 >= end) continue;
            const int ri = rowIndex.count (n.getRow()) ? rowIndex[n.getRow()] : 0;
            const float x = (float) state.view.tickToX ((double) t0);
            const float nw = juce::jmax (2.0f, (float) ((double) n.getLengthTicks() * ppt) - 1.0f);
            g.setColour (Pal::ink().withAlpha (n.isMuted() ? 0.15f : 0.5f));   // muted notes (format 10) fade
            g.fillRect (x, r.getY() + (float) ri * rowH, nw, juce::jmax (1.5f, rowH - 1.0f));
        }
    }
}

void LaneCanvas::drawFades (juce::Graphics& g, const Clip& c, juce::Rectangle<float> r, const Preview* pv)
{
    const auto map = state.map();
    const double ppt = state.view.getPixelsPerTick();
    for (int side = 0; side < 2; ++side)
    {
        auto f = side == 0 ? c.getFadeIn() : c.getFadeOut();
        if (! f.isValid()) continue;
        double lengthTicks = (double) map.samplesToTicks (f.getLength());
        double curve = f.getCurve();
        if (pv != nullptr)
        {
            if (side == 0 && pv->fadeIn >= 0) lengthTicks = pv->fadeIn;
            if (side == 1 && pv->fadeOut >= 0) lengthTicks = pv->fadeOut;
            if (side == 0 && pv->curveIn <= 1) curve = pv->curveIn;
            if (side == 1 && pv->curveOut <= 1) curve = pv->curveOut;
        }
        const float w = (float) (lengthTicks * ppt);
        if (w >= 1.0f)
        {
            juce::Path shade, line;
            const int steps = juce::jlimit (4, 64, (int) w / 3);
            for (int i = 0; i <= steps; ++i)
            {
                const double t = (double) i / steps;
                const float gain = (float) fadeGain (t, curve);
                const float x = side == 0 ? r.getX() + (float) t * w : r.getRight() - (float) t * w;
                const float y = r.getBottom() - gain * r.getHeight();
                if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            }
            shade = line;
            shade.lineTo (side == 0 ? r.getX() + w : r.getRight() - w, r.getY());
            shade.lineTo (side == 0 ? r.getX() : r.getRight(), r.getY());
            shade.closeSubPath();
            g.setColour (Pal::ink().withAlpha (0.28f));
            g.fillPath (shade);
            g.setColour (Pal::ink().withAlpha (0.8f));
            g.strokePath (line, juce::PathStrokeType (1.2f));
            if (w >= 14.0f)
            {
                const float gx = side == 0 ? r.getX() + w * 0.5f : r.getRight() - w * 0.5f;
                const float gy = r.getBottom() - (float) fadeGain (0.5, curve) * r.getHeight();
                g.setColour (Pal::text());
                g.fillEllipse (gx - 3.5f, gy - 3.5f, 7.0f, 7.0f);
                g.setColour (Pal::ink());
                g.drawEllipse (gx - 3.5f, gy - 3.5f, 7.0f, 7.0f, 1.0f);
            }
        }
        // The length handle at the top of the fade (the corner when there is none), shown on hover and on selected clips.
        if (c.getId() == hoverClipId || state.selectedClips.count (c.getId()) > 0)
        {
            const float hx = fadeHandleX (r, side == 0, w);
            g.setColour (Pal::text());
            g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ juce::jlimit (r.getX() + 4.0f, juce::jmax (r.getX() + 4.0f, r.getRight() - 4.0f), hx), r.getY() + 4.0f }));
        }
    }
}

// ---- Mouse -------------------------------------------------------------------------------------

void LaneCanvas::updateCursorAndHelp (juce::Point<float> p, const juce::ModifierKeys& mods)
{
    const auto tool = state.tools.getActive();
    auto hit = hitTestClip (p);
    const auto newHover = hit.isValid() ? hit.clip[P::id].toString() : juce::String();
    if (newHover != hoverClipId) { hoverClipId = newHover; repaint(); }

    juce::MouseCursor newCursor = toolCursors[(size_t) toolIndex (tool)];
    juce::String help = helpFor (tool);
    if (mods.isCtrlDown())
    {
        newCursor = juce::MouseCursor::IBeamCursor;
        help = "Ctrl-drag: select a time range across tracks (works in every tool). Ctrl+E splits it, L loops it, Delete clears it.";
    }
    else if (autoHover (p, mods, newCursor, help)) {}
    else if (gainHover (p, mods, newCursor, help)) {}
    else if (compHover (p, newCursor, help)) {}
    else if (hit.isValid())
    {
        bool fadeIn = false;
        if (hitsCurveDot (hit, p, fadeIn))
        {
            newCursor = juce::MouseCursor::UpDownResizeCursor;
            help = "Fade curve: drag up or down to bend it. Alt-click resets it to a straight line.";
        }
        else
        {
            const auto zone = zoneOf (hit, p);
            switch (zone)
            {
                case ClipZone::trimStart:
                case ClipZone::trimEnd:
                    newCursor = juce::MouseCursor::LeftRightResizeCursor;
                    help = "Trim: drag the edge. Hold Alt to drag without snap.";
                    break;
                case ClipZone::fadeIn:
                case ClipZone::fadeOut:
                    newCursor = juce::MouseCursor::UpDownLeftRightResizeCursor;
                    help = "Fade: drag sideways to set its length. Alt-click resets the clip's fades.";
                    break;
                case ClipZone::upperHalf:
                case ClipZone::lowerHalf:
                    if (tool == Tool::smart)
                    {
                        const bool upper = zone == ClipZone::upperHalf;
                        newCursor = upper ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::DraggingHandCursor;
                        help = upper ? "Smart, upper half: drag to select a time range." : "Smart, lower half: drag to move the clip. Shift-drag copies.";
                    }
                    else if (tool == Tool::draw)
                    {
                        newCursor = juce::MouseCursor::DraggingHandCursor;
                        help = "Drag to move. Shift-drag copies. Right-click deletes. Shift+right-click for the clip menu.";
                    }
                    break;
            }
        }
    }
    setMouseCursor (newCursor);
    getProperties().set ("help", help);
}

void LaneCanvas::mouseMove (const juce::MouseEvent& e) { updateCursorAndHelp (e.position, e.mods); }

void LaneCanvas::mouseExit (const juce::MouseEvent&)
{
    if (hoverClipId.isNotEmpty()) { hoverClipId.clear(); repaint(); }
}

juce::String LaneCanvas::placeOnEmpty (const TimelineRow& row, juce::int64 tick)
{
    auto src = state.sourceForTrack (row.track);
    auto& doc = state.getDocument();
    ScopedCommand cmd (doc, "Place clip");
    if (src.isEmpty() && row.track.getType() == TrackType::instrument)
        src = SongEditor (doc).addPattern (row.track.getId());
    if (src.isEmpty())
    {
        state.transientMessage = "Nothing to place on " + row.track.getName()
                               + " yet: drag a sound from the browser, or import audio (Ctrl+Shift+U).";
        state.changed();
        return {};
    }
    auto id = state.getEdits().placeClip (row.laneId, src, tick);
    if (id.isEmpty())
    {
        state.transientMessage = "A pattern clip stays on its own track.";
        state.changed();
    }
    else
    {
        state.noteSourceUsed (row.track.getId(), src);
    }
    return id;
}

void LaneCanvas::beginMoveDrag (const Hit& h, bool copy)
{
    const auto id = h.clip[P::id].toString();
    if (state.selectedClips.count (id) == 0)
    {
        state.selectedClips.clear();
        state.selectedClips.insert (id);
    }
    state.range = {};
    drag = copy ? Drag::copy : Drag::move;
    anchorClipId = id;
    const auto map = state.map();
    anchorStart = spanOf (Clip (h.clip), map).start;
    previews.clear();
    auto rs = rows();
    for (auto& cid : state.selectedClips)
    {
        Clip c (state.getEdits().findClip (cid));
        if (! c.isValid()) continue;
        Preview pv;
        const auto span = spanOf (c, map);
        pv.start = span.start;
        pv.end = span.end;
        pv.row = slotOfLane (slotsOf (rs), c.state.getParent().getParent()[P::id].toString()); // a slot index while moving
        previews[cid] = pv;
    }
    dragDelta = 0;
    rowDelta = 0;
    // Remember where each clip started, in the preview's own fields.
    selectionAtDown = state.selectedClips;
    state.changed();
}

void LaneCanvas::mouseDown (const juce::MouseEvent& e)
{
    state.tools.noteMouseUsed();
    state.transientMessage.clear();
    downPos = lastPos = e.position;
    downTick = tickAt (e.position.x);
    dragMoved = false;
    previews.clear();
    swept.clear();
    auto rs = rows();
    downRow = rowIndexAtY (rs, e.position.y);
    downSlot = slotIndexAtY (slotsOf (rs), e.position.y);
    const auto tool = state.tools.getActive();
    auto& edits = state.getEdits();
    auto& doc = state.getDocument();

    if (e.mods.isMiddleButtonDown())
    {
        drag = Drag::pan;
        panStartTick = state.view.getScrollTick();
        panStartY = state.verticalScroll;
        state.followPaused = true;
        return;
    }
    if (autoMouseDown (e)) return;
    if (state.autoSel.laneId.isNotEmpty()) { state.autoSel = {}; repaint(); }
    if (gainMouseDown (e)) return;
    if (compMouseDown (e)) return;

    auto hit = hitTestClip (e.position);
    const auto clipId = hit.isValid() ? hit.clip[P::id].toString() : juce::String();

    if (e.mods.isPopupMenu())
    {
        if (e.mods.isCtrlDown()) { drag = Drag::zoomBox; dragRect = {}; return; }
        // Right-click on a Vocal track's comp lane: its menu (clip FX on a comp range, Spec 17).
        if (! hit.isValid() && downRow >= 0 && ! rs[(size_t) downRow].noClips()
            && rs[(size_t) downRow].track.getType() == TrackType::vocal
            && (int) e.position.y + state.verticalScroll < rs[(size_t) downRow].y + rs[(size_t) downRow].mainHeight)
        {
            showCompMenu (rs[(size_t) downRow], e.position);
            return;
        }
        if (e.mods.isShiftDown() || ! (tool == Tool::draw || tool == Tool::paint || tool == Tool::mute))
        {
            if (hit.isValid()) showClipMenu (clipId);
            return;
        }
        // Right-click deletes in Draw, Paint and Mute; right-drag keeps deleting (Spec 9).
        drag = Drag::eraseSweep;
        doc.beginGesture ("Delete clips");
        sweepAt (e.position);
        return;
    }

    if (e.mods.isCtrlDown())
    {
        drag = Drag::range;
        state.selectedClips.clear();
        const auto t = state.snapTick (downTick, e.mods.isAltDown());
        state.range = { t, t, {} };
        if (downRow >= 0) state.range.trackIds.add (rs[(size_t) downRow].track.getId());
        state.changed();
        return;
    }

    if (hit.isValid())
    {
        Clip c (hit.clip);
        bool curveIn = false;
        if (hitsCurveDot (hit, e.position, curveIn))
        {
            if (e.mods.isAltDown()) { edits.setFadeCurve (clipId, curveIn, 0.0); return; }
            drag = curveIn ? Drag::fadeCurveIn : Drag::fadeCurveOut;
            anchorClipId = clipId;
            curveAtDown = (curveIn ? c.getFadeIn() : c.getFadeOut()).getCurve();
            previews[clipId] = { spanOf (c, state.map()).start, spanOf (c, state.map()).end, hit.row };
            return;
        }
        const auto zone = zoneOf (hit, e.position);
        auto action = actionOnClip (tool, zone);
        // A take lane clip's name bar moves it in the tools that move or select (its body swipes).
        if (hit.take && hit.inNameBar (e.position)
            && (action == ClipAction::selectRange || action == ClipAction::paint || action == ClipAction::boxSelect))
            action = ClipAction::move;
        const bool bodyZone = zone == ClipZone::upperHalf || zone == ClipZone::lowerHalf;
        if (e.mods.isShiftDown() && bodyZone && tool != Tool::slice && tool != Tool::select)
        {
            beginMoveDrag (hit, true); // Shift-drag copies, in every tool
            return;
        }
        anchorClipId = clipId;
        const auto span = spanOf (c, state.map());
        switch (action)
        {
            case ClipAction::move: beginMoveDrag (hit, false); return;
            case ClipAction::trimStart:
            case ClipAction::trimEnd:
                drag = action == ClipAction::trimStart ? Drag::trimStart : Drag::trimEnd;
                previews[clipId] = { span.start, span.end, hit.row };
                return;
            case ClipAction::fadeIn:
            case ClipAction::fadeOut:
                if (e.mods.isAltDown()) { edits.resetFades (clipId); return; }
                drag = action == ClipAction::fadeIn ? Drag::fadeIn : Drag::fadeOut;
                // An existing fade moves with the mouse from where it is, without a jump.
                fadeGrabX = 0.0f;
                if (const auto widths = fadeWidths (c); fadeHandleAt (hit.rect, e.position, widths) == zone)
                    fadeGrabX = fadeHandleX (hit.rect, zone == ClipZone::fadeIn, zone == ClipZone::fadeIn ? widths.in : widths.out) - e.position.x;
                previews[clipId] = { span.start, span.end, hit.row };
                return;
            case ClipAction::selectRange:
                drag = Drag::range;
                state.selectedClips.clear();
                state.range = { state.snapTick (downTick, e.mods.isAltDown()), state.snapTick (downTick, e.mods.isAltDown()),
                                { rs[(size_t) hit.row].track.getId() } };
                state.changed();
                return;
            case ClipAction::slice:
                if (e.mods.isShiftDown())
                {
                    edits.splitClipsAt ({ clipId }, state.snapTick (downTick, e.mods.isAltDown()));
                    return;
                }
                drag = Drag::slice;
                return;
            case ClipAction::slip:
                drag = Drag::slip;
                previews[clipId] = { span.start, span.end, hit.row };
                return;
            case ClipAction::toggleMute:
                drag = Drag::muteSweep;
                sweepMuteTo = ! c.isMuted();
                doc.beginGesture (sweepMuteTo ? "Mute clips" : "Unmute clips");
                sweepAt (e.position);
                return;
            case ClipAction::erase:
                drag = Drag::eraseSweep;
                doc.beginGesture ("Delete clips");
                sweepAt (e.position);
                return;
            case ClipAction::audition:
                drag = Drag::audition;
                state.getTransport().startAudition (state.map().ticksToSamples (downTick));
                state.changed();
                return;
            case ClipAction::boxSelect:
                drag = Drag::box;
                if (! e.mods.isShiftDown()) state.selectedClips.clear();
                selectionAtDown = state.selectedClips;
                dragRect = {};
                return;
            case ClipAction::paint:
                // Paint on a clip picks it, then lays copies after it.
                state.noteSourceUsed (rs[(size_t) hit.row].track.getId(), c.getSource());
                drag = Drag::paint;
                paintSource = c.getSource();
                paintLane = rs[(size_t) hit.row].laneId;
                paintAnchor = span.end;
                paintLength = span.length();
                doc.beginGesture ("Paint clips");
                return;
            case ClipAction::none: break;
        }
        return;
    }

    // Empty space
    const auto action = actionOnEmpty (tool, e.mods.isShiftDown());
    const TimelineRow* row = downRow >= 0 ? &rs[(size_t) downRow] : nullptr;
    switch (action)
    {
        case ClipAction::move:
            if (row != nullptr && ! row->noClips())
            {
                const auto t = e.mods.isAltDown() ? downTick : SnapSetting::floorTo (downTick, state.gridTicks());
                const auto id = placeOnEmpty (*row, juce::jmax<juce::int64> (0, t));
                if (id.isNotEmpty())
                {
                    state.selectedClips = { id };
                    auto newHit = hitTestClip (e.position);
                    if (newHit.isValid() && newHit.clip[P::id].toString() == id) beginMoveDrag (newHit, false);
                }
            }
            else
            {
                state.clearSelection();
                state.changed();
            }
            return;
        case ClipAction::paint:
            if (row == nullptr || row->noClips()) return;
            paintSource = state.sourceForTrack (row->track);
            if (paintSource.isEmpty() && row->track.getType() == TrackType::instrument)
                paintSource = SongEditor (doc).addPattern (row->track.getId());
            if (paintSource.isEmpty()) { placeOnEmpty (*row, 0); return; } // explains why
            {
                auto s = doc.getSong();
                if (auto p = s.findPattern (paintSource); p.isValid()) paintLength = p.getLengthTicks();
                else paintLength = state.map().samplesToTicks (s.findAudioFile (paintSource).getLength());
            }
            drag = Drag::paint;
            paintLane = row->laneId;
            paintAnchor = SnapSetting::floorTo (downTick, state.gridTicks());
            doc.beginGesture ("Paint clips");
            paintAt (e);
            return;
        case ClipAction::slice: drag = Drag::slice; return;
        case ClipAction::toggleMute: drag = Drag::muteSweep; sweepMuteTo = true; doc.beginGesture ("Mute clips"); return;
        case ClipAction::erase: drag = Drag::eraseSweep; doc.beginGesture ("Delete clips"); return;
        case ClipAction::audition:
            drag = Drag::audition;
            state.getTransport().startAudition (state.map().ticksToSamples (downTick));
            state.changed();
            return;
        case ClipAction::boxSelect:
            drag = Drag::box;
            if (! e.mods.isShiftDown()) state.selectedClips.clear();
            selectionAtDown = state.selectedClips;
            dragRect = {};
            state.changed();
            return;
        case ClipAction::selectRange:
        {
            drag = Drag::range;
            state.selectedClips.clear();
            const auto t = state.snapTick (downTick, e.mods.isAltDown());
            state.range = { t, t, {} };
            if (row != nullptr) state.range.trackIds.add (row->track.getId());
            state.changed();
            return;
        }
        case ClipAction::none:
        case ClipAction::trimStart:
        case ClipAction::trimEnd:
        case ClipAction::fadeIn:
        case ClipAction::fadeOut:
        case ClipAction::slip:
            state.clearSelection();
            state.changed();
            return;
    }
}

void LaneCanvas::updateMoveDrag (const juce::MouseEvent& e)
{
    const auto raw = tickAt (e.position.x) - downTick;
    auto newAnchor = state.snapTick (anchorStart + raw, e.mods.isAltDown());
    dragDelta = newAnchor - anchorStart;
    auto rs = rows();
    const auto slots = slotsOf (rs);
    const int nowSlot = slotIndexAtY (slots, e.position.y);
    rowDelta = nowSlot >= 0 && downSlot >= 0 ? nowSlot - downSlot : rowDelta; // in lanes, take lanes included
    const auto map = state.map();
    // Nothing may start before 0; nothing may land on a group row or off the list.
    juce::int64 minStart = std::numeric_limits<juce::int64>::max();
    for (auto& id : selectionAtDown)
        if (Clip c (state.getEdits().findClip (id)); c.isValid()) minStart = juce::jmin (minStart, spanOf (c, map).start);
    if (minStart + dragDelta < 0) dragDelta = -minStart;
    for (auto& [id, pv] : previews)
    {
        Clip c (state.getEdits().findClip (id));
        const auto span = spanOf (c, map);
        pv.start = span.start + dragDelta;
        pv.end = span.end + dragDelta;
        const int orig = slotOfLane (slots, c.state.getParent().getParent()[P::id].toString());
        if (orig < 0 || slots.empty()) continue;
        int target = juce::jlimit (0, (int) slots.size() - 1, orig + rowDelta);
        // Pattern clips stay on their own track's lane (M2) and never go on a take lane.
        if (c.getKind() == ClipKind::pattern
            && (slots[(size_t) target].take || rs[(size_t) slots[(size_t) target].row].track.getId() != rs[(size_t) slots[(size_t) orig].row].track.getId()))
            target = orig;
        pv.row = target;
    }
}

void LaneCanvas::finishMoveDrag()
{
    const auto slots = slotsOf (rows());
    std::vector<ClipMove> moves;
    for (auto& [id, pv] : previews)
    {
        Clip c (state.getEdits().findClip (id));
        if (! c.isValid()) continue;
        ClipMove mv { id, pv.start, {} };
        const auto laneId = c.state.getParent().getParent()[P::id].toString();
        if (pv.row >= 0 && pv.row < (int) slots.size() && slots[(size_t) pv.row].laneId != laneId)
            mv.newLaneId = slots[(size_t) pv.row].laneId;
        moves.push_back (mv);
    }
    const bool changedPlace = dragDelta != 0 || rowDelta != 0;
    if (drag == Drag::copy && dragMoved)
    {
        auto made = state.getEdits().copyClips (moves);
        state.selectedClips.clear();
        for (auto& id : made) state.selectedClips.insert (id);
    }
    else if (drag == Drag::move && changedPlace)
    {
        auto r = state.getEdits().moveClips (moves);
        if (r.failed()) state.transientMessage = r.getErrorMessage();
    }
}

void LaneCanvas::paintAt (const juce::MouseEvent& e)
{
    if (paintLength <= 0) return;
    auto rs = rows();
    auto t = tickAt (e.position.x);
    juce::int64 from = paintAnchor, to = t;
    if (t < paintAnchor)
    {
        const auto steps = (paintAnchor - t + paintLength - 1) / paintLength;
        from = juce::jmax<juce::int64> (0, paintAnchor - steps * paintLength);
        to = paintAnchor - 1;
        if (from < 0) return;
    }
    state.getEdits().paint (paintLane, paintSource, from, to);
}

void LaneCanvas::sweepAt (juce::Point<float> p)
{
    auto hit = hitTestClip (p);
    if (! hit.isValid()) return;
    const auto id = hit.clip[P::id].toString();
    if (swept.count (id) > 0) return;
    swept.insert (id);
    if (drag == Drag::muteSweep) state.getEdits().setMuted ({ id }, sweepMuteTo);
    else
    {
        state.selectedClips.erase (id);
        state.getEdits().deleteClips ({ id });
    }
}

void LaneCanvas::updateBoxSelection()
{
    state.selectedClips = selectionAtDown;
    auto rs = rows();
    const auto map = state.map();
    auto song = state.getDocument().getSong();
    for (auto& slot : slotsOf (rs))
    {
        for (auto& c : Lane (song.findById (slot.laneId)).getClips())
        {
            const auto span = spanOf (c, map);
            if (slotRect (rs, slot, span.start, span.end).intersects (dragRect))
            {
                if (selectionAtDown.count (c.getId()) > 0) state.selectedClips.erase (c.getId());
                else state.selectedClips.insert (c.getId());
            }
        }
    }
}

void LaneCanvas::finishSlice()
{
    auto rs = rows();
    const int r0 = rowIndexAtY (rs, downPos.y), r1 = rowIndexAtY (rs, lastPos.y);
    if (r0 < 0 && r1 < 0) return;
    const int a = juce::jmax (0, juce::jmin (r0 < 0 ? r1 : r0, r1 < 0 ? r0 : r1));
    const int b = juce::jmax (r0, r1);
    auto& doc = state.getDocument();
    ScopedCommand cmd (doc, "Slice");
    for (int i = a; i <= b && i < (int) rs.size(); ++i)
    {
        auto& r = rs[(size_t) i];
        if (r.isGroup) continue;
        // Where the drawn line crosses the middle of this track.
        const float midY = (float) (r.y - state.verticalScroll) + r.height * 0.5f;
        const float dy = lastPos.y - downPos.y;
        const float t = std::abs (dy) < 1.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (midY - downPos.y) / dy);
        const float x = downPos.x + (lastPos.x - downPos.x) * t;
        const auto tick = state.snapTick (tickAt (x), juce::ModifierKeys::currentModifiers.isAltDown());
        state.getEdits().splitTracksAt ({ r.track.getId() }, tick);
    }
}

void LaneCanvas::mouseDrag (const juce::MouseEvent& e)
{
    const auto delta = e.position - lastPos;
    lastPos = e.position;
    if (e.getDistanceFromDragStart() > 2) dragMoved = true;
    if (autoMouseDrag (e)) return;
    if (gainMouseDrag (e)) return;
    if (compMouseDrag (e)) return;
    const auto map = state.map();
    switch (drag)
    {
        case Drag::pan:
        {
            // From where the drag began, so the song stays under the mouse: adding up each step
            // drops the part-pixels a scaled display (125%, 150%) reports. Pushing past an end
            // moves the starting point along, so dragging back answers at once.
            const double tick = panStartTick - (double) (e.position.x - downPos.x) / state.view.getPixelsPerTick();
            state.view.setScrollTick (tick);
            panStartTick += state.view.getScrollTick() - tick;
            const int y = panStartY - juce::roundToInt (e.position.y - downPos.y);
            state.verticalScroll = juce::jlimit (0, juce::jmax (0, state.contentHeight() - getHeight() + 40), y);
            panStartY += state.verticalScroll - y;
            state.viewChanged();
            return;
        }
        case Drag::move:
        case Drag::copy:
            updateMoveDrag (e);
            break;
        case Drag::trimStart:
        case Drag::trimEnd:
        {
            auto& pv = previews[anchorClipId];
            Clip c (state.getEdits().findClip (anchorClipId));
            const auto span = spanOf (c, map);
            const auto t = state.snapTick (tickAt (e.position.x), e.mods.isAltDown());
            if (drag == Drag::trimStart)
            {
                juce::int64 lowest = 0;
                if (c.getKind() == ClipKind::audio) lowest = span.start - map.samplesToTicks (c.getOffset());
                else lowest = span.start - c.getOffset();
                pv.start = juce::jlimit (juce::jmax<juce::int64> (0, lowest), span.end - 1, t);
            }
            else
            {
                juce::int64 highest = std::numeric_limits<juce::int64>::max() / 4;
                if (c.getKind() == ClipKind::audio)
                    highest = map.samplesToTicks (c.getStartSamples (map)
                                                  + state.getDocument().getSong().findAudioFile (c.getSource()).getLength() - c.getOffset());
                pv.end = juce::jlimit (span.start + 1, highest, t);
            }
            break;
        }
        case Drag::fadeIn:
        case Drag::fadeOut:
        {
            auto& pv = previews[anchorClipId];
            const auto t = tickAt (e.position.x + fadeGrabX);
            const double len = drag == Drag::fadeIn ? (double) (t - pv.start) : (double) (pv.end - t);
            (drag == Drag::fadeIn ? pv.fadeIn : pv.fadeOut) = juce::jlimit (0.0, (double) (pv.end - pv.start), len);
            break;
        }
        case Drag::fadeCurveIn:
        case Drag::fadeCurveOut:
        {
            auto& pv = previews[anchorClipId];
            const double curve = juce::jlimit (-1.0, 1.0, curveAtDown - (e.position.y - downPos.y) / 40.0);
            (drag == Drag::fadeCurveIn ? pv.curveIn : pv.curveOut) = curve;
            break;
        }
        case Drag::range:
        {
            auto rs = rows();
            const auto t = state.snapTick (tickAt (e.position.x), e.mods.isAltDown());
            const auto anchor = state.snapTick (downTick, e.mods.isAltDown());
            state.range.start = juce::jmin (anchor, t);
            state.range.end = juce::jmax (anchor, t);
            const int nowRow = rowIndexAtY (rs, e.position.y);
            state.range.trackIds.clear();
            const int a = juce::jmin (downRow < 0 ? nowRow : downRow, nowRow < 0 ? downRow : nowRow);
            const int b = juce::jmax (downRow, nowRow);
            for (int i = juce::jmax (0, a); i <= b && i < (int) rs.size(); ++i)
                if (! rs[(size_t) i].noClips()) state.range.trackIds.add (rs[(size_t) i].track.getId());
            break;
        }
        case Drag::box:
            dragRect = juce::Rectangle<float> (downPos, e.position);
            updateBoxSelection();
            break;
        case Drag::zoomBox:
            dragRect = juce::Rectangle<float> (downPos, e.position);
            break;
        case Drag::slice:
            break;
        case Drag::slip:
        {
            auto& pv = previews[anchorClipId];
            juce::ignoreUnused (pv);
            dragDelta = e.mods.isAltDown() ? tickAt (e.position.x) - downTick
                                           : state.snapTick (tickAt (e.position.x) - downTick, false);
            break;
        }
        case Drag::paint: paintAt (e); break;
        case Drag::muteSweep:
        case Drag::eraseSweep: sweepAt (e.position); break;
        case Drag::audition:
        case Drag::none: break;
    }
    state.changed();
}

void LaneCanvas::mouseUp (const juce::MouseEvent& e)
{
    if (autoMouseUp (e)) return;
    if (gainMouseUp (e)) return;
    if (compMouseUp (e)) return;
    auto& edits = state.getEdits();
    auto& doc = state.getDocument();
    switch (drag)
    {
        case Drag::move:
        case Drag::copy:
            finishMoveDrag();
            break;
        case Drag::trimStart:
        case Drag::trimEnd:
            if (dragMoved)
            {
                auto& pv = previews[anchorClipId];
                if (drag == Drag::trimStart) edits.trimStart (anchorClipId, pv.start);
                else edits.trimEnd (anchorClipId, pv.end);
            }
            break;
        case Drag::fadeIn:
        case Drag::fadeOut:
            if (dragMoved)
            {
                auto& pv = previews[anchorClipId];
                const bool in = drag == Drag::fadeIn;
                edits.setFadeLength (anchorClipId, in, (juce::int64) (in ? pv.fadeIn : pv.fadeOut));
            }
            break;
        case Drag::fadeCurveIn:
        case Drag::fadeCurveOut:
            if (dragMoved)
            {
                auto& pv = previews[anchorClipId];
                const bool in = drag == Drag::fadeCurveIn;
                edits.setFadeCurve (anchorClipId, in, in ? pv.curveIn : pv.curveOut);
            }
            break;
        case Drag::range:
            if (state.range.length() <= 0)
            {
                // A click without a drag moves the playhead there (as Pro Tools' cursor does).
                if (! state.getTransport().isPlaying()) state.setPlayheadTick (state.range.start);
                state.range = {};
            }
            break;
        case Drag::slice: if (dragMoved) finishSlice(); break;
        case Drag::slip: if (dragDelta != 0) edits.slip (anchorClipId, dragDelta); break;
        case Drag::paint:
        case Drag::muteSweep:
        case Drag::eraseSweep:
            doc.endGesture();
            break;
        case Drag::audition: state.getTransport().stopAudition(); break;
        case Drag::zoomBox:
            if (dragRect.getWidth() > 6)
            {
                state.pushZoom();
                state.view.showRange (tickAt (dragRect.getX()), tickAt (dragRect.getRight()));
            }
            else if (! state.zoomHistory.empty())
            {
                state.view.setState (state.zoomHistory.back());
                state.zoomHistory.pop_back();
            }
            state.followPaused = true;
            break;
        case Drag::pan:
            drag = Drag::none;
            updateCursorAndHelp (e.position, e.mods);
            state.viewChanged();
            return;
        case Drag::box:
        case Drag::none: break;
    }
    drag = Drag::none;
    previews.clear();
    dragRect = {};
    updateCursorAndHelp (e.position, e.mods);
    state.changed();
}

void LaneCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (autoDoubleClick (e)) return;
    if (gainDoubleClick (e)) return;
    auto hit = hitTestClip (e.position);
    if (e.mods.isAltDown() && onOpenPitch)
    {
        const auto all = rows();
        if (auto* r = state.rowAt (all, e.y + state.verticalScroll); r != nullptr && ! r->noClips())
        {
            if (r->track.getType() == TrackType::vocal)
            {
                const auto* lane = r->takeLaneAt (e.y + state.verticalScroll);
                onOpenPitch (r->track.getId(), lane != nullptr ? lane->takeId : juce::String(), {});
                return;
            }
            if (hit.isValid() && Clip (hit.clip).getKind() == ClipKind::audio)
            {
                onOpenPitch (r->track.getId(), {}, Clip (hit.clip).getId());
                return;
            }
        }
    }
    if (! hit.isValid()) return;
    Clip c (hit.clip);
    if (c.getKind() == ClipKind::pattern)
    {
        state.noteSourceUsed (rows()[(size_t) hit.row].track.getId(), c.getSource());
        if (onOpenPattern) onOpenPattern (c.getSource());
    }
    else
    {
        state.selectedClips = { c.getId() };
        state.changed();
    }
}

void LaneCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isAltDown() && ! e.mods.isCtrlDown())
    {
        state.scrollTrackSizes (w.deltaY, (int) e.position.y);
        return;
    }
    if (e.mods.isCtrlDown())
    {
        state.view.zoomAround (std::pow (1.6, (double) w.deltaY * 4.0), e.position.x);
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        state.view.scrollByPixels (-d * 400.0);
    }
    else
    {
        state.verticalScroll = juce::jlimit (0, juce::jmax (0, state.contentHeight() - getHeight() + 40),
                                             state.verticalScroll - (int) (w.deltaY * 300.0f));
    }
    state.followPaused = true;
    state.viewChanged();
}

// ---- Drops -------------------------------------------------------------------------------------

/** The sound file a browser drag carries, or none: "file:" is a full path (a library sound or a
    capture, Specs 19, 20), "kit:" a starter kit sound by name. */
static juce::File draggedSound (const juce::DragAndDropTarget::SourceDetails& d)
{
    const auto s = d.description.toString();
    if (s.startsWith ("file:")) return juce::File (s.fromFirstOccurrenceOf ("file:", false, false));
    if (s.startsWith ("kit:") && kit::folder() != juce::File()) return kit::folder().getChildFile (s.fromFirstOccurrenceOf ("kit:", false, false));
    return {};
}

bool LaneCanvas::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("source:") || draggedSound (d) != juce::File();
}

void LaneCanvas::itemDragMove (const SourceDetails& d)
{
    auto rs = rows();
    dropRow = rowIndexAtY (rs, (float) d.localPosition.y);
    dropTick = SnapSetting::floorTo (tickAt ((float) d.localPosition.x), state.gridTicks());
    // Pattern drops go to the pattern's own track.
    const auto src = d.description.toString().fromFirstOccurrenceOf ("source:", false, false);
    if (auto p = state.getDocument().getSong().findPattern (src); p.isValid())
        for (size_t i = 0; i < rs.size(); ++i)
            if (rs[i].track.getId() == p.getTrackId()) dropRow = (int) i;
    repaint();
}

void LaneCanvas::itemDragExit (const SourceDetails&)
{
    dropTick = -1;
    dropRow = -1;
    repaint();
}

void LaneCanvas::itemDropped (const SourceDetails& d)
{
    auto rs = rows();
    if (const auto sound = draggedSound (d); sound != juce::File())
    {
        // A sound: imported like a file dragged in from outside (copied into Audio/).
        juce::String lane;
        if (dropRow >= 0 && dropRow < (int) rs.size() && ! rs[(size_t) dropRow].noClips() && rs[(size_t) dropRow].track.getType() != TrackType::instrument)
            lane = rs[(size_t) dropRow].laneId;
        const auto tick = juce::jmax<juce::int64> (0, dropTick);
        dropTick = -1;
        dropRow = -1;
        if (onFilesDropped) onFilesDropped ({ sound.getFullPathName() }, lane, tick);
        state.changed();
        return;
    }
    const auto src = d.description.toString().fromFirstOccurrenceOf ("source:", false, false);
    if (dropRow >= 0 && dropRow < (int) rs.size() && ! rs[(size_t) dropRow].noClips())
    {
        auto& r = rs[(size_t) dropRow];
        auto id = state.getEdits().placeClip (r.laneId, src, juce::jmax<juce::int64> (0, dropTick));
        if (id.isNotEmpty())
        {
            state.noteSourceUsed (r.track.getId(), src);
            state.selectedClips = { id };
        }
        else
        {
            state.transientMessage = "That can't go on " + r.track.getName() + ".";
        }
    }
    dropTick = -1;
    dropRow = -1;
    state.changed();
}

bool LaneCanvas::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (audioimport::canImport (f))
            return true;
    return false;
}

void LaneCanvas::filesDropped (const juce::StringArray& files, int x, int y)
{
    auto rs = rows();
    const int ri = rowIndexAtY (rs, (float) y);
    juce::String lane;
    if (ri >= 0 && ! rs[(size_t) ri].noClips() && rs[(size_t) ri].track.getType() != TrackType::instrument)
        lane = rs[(size_t) ri].laneId;
    if (onFilesDropped)
        onFilesDropped (files, lane, SnapSetting::floorTo (tickAt ((float) x), state.gridTicks()));
}

// ---- Clip menu ---------------------------------------------------------------------------------

void LaneCanvas::showClipMenu (const juce::String& clipId)
{
    Clip c (state.getEdits().findClip (clipId));
    if (! c.isValid()) return;
    if (state.selectedClips.count (clipId) == 0) state.selectedClips = { clipId };
    state.changed();
    const bool audio = c.getKind() == ClipKind::audio;
    juce::PopupMenu m, fadesIn, fadesOut;
    m.addSectionHeader (sourceName (state.getDocument().getSong(), c));
    m.addItem (1, c.isMuted() ? "Unmute" : "Mute", true, false);
    m.addItem (2, "Split at playhead");
    m.addItem (3, "Duplicate");
    m.addItem (4, "Delete");
    if (! audio) m.addItem (5, "Make unique (own copy of the pattern)");
    if (audio)
    {
        m.addSeparator();
        m.addItem (6, "Lock to beats", true, c.getLock() == LockMode::beat);
        m.addItem (7, "Lock to time", true, c.getLock() == LockMode::time);
        m.addSeparator();
        const char* shapes[] { "Linear", "Fast", "Slow" };
        for (int i = 0; i < 3; ++i)
        {
            fadesIn.addItem (20 + i, shapes[i]);
            fadesOut.addItem (30 + i, shapes[i]);
        }
        m.addSubMenu ("Fade-in shape", fadesIn);
        m.addSubMenu ("Fade-out shape", fadesOut);
        m.addItem (8, "Reset fades (crossfades become automatic again)");
        // Spec 17: clip gain and clip FX. On a Vocal track, clip FX live on the comp lane.
        m.addSeparator();
        auto trackNode = c.state;
        while (trackNode.isValid() && ! trackNode.hasType (NodeType::Track)) trackNode = trackNode.getParent();
        auto track = Track (trackNode);
        const bool onTake = c.state.getParent().getParent().hasType (NodeType::Take);
        if (onTake || track.getType() == TrackType::vocal)
            m.addItem (9, "Clip FX... (vocals: right-click the comp lane)", false);
        else
            m.addItem (9, c.hasClipFx() ? "Clip FX..." : "Clip FX... (4 slots)");
        m.addItem (10, state.selectedClips.size() > 1 ? "Clear clip gain on the selected clips" : "Clear clip gain",
                   std::abs (c.getGainDb()) >= 0.05 || c.hasGainLine() || state.selectedClips.size() > 1);
        m.addItem (11, "Show clip gain line", true, state.showGainLine);
    }
    // Spec 21
    m.addSeparator();
    {
        const auto req = state.renderRequest();
        juce::PopupMenu::Item r ("Render in place...");
        r.itemID = 40;
        r.isEnabled = req.trackId.isNotEmpty();
        r.shortcutKeyDescription = "Ctrl+Alt+B";
        m.addItem (r);
        if (audio)
        {
            juce::PopupMenu::Item c ("Consolidate");
            c.itemID = 41;
            c.isEnabled = render::canConsolidate (state.getDocument().getSong(), req);
            c.shortcutKeyDescription = "Alt+Shift+3";
            m.addItem (c);
        }
    }
    const auto at = getMouseXYRelative().toFloat();
    m.showMenuAsync (juce::PopupMenu::Options(), [this, clipId, at, muted = c.isMuted()] (int id)
    {
        auto& edits = state.getEdits();
        const double curves[] { 0.0, 0.6, -0.6 };
        switch (id)
        {
            case 1: edits.setMuted ({ clipId }, ! muted); break;
            case 2: edits.splitClipsAt ({ clipId }, state.playheadTick()); break;
            case 3: edits.duplicate ({ clipId }); break;
            case 4: edits.deleteClips ({ clipId }); state.selectedClips.erase (clipId); break;
            case 5: SongEditor (state.getDocument()).makeUnique (clipId); break;
            case 6: SongEditor (state.getDocument()).setClipLock (clipId, LockMode::beat); break;
            case 7: SongEditor (state.getDocument()).setClipLock (clipId, LockMode::time); break;
            case 8: edits.resetFades (clipId); break;
            case 9: openClipFx (clipId, at); break;
            case 10:
            {
                juce::StringArray ids;
                for (auto& sid : state.selectedClips) ids.add (sid);
                if (! ids.contains (clipId)) ids = { clipId };
                SongEditor (state.getDocument()).clearClipGain (ids);
                break;
            }
            case 11: state.showGainLine = ! state.showGainLine; break;
            case 40: case 41: if (state.onRender) state.onRender (state.renderRequest(), id == 41); break;
            case 20: case 21: case 22: edits.setFadeCurve (clipId, true, curves[id - 20]); break;
            case 30: case 31: case 32: edits.setFadeCurve (clipId, false, curves[id - 30]); break;
            default: break;
        }
        state.changed();
    });
}
} // namespace campus
