// LKA Campus arrangement lanes: take lanes and swipe comping (Spec 8; behavior study X2). AGPLv3.
//
// A vocal track's row is its main lane (clips and the comp) with one lane per take under it.
// Gestures, in every tool:
//   take lane:  drag = swipe that range into the comp; click = the comp segment under the click
//               plays this take, keeping its edges
//   comp lane:  drag a boundary = move the cut; drag the square on top of a boundary = its
//               crossfade length (up to 1 s); Alt-drag = silence; click a segment = select it
//               (Up / Down then try the take above or below)
#include "LaneCanvas.h"

namespace campus
{
namespace
{
constexpr float boundaryGrab = 5.0f, fadeHandleSize = 8.0f;

juce::Colour takeColour (const Song& song, const juce::String& takeId, juce::Colour fallback)
{
    auto t = Take (song.findById (takeId));
    return t.isValid() && t.getColour().isNotEmpty() ? colourFromHex (t.getColour()) : fallback;
}
} // namespace

juce::Rectangle<float> LaneCanvas::takeLaneRect (const TakeLaneRow& l, juce::int64 startSample, juce::int64 endSample) const
{
    const auto map = state.map();
    const float x0 = (float) state.view.tickToX ((double) map.samplesToTicks (startSample));
    const float x1 = (float) state.view.tickToX ((double) map.samplesToTicks (endSample));
    const float y = (float) (l.y - state.verticalScroll) + 2.0f;
    return { x0, y, juce::jmax (2.0f, x1 - x0), (float) l.height - 5.0f };
}

juce::int64 LaneCanvas::sampleAt (float x, bool noSnap) const
{
    const auto tick = state.snapTick (tickAt (x), noSnap);
    return state.map().ticksToSamples (juce::jmax<juce::int64> (0, tick));
}

void LaneCanvas::drawAudioWaveform (juce::Graphics& g, const juce::String& audioId, juce::Rectangle<float> r,
                                    juce::int64 fileStartOnTimeline, juce::Colour colour)
{
    if (! resolveAudio) return;
    auto song = state.getDocument().getSong();
    auto peaks = waveforms.getPeaks (resolveAudio (song.findAudioFile (audioId)));
    if (peaks == nullptr || peaks->maxs.empty()) return;
    const auto map = state.map();
    const double fileToSong = peaks->fileSampleRate / juce::jmax (1.0, (double) song.getSampleRate());
    const float mid = r.getCentreY(), half = r.getHeight() * 0.46f;
    const int x0 = juce::jmax (0, (int) r.getX()), x1 = juce::jmin (getWidth(), (int) r.getRight());
    g.setColour (colour);
    for (int x = x0; x < x1; ++x)
    {
        const auto sA = (double) (map.ticksToSamples ((juce::int64) state.view.xToTick ((double) x)) - fileStartOnTimeline) * fileToSong;
        const auto sB = (double) (map.ticksToSamples ((juce::int64) state.view.xToTick ((double) x + 1.0)) - fileStartOnTimeline) * fileToSong;
        if (sB < 0) continue;
        auto b0 = juce::jlimit (0, (int) peaks->maxs.size() - 1, (int) (juce::jmax (0.0, sA) / WaveformCache::samplesPerBin));
        auto b1 = juce::jlimit (b0, (int) peaks->maxs.size() - 1, (int) (sB / WaveformCache::samplesPerBin));
        float lo = 0, hi = 0;
        for (int b = b0; b <= b1; ++b) { lo = juce::jmin (lo, peaks->mins[(size_t) b]); hi = juce::jmax (hi, peaks->maxs[(size_t) b]); }
        g.fillRect ((float) x, mid - hi * half, 1.0f, juce::jmax (1.0f, (hi - lo) * half));
    }
}

void LaneCanvas::drawComp (juce::Graphics& g, const Track& track, const TimelineRow& row)
{
    auto song = state.getDocument().getSong();
    const auto map = state.map();
    const auto comp = track.getComp();
    const auto base = colourFromHex (track.getColour());
    const bool listening = state.listening.count (track.getId()) > 0;
    for (size_t i = 0; i < comp.size(); ++i)
    {
        const auto& seg = comp[i];
        if (seg.take.isEmpty()) continue;
        auto take = Take (song.findById (seg.take));
        auto r = clipRect (row, map.samplesToTicks (seg.start), map.samplesToTicks (seg.end()));
        const auto colour = takeColour (song, seg.take, base);
        const bool selected = state.selectedTakeTrack == track.getId() && state.selectedCompSegment == (int) i;
        g.setColour (colour.withAlpha (listening ? 0.35f : 0.9f));
        g.fillRoundedRectangle (r, 4.0f);
        if (take.isValid())
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (r.toNearestInt());
            drawAudioWaveform (g, take.getAudioId(), r.withTrimmedTop (14.0f), take.getStart() - take.getOffset(), Pal::ink().withAlpha (0.55f));
            g.setColour (Pal::ink());
            g.setFont (lkc::Fonts::body (11.0f, true));
            g.drawText (vocal::takeName (track, take), r.reduced (5, 1).withHeight (14), juce::Justification::centredLeft, true);
        }
        if (selected)
        {
            g.setColour (Pal::text());
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.5f);
        }
    }
    // Boundaries: a line, and on hover the crossfade's width and its length handle (X2).
    for (size_t i = 1; i < comp.size(); ++i)
    {
        if (comp[i - 1].end() != comp[i].start) continue;
        const float x = (float) state.view.tickToX ((double) map.samplesToTicks (comp[i].start));
        auto r = clipRect (row, 0, 1);
        g.setColour (Pal::ink().withAlpha (0.8f));
        g.fillRect (x - 0.5f, r.getY(), 1.0f, r.getHeight());
        const bool hot = hoverBoundary.first == track.getId() && hoverBoundary.second == (int) i;
        if (hot || (drag == Drag::compFade && compTrack == track.getId() && compIndex == (int) i))
        {
            const auto fade = vocal::boundaryFade (comp[i], song.getSampleRate());
            const float w = (float) (map.samplesToTicks (fade) * state.view.getPixelsPerTick());
            g.setColour (Pal::text().withAlpha (0.25f));
            g.fillRect (x - w * 0.5f, r.getY(), w, r.getHeight());
            g.setColour (Pal::text());
            g.fillRect (juce::Rectangle<float> (fadeHandleSize, fadeHandleSize).withCentre ({ x + juce::jmax (w * 0.5f, 6.0f), r.getY() + 5.0f }));
        }
    }
}

void LaneCanvas::drawTakeLanes (juce::Graphics& g, const TimelineRow& row)
{
    auto song = state.getDocument().getSong();
    const auto comp = row.track.getComp();
    const auto view0 = state.view.visibleStart(), view1 = state.view.visibleEnd();
    const auto map = state.map();
    for (auto& lane : row.takeLanes)
    {
        const int y = lane.y - state.verticalScroll;
        if (y > getHeight() || y + lane.height < 0) continue;
        auto take = Take (song.findById (lane.takeId));
        if (! take.isValid()) continue;
        const auto colour = colourFromHex (take.getColour());
        g.setColour (colour.withAlpha (state.selectedTake == lane.takeId ? 0.08f : 0.035f));
        g.fillRect (0, y, getWidth(), lane.height);
        g.setColour (Pal::outline().withAlpha (0.5f));
        g.fillRect (0, y + lane.height - 1, getWidth(), 1);

        const auto tStart = take.getStart(), tEnd = take.getStart() + take.getLength();
        if (map.samplesToTicks (tEnd) < view0 || map.samplesToTicks (tStart) > view1) continue;
        auto body = takeLaneRect (lane, tStart, tEnd);
        g.setColour (colour.withAlpha (0.22f));
        g.fillRoundedRectangle (body, 4.0f);
        // The parts the comp plays from this take, bright.
        for (auto& seg : comp)
            if (seg.take == lane.takeId)
            {
                g.setColour (colour.withAlpha (0.85f));
                g.fillRoundedRectangle (takeLaneRect (lane, seg.start, seg.end()), 3.0f);
            }
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (body.toNearestInt());
            drawAudioWaveform (g, take.getAudioId(), body.reduced (0, 2), tStart - take.getOffset(), Pal::ink().withAlpha (0.6f));
        }
        if (drag == Drag::compSwipe && compTake == lane.takeId)
        {
            auto sw = vocal::swipeRange (take, compA, compB);
            if (! sw.isEmpty())
            {
                g.setColour (Pal::text().withAlpha (0.35f));
                g.fillRoundedRectangle (takeLaneRect (lane, sw.start, sw.end), 3.0f);
            }
        }
    }
}

int LaneCanvas::compBoundaryAt (const TimelineRow& row, juce::Point<float> p, bool& onFadeHandle) const
{
    onFadeHandle = false;
    if (row.track.getType() != TrackType::vocal) return -1;
    auto r = clipRect (row, 0, 1);
    if (p.y < r.getY() || p.y > r.getBottom()) return -1;
    const auto map = state.map();
    const auto comp = row.track.getComp();
    const auto rate = state.getDocument().getSong().getSampleRate();
    for (size_t i = 1; i < comp.size(); ++i)
    {
        if (comp[i - 1].end() != comp[i].start) continue;
        const float x = (float) state.view.tickToX ((double) map.samplesToTicks (comp[i].start));
        const float w = (float) (map.samplesToTicks (vocal::boundaryFade (comp[i], rate)) * state.view.getPixelsPerTick());
        const auto handle = juce::Rectangle<float> (fadeHandleSize + 4, fadeHandleSize + 4)
                                .withCentre ({ x + juce::jmax (w * 0.5f, 6.0f), r.getY() + 5.0f });
        if (handle.contains (p)) { onFadeHandle = true; return (int) i; }
        if (std::abs (p.x - x) <= boundaryGrab) return (int) i;
    }
    return -1;
}

bool LaneCanvas::compHover (juce::Point<float> p, juce::MouseCursor& cursor, juce::String& help)
{
    auto rs = rows();
    const int ri = rowIndexAtY (rs, p.y);
    std::pair<juce::String, int> hover;
    bool handled = false;
    if (ri >= 0 && rs[(size_t) ri].track.getType() == TrackType::vocal)
    {
        const auto& row = rs[(size_t) ri];
        const int contentY = (int) p.y + state.verticalScroll;
        if (row.takeLaneAt (contentY) != nullptr)
        {
            cursor = juce::MouseCursor::IBeamCursor;
            help = "Take lane: drag across it to put that part in the comp, click to swap the comp segment under the mouse. Right-click the lane header for rename, colour, delete.";
            handled = true;
        }
        else
        {
            bool fade = false;
            const int b = compBoundaryAt (row, p, fade);
            if (b > 0)
            {
                hover = { row.track.getId(), b };
                cursor = fade ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::LeftRightResizeCursor;
                help = fade ? "Comp crossfade: drag sideways to set its length (up to 1 second). Alt-click resets it to 10 ms."
                            : "Comp boundary: drag to move the cut between the two takes. Each swipe or drag is one undo.";
                handled = true;
            }
            else if (! row.track.getComp().empty() && contentY < row.y + row.mainHeight && ! hitTestClip (p).isValid())
            {
                const auto pos = state.map().ticksToSamples (tickAt (p.x));
                if (Comp::segmentAt (row.track.getComp(), pos) >= 0)
                {
                    help = "Comp: click a segment, then Up / Down try the take above or below. Alt-drag makes a range silent.";
                    handled = true;
                }
            }
        }
    }
    if (hover != hoverBoundary) { hoverBoundary = hover; repaint(); }
    return handled;
}

bool LaneCanvas::compMouseDown (const juce::MouseEvent& e)
{
    auto rs = rows();
    const int ri = rowIndexAtY (rs, e.position.y);
    if (ri < 0 || rs[(size_t) ri].track.getType() != TrackType::vocal || e.mods.isCtrlDown() || e.mods.isMiddleButtonDown())
        return false;
    const auto& row = rs[(size_t) ri];
    const auto trackId = row.track.getId();
    const int contentY = (int) e.position.y + state.verticalScroll;
    auto& doc = state.getDocument();

    if (auto* lane = row.takeLaneAt (contentY))
    {
        state.selectedTakeTrack = trackId;
        state.selectedTake = lane->takeId;
        state.selectedClips.clear();
        if (e.mods.isPopupMenu()) { state.changed(); return true; }
        drag = Drag::compSwipe;
        compTrack = trackId;
        compTake = lane->takeId;
        compA = compB = sampleAt (e.position.x, e.mods.isAltDown());
        compDownExact = state.map().ticksToSamples (juce::jmax<juce::int64> (0, tickAt (e.position.x)));
        state.changed();
        return true;
    }

    if (contentY >= row.y + row.mainHeight) return false;
    bool fade = false;
    const int b = compBoundaryAt (row, e.position, fade);
    if (b > 0 && ! e.mods.isPopupMenu())
    {
        compTrack = trackId;
        compIndex = b;
        if (fade && e.mods.isAltDown()) { SongEditor (doc).setCompFade (trackId, b, -1); return true; }
        drag = fade ? Drag::compFade : Drag::compBoundary;
        doc.beginGesture (fade ? "Comp crossfade" : "Move comp boundary");
        return true;
    }

    // Alt-drag across the comp lane makes that range silent (Spec 8).
    if (e.mods.isAltDown() && ! e.mods.isPopupMenu() && ! row.track.getComp().empty() && ! hitTestClip (e.position).isValid())
    {
        drag = Drag::compSilence;
        compTrack = trackId;
        compA = compB = sampleAt (e.position.x, false);
        return true;
    }

    // A click on a comp segment selects it for Up / Down.
    if (! e.mods.isPopupMenu() && ! hitTestClip (e.position).isValid())
    {
        const auto pos = state.map().ticksToSamples (juce::jmax<juce::int64> (0, tickAt (e.position.x)));
        const int seg = Comp::segmentAt (row.track.getComp(), pos);
        if (seg >= 0 && row.track.getComp()[(size_t) seg].take.isNotEmpty())
        {
            state.selectedTakeTrack = trackId;
            state.selectedCompSegment = seg;
            state.selectedTake = row.track.getComp()[(size_t) seg].take;
            state.selectedClips.clear();
            state.transientMessage = "Comp segment selected: Up / Down swap it for the take above or below.";
            state.changed();
            return true;
        }
    }
    return false;
}

bool LaneCanvas::compMouseDrag (const juce::MouseEvent& e)
{
    auto& doc = state.getDocument();
    SongEditor ed (doc);
    switch (drag)
    {
        case Drag::compSwipe:
        case Drag::compSilence:
            compB = sampleAt (e.position.x, e.mods.isAltDown() && drag == Drag::compSwipe);
            repaint();
            return true;
        case Drag::compBoundary:
            ed.moveCompBoundary (compTrack, compIndex, sampleAt (e.position.x, e.mods.isAltDown()));
            return true;
        case Drag::compFade:
        {
            auto comp = doc.getSong().findTrack (compTrack).getComp();
            if (compIndex <= 0 || compIndex >= (int) comp.size()) return true;
            const auto boundary = comp[(size_t) compIndex].start;
            const auto at = state.map().ticksToSamples (juce::jmax<juce::int64> (0, tickAt (e.position.x)));
            ed.setCompFade (compTrack, compIndex, 2 * juce::jmax<juce::int64> (0, at - boundary));
            return true;
        }
        default: break;
    }
    return false;
}

bool LaneCanvas::compMouseUp (const juce::MouseEvent& e)
{
    auto& doc = state.getDocument();
    SongEditor ed (doc);
    const auto d = drag;
    switch (d)
    {
        case Drag::compSwipe:
        {
            drag = Drag::none;
            auto track = doc.getSong().findTrack (compTrack);
            auto take = Take (doc.getSong().findById (compTake));
            if (! take.isValid()) break;
            const auto r = dragMoved ? vocal::swipeRange (take, compA, compB) : vocal::clickRange (track, take, compDownExact);
            if (! r.isEmpty())
            {
                ed.swipeComp (compTrack, r.start, r.length(), compTake);
                state.selectedCompSegment = Comp::segmentAt (doc.getSong().findTrack (compTrack).getComp(), r.start);
            }
            else if (! dragMoved)
                state.transientMessage = "This take was not recorded there.";
            state.changed();
            break;
        }
        case Drag::compSilence:
        {
            drag = Drag::none;
            const auto a = juce::jmin (compA, compB), b = juce::jmax (compA, compB);
            if (b > a) ed.swipeComp (compTrack, a, b - a, {});
            state.changed();
            break;
        }
        case Drag::compBoundary:
        case Drag::compFade:
            drag = Drag::none;
            doc.endGesture();
            state.changed();
            break;
        default:
            return false;
    }
    juce::ignoreUnused (e);
    return true;
}
} // namespace campus
