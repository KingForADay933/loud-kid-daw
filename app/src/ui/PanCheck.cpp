// LKA Campus: how long one step of dragging the timeline takes. AGPLv3.
#include "PanCheck.h"
#include "StarterKit.h"
#include <algorithm>
#include <cmath>

namespace campus
{
namespace
{
double now() { return juce::Time::getMillisecondCounterHiRes(); }

struct Timings
{
    std::vector<double> ms;
    void print (const char* what)
    {
        std::sort (ms.begin(), ms.end());
        if (ms.empty()) return;
        std::printf ("%-34s median %7.2f ms   worst %7.2f ms\n", what, ms[ms.size() / 2], ms.back());
    }
};

struct PanCheck : std::enable_shared_from_this<PanCheck>
{
    PanCheck (MainComponent& m, std::function<void (bool)> d) : main (m), canvas (m.getTimeline().getCanvas()), done (std::move (d)) {}

    void fillSong()
    {
        auto& doc = main.getSession().getDocument();
        SongEditor ed (doc);
        const auto map = doc.getSong().getTempoMap();
        const auto bar = map.ticksPerBar();
        juce::String pad;
        main.getSession().importAudio (kit::folder().getChildFile ("keys-3-trap-pad.wav"), pad);
        for (int t = 0; t < 8; ++t)
        {
            const auto id = ed.addTrack (TrackType::audio, "Pad " + juce::String (t + 1));
            const auto lane = doc.getSong().findTrack (id).getLanes().front().getId();
            for (int i = 0; i < 40; ++i) ed.addAudioClip (lane, pad, map.ticksToSamples (bar * 2 * i), LockMode::time);
        }
        const auto kitTrack = doc.getSong().getTracks().front();
        const auto kitLane = kitTrack.getLanes().front().getId();
        const auto beat = doc.getSong().getPatterns().back().getId();
        for (int b = 12; b < 80; ++b) ed.addPatternClip (kitLane, beat, bar * b);
        main.getState().view.showBars (16, bar, 0);
        main.getState().changed();
    }

    /** One kind of drag: from a point, so many pixels a step, and what must have happened. */
    struct Phase
    {
        juce::String name;
        juce::ModifierKeys mods;
        juce::Point<float> from, perStep;
        bool edits = true;                       // changes the song (and undo puts it back)
        std::function<void()> prepare;
    };

    juce::MouseEvent event (juce::Point<float> p) const
    {
        const auto t = juce::Time::getCurrentTime();
        const auto& ph = phases[(size_t) phase];
        return { juce::Desktop::getInstance().getMainMouseSource(), p, ph.mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &canvas, &canvas, t, ph.from, t, 1, true };
    }

    void begin()
    {
        auto& s = main.getState();
        const auto bar = s.map().ticksPerBar();
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier), middle (juce::ModifierKeys::middleButtonModifier);
        phases.push_back ({ "Pan (middle mouse)", middle, { (float) canvas.getWidth() - 20.0f, (float) canvas.getHeight() * 0.5f }, { -7.0f, 0.0f }, false, {} });

        // The other drags work on the first Pad track and Hook Vox's comp, scrolled to the top of
        // the lanes, eight bars across the window.
        auto rowTop = [&s] (const juce::String& name)
        {
            for (auto& r : s.layoutRows()) if (r.track.getName() == name) return std::make_pair (r.y, r.mainHeight);
            return std::make_pair (0, 0);
        };
        auto show = [this, &s, rowTop, bar] (const juce::String& name)
        {
            s.view.setPixelsPerTick (canvas.getWidth() / (bar * 8.0));
            s.view.setScrollTick (name == "Hook Vox" ? bar * 3.0 : 0.0);
            s.verticalScroll = rowTop (name).first;
            s.clearSelection();
            s.changed();
        };
        const float barPx = (float) canvas.getWidth() / 8.0f;
        const float h = (float) rowTop ("Pad 1").second;
        const float right = barPx * 4.0f;          // where Pad 1's second clip ends and its third starts
        auto pad = [show] { show ("Pad 1"); };
        auto padAll = [this, show, &s]
        {
            show ("Pad 1");
            for (auto& r : s.layoutRows())
                if (r.track.getName().startsWith ("Pad"))
                    for (auto& c : r.lane (r.laneId).getClips()) s.selectedClips.insert (c.getId());
        };
        phases.push_back ({ "Move one clip", left, { barPx * 3.0f, h * 0.7f }, { 4.0f, 0.0f }, true, pad });
        phases.push_back ({ "Move 320 clips", left, { barPx * 3.0f, h * 0.7f }, { 4.0f, 0.0f }, true, padAll });
        phases.push_back ({ "Trim a clip", left, { right + 4.0f, h * 0.6f }, { 1.5f, 0.0f }, true, pad });
        phases.push_back ({ "Fade a clip", left, { right + 4.0f, 6.0f }, { 1.5f, 0.0f }, true, pad });
        phases.push_back ({ "Move a comp edge", left.withFlags (juce::ModifierKeys::altModifier),   // Alt: no snap, so every step edits
                             { barPx * 2.0f, h * 0.6f }, { 1.0f, 0.0f }, true, [show] { show ("Hook Vox"); } });
        startPhase();
    }

    void startPhase()
    {
        auto& ph = phases[(size_t) phase];
        if (ph.prepare) ph.prepare();
        juce::MessageManager::callAsync ([self = shared_from_this()]
        {
            auto& s = self->main.getState();
            self->songBefore = s.getDocument().getTree().toXmlString();
            self->scrollPxAtStart = s.view.getScrollTick() * s.view.getPixelsPerTick();
            self->canvas.mouseDown (self->event (self->phases[(size_t) self->phase].from));
            self->step (0);
        });
    }

    void finishPhase()
    {
        const auto ph = phases[(size_t) phase];
        auto& s = main.getState();
        const double moved = s.view.getScrollTick() * s.view.getPixelsPerTick() - scrollPxAtStart;
        canvas.mouseUp (event (ph.from + ph.perStep * (float) steps));
        const auto songAfter = s.getDocument().getTree().toXmlString();
        bool good = ph.edits ? songAfter != songBefore : songAfter == songBefore && std::abs (moved - steps * 7.0) < 1.0;
        if (ph.edits)
        {
            s.getDocument().undoLast();            // one undo takes back the whole drag
            good = good && s.getDocument().getTree().toXmlString() == songBefore;
        }
        ok = ok && good;
        work.print ((ph.name + (good ? "" : "  (WRONG RESULT)")).toRawUTF8());
        work.ms.clear();
        if (++phase < (int) phases.size()) { startPhase(); return; }
        timelinePaint.print ("Drawing the timeline");
        windowPaint.print ("Drawing the whole window");
        done (ok);
    }

    void step (int i)
    {
        if (i == steps) { finishPhase(); return; }
        const auto& ph = phases[(size_t) phase];
        const auto t0 = now();
        canvas.mouseDrag (event (ph.from + ph.perStep * (float) (i + 1)));
        // Runs after the refresh the drag asked for (posted before this).
        juce::MessageManager::callAsync ([self = shared_from_this(), i, t0]
        {
            const auto t1 = now();
            self->work.ms.push_back (t1 - t0);
            auto& timeline = self->main.getTimeline();
            timeline.createComponentSnapshot (timeline.getLocalBounds(), true, 1.0f);
            const auto t2 = now();
            self->timelinePaint.ms.push_back (t2 - t1);
            if (self->phase == 0)
            {
                self->main.createComponentSnapshot (self->main.getLocalBounds(), true, 1.0f);
                self->windowPaint.ms.push_back (now() - t2);
            }
            self->step (i + 1);
        });
    }

    static constexpr int steps = 60;
    MainComponent& main;
    LaneCanvas& canvas;
    std::function<void (bool)> done;
    std::vector<Phase> phases;
    int phase = 0;
    bool ok = true;
    juce::String songBefore;
    double scrollPxAtStart = 0.0;
    Timings work, timelinePaint, windowPaint;
};
} // namespace

void runPanCheck (MainComponent& main, const juce::File& extraLibraryFolder, std::function<void (bool)> done)
{
    auto check = std::make_shared<PanCheck> (main, std::move (done));
    check->fillSong();
    std::printf ("Window %d x %d. Time from each mouse move until the window is ready for the next:\n", main.getWidth(), main.getHeight());
    if (extraLibraryFolder.isDirectory()) main.addLibraryFolder (extraLibraryFolder);
    main.waitForLibrary (60000);
    main.createComponentSnapshot (main.getLocalBounds());        // asks for the waveforms
    juce::Timer::callAfterDelay (2500, [check] { check->begin(); });
}
} // namespace campus
