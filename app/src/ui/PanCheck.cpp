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

    juce::MouseEvent event (juce::Point<float> p) const
    {
        const auto t = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::middleButtonModifier),
                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &canvas, &canvas, t, start, t, 1, true };
    }

    void begin()
    {
        start = { (float) canvas.getWidth() - 20.0f, (float) canvas.getHeight() * 0.5f };
        canvas.mouseDown (event (start));
        const auto& s = main.getState();
        scrollPxAtStart = s.view.getScrollTick() * s.view.getPixelsPerTick();
        scrollYAtStart = s.verticalScroll;
        step (0);
    }

    void step (int i)
    {
        if (i == steps)
        {
            // The song must have stayed under the mouse: 700 px along, 19 px down.
            const auto& s = main.getState();
            const double moved = s.view.getScrollTick() * s.view.getPixelsPerTick() - scrollPxAtStart;
            const bool followed = std::abs (moved - steps * 7.0) < 1.0 && s.verticalScroll - scrollYAtStart == (steps - 1) % 20;
            canvas.mouseUp (event (start));
            std::printf ("Window %d x %d, %d steps\n", main.getWidth(), main.getHeight(), steps);
            std::printf ("%s\n", followed ? "The view followed the mouse" : "WRONG: the view did not follow the mouse");
            work.print ("Each mouse move, until handled");
            timelinePaint.print ("Drawing the timeline");
            windowPaint.print ("Drawing the whole window");
            done (followed);
            return;
        }
        const auto t0 = now();
        canvas.mouseDrag (event (start - juce::Point<float> ((float) (i + 1) * 7.0f, (float) (i % 20))));
        // Runs after the refresh the drag asked for (posted before this).
        juce::MessageManager::callAsync ([self = shared_from_this(), i, t0]
        {
            const auto t1 = now();
            auto& timeline = self->main.getTimeline();
            timeline.createComponentSnapshot (timeline.getLocalBounds(), true, 1.0f);
            const auto t2 = now();
            self->main.createComponentSnapshot (self->main.getLocalBounds(), true, 1.0f);
            const auto t3 = now();
            self->work.ms.push_back (t1 - t0);
            self->timelinePaint.ms.push_back (t2 - t1);
            self->windowPaint.ms.push_back (t3 - t2);
            self->step (i + 1);
        });
    }

    static constexpr int steps = 100;
    MainComponent& main;
    LaneCanvas& canvas;
    std::function<void (bool)> done;
    juce::Point<float> start;
    double scrollPxAtStart = 0.0;
    int scrollYAtStart = 0;
    Timings work, timelinePaint, windowPaint;
};
} // namespace

void runPanCheck (MainComponent& main, const juce::File& extraLibraryFolder, std::function<void (bool)> done)
{
    auto check = std::make_shared<PanCheck> (main, std::move (done));
    check->fillSong();
    if (extraLibraryFolder.isDirectory()) main.addLibraryFolder (extraLibraryFolder);
    main.waitForLibrary (60000);
    main.createComponentSnapshot (main.getLocalBounds());        // asks for the waveforms
    juce::Timer::callAfterDelay (2500, [check] { check->begin(); });
}
} // namespace campus
