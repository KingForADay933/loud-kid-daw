// LKA Campus app entry point. AGPLv3.
//
//   Campus                         opens with a new song
//   Campus "<song>.campus"         opens that song
//   Campus --demo                  writes the "Late Bus" sample song to a temp folder and opens it
//   Campus --screenshot out.png [--scene N] [--size 1600x900]
//                                  scenes: 1-3 timeline tools, 4 new song, 5 step grid,
//                                  6 piano roll, 7 step grid maximised, 8 mixer, 9 mixer maximised
//                                  opens the demo, saves a picture of the window, then quits
//   Campus --no-audio              runs without the audio engine (silent; the playhead still moves)
//   Campus --bounce out.wav [--seconds N] [--pattern] [song.campus]
//                                  plays the song (or the demo) through the engine offline, no
//                                  audio device (Song mode, or Pattern mode with --pattern), and
//                                  writes what it heard: a check that Campus
//                                  makes sound on a PC without an interface, and in CI
#include "BuiltinInstruments.h"
#include "DemoSong.h"
#include "EngineTransport.h"
#include "MainComponent.h"
#include "StarterKit.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace campus
{
class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow (std::unique_ptr<MainComponent> c)
        : juce::DocumentWindow ("Campus", Pal::bg(), juce::DocumentWindow::allButtons)
    {
        content = c.get();
        setUsingNativeTitleBar (true);
        setContentOwned (c.release(), true);
        setMenuBar (content);
        content->onTitleChanged = [this] (const juce::String& t) { setName (t); };
        setResizable (true, true);
        setResizeLimits (960, 600, 10000, 10000);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        content->grabKeyboardFocus();
    }

    ~MainWindow() override { setMenuBar (nullptr); }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    MainComponent& getMain() { return *content; }

private:
    MainComponent* content = nullptr;
};

class CampusApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Campus"; }
    const juce::String getApplicationVersion() override { return CAMPUS_VERSION; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String& commandLine) override
    {
        auto args = juce::StringArray::fromTokens (commandLine, true);
        args.trim();
        args.removeEmptyStrings();
        for (auto& a : args) a = a.unquoted();

        const int shotIndex = args.indexOf ("--screenshot");
        if (const int bounceIndex = args.indexOf ("--bounce"); bounceIndex >= 0)
        {
            const int secondsIndex = args.indexOf ("--seconds");
            juce::File song;
            for (auto& a : args) if (a.endsWithIgnoreCase (".campus")) song = juce::File::getCurrentWorkingDirectory().getChildFile (a);
            const int r = bounce (juce::File::getCurrentWorkingDirectory().getChildFile (args[bounceIndex + 1]), song,
                                  secondsIndex >= 0 ? args[secondsIndex + 1].getDoubleValue() : 12.0,
                                  args.contains ("--pattern"));
            setApplicationReturnValue (r);
            quit();
            return;
        }

        std::unique_ptr<Transport> transport;
        EngineTransport* engineTransport = nullptr;
        if (shotIndex < 0 && ! args.contains ("--no-audio"))
        {
            auto et = std::make_unique<EngineTransport> (makeBuiltinFactory());
            engineTransport = et.get();
            transport = std::move (et);
        }
        else
        {
            transport = std::make_unique<StubTransport>();
        }

        window = std::make_unique<MainWindow> (std::make_unique<MainComponent> (std::move (transport)));
        auto& main = window->getMain();
        if (engineTransport != nullptr)
            main.onShowAudioSettings = [engineTransport] { showAudioSettings (*engineTransport); };

        if (args.contains ("--demo") || shotIndex >= 0)
        {
            auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("Campus demo " + juce::String (juce::Time::getCurrentTime().toMilliseconds()));
            auto file = writeDemoSong (folder);
            if (file.existsAsFile()) main.openFile (file);
        }
        else
        {
            for (auto& a : args)
                if (a.endsWithIgnoreCase (".campus") && juce::File (a).existsAsFile()) main.openFile (juce::File (a));
        }

        if (shotIndex >= 0)
        {
            screenshotFile = juce::File::getCurrentWorkingDirectory().getChildFile (args[shotIndex + 1]);
            const int sizeIndex = args.indexOf ("--size");
            if (sizeIndex >= 0)
            {
                auto wh = juce::StringArray::fromTokens (args[sizeIndex + 1], "x", "");
                window->setSize (wh[0].getIntValue(), wh[1].getIntValue());
            }
            const int sceneIndex = args.indexOf ("--scene");
            setUpScene (main, sceneIndex >= 0 ? args[sceneIndex + 1].getIntValue() : 1);
            juce::Timer::callAfterDelay (2500, [this] { takeScreenshot(); });
        }
    }

    void shutdown() override
    {
        if (window != nullptr) window->getMain().getSession().closeCleanly();
        window = nullptr;
    }

    void systemRequestedQuit() override
    {
        if (window == nullptr) { quit(); return; }
        window->getMain().checkUnsavedThen ([] { juce::JUCEApplication::getInstance()->quit(); });
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    /** Options > Audio settings: the driver (ASIO first), interface, rate and buffer. Saved per PC
        when the window closes. */
    static void showAudioSettings (EngineTransport& t)
    {
        struct Settings final : juce::AudioDeviceSelectorComponent
        {
            explicit Settings (EngineTransport& tr)
                : juce::AudioDeviceSelectorComponent (tr.deviceManager(), 0, 64, 0, 64, true, false, true, false),
                  transport (tr) { setSize (560, 440); }
            ~Settings() override { transport.saveDeviceSettings(); }
            EngineTransport& transport;
        };
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new Settings (t));
        o.dialogTitle = "Audio settings";
        o.dialogBackgroundColour = Pal::surface();
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    /** --bounce: the engine with no device, driven block by block like a sound card would. */
    static int bounce (const juce::File& out, juce::File songFile, double seconds, bool patternMode)
    {
        if (songFile == juce::File())
            songFile = writeDemoSong (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                          .getChildFile ("Campus bounce " + juce::String (juce::Time::getCurrentTime().toMilliseconds())));
        SongSession session;
        auto opened = session.open (songFile);
        if (opened.result.failed()) { std::printf ("Could not open %s: %s\n", songFile.getFullPathName().toRawUTF8(), opened.result.getErrorMessage().toRawUTF8()); return 1; }
        auto& doc = session.getDocument();
        kit::fillEmptyKits (doc);
        SongEditor (doc).setPlayMode (patternMode ? PlayMode::pattern : PlayMode::song);
        std::printf ("Starter kit: %s\n", kit::folder() == juce::File() ? "NOT FOUND" : kit::folder().getFullPathName().toRawUTF8());

        constexpr double rate = 48000.0;
        constexpr int block = 128;
        engine::Engine eng (makeBuiltinFactory());
        eng.onProblem = [] (const juce::String& t) { std::printf ("Engine problem: %s\n", t.toRawUTF8()); };
        eng.prepare (rate, block, 2, 2);
        eng.core().setDeviceRunning (true);
        eng.attach (doc, session.getFolder()->getFolder());
        eng.rebuildNow();
        eng.locate (0);
        eng.play();

        const int total = (int) (seconds * rate);
        juce::AudioBuffer<float> mix (2, total), io (2, block);
        mix.clear();
        float peak = 0.0f, lastQuarterPeak = 0.0f;
        for (int done = 0; done < total; done += block)
        {
            const int n = juce::jmin (block, total - done);
            io.clear();
            eng.diskReader().serviceAllNow();   // the disk reader's work, done in step (no threads)
            eng.core().process (io.getArrayOfReadPointers(), 2, io.getArrayOfWritePointers(), 2, n);
            for (int c = 0; c < 2; ++c) mix.copyFrom (c, done, io, c, 0, n);
            peak = juce::jmax (peak, io.getMagnitude (0, n));
            if (done >= total * 3 / 4) lastQuarterPeak = juce::jmax (lastQuarterPeak, io.getMagnitude (0, n));
            eng.service();
        }
        std::printf ("Engine: playing %d, position %.2f s, underruns %llu, graph swaps %llu, load max %.2f\n",
                     eng.isPlaying() ? 1 : 0, (double) eng.getPosition() / rate,
                     (unsigned long long) eng.core().stats.underrunEvents.load(),
                     (unsigned long long) eng.core().stats.graphSwaps.load(), (double) eng.core().stats.loadMax.load());
        eng.stop();
        eng.core().setDeviceRunning (false);
        eng.detach();

        out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (out);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr) { std::printf ("Could not write %s\n", out.getFullPathName().toRawUTF8()); return 1; }
        writer->writeFromAudioSampleBuffer (mix, 0, total);
        writer.reset();
        std::printf ("Wrote %s: %.1f s, peak %.1f dBFS\n", out.getFullPathName().toRawUTF8(), seconds, juce::Decibels::gainToDecibels (peak));
        session.getDocument().markSaved();
        session.closeCleanly();
        // Fails when it is silent, or goes silent before the end (it once played one loop and stopped).
        if (lastQuarterPeak <= 0.001f) std::printf ("FAILED: silent in the last quarter\n");
        return peak > 0.001f && lastQuarterPeak > 0.001f ? 0 : 2;
    }

    /** Screenshot scenes for review (the owner often reviews from a phone). */
    static void setUpScene (MainComponent& main, int scene)
    {
        auto& s = main.getState();
        const auto map = s.map();
        const auto bar = map.ticksPerBar();
        s.view.showBars (12, bar, 0);
        s.view.setScrollTick (0);
        s.setPlayheadTick (bar * 5 + ticksPerQuarter * 2);
        auto rows = s.layoutRows();
        auto clipsOf = [&] (size_t row) { return Lane (s.getDocument().getSong().findById (rows[row].laneId)).getClips(); };
        if (scene == 1)
        {
            // A selected vocal clip, Draw tool.
            if (rows.size() > 2 && ! clipsOf (2).empty()) s.selectedClips = { clipsOf (2).front().getId() };
        }
        else if (scene == 2)
        {
            // Smart tool with a Ctrl-drag range across the guitar and vocal tracks.
            s.tools.setCurrent (Tool::smart);
            s.range = { bar * 6, bar * 8, { rows[1].track.getId(), rows[2].track.getId() } };
        }
        else if (scene == 3)
        {
            // Zoomed in on the guitar crossfade, Slice tool.
            s.tools.setCurrent (Tool::slice);
            s.view.showRange (bar * 3, bar * 5);
            if (! clipsOf (1).empty()) s.selectedClips = { clipsOf (1).back().getId() };
        }
        else if (scene == 4)
        {
            // A new, empty song.
            main.getSession().newSong();
        }
        else if (scene == 8 || scene == 9)
        {
            // The mixer (Spec 10): a Reverb FX bus with vocal sends, Duck on the guitar loop
            // sidechained from the kit. 8: bottom panel, Vocal 1's routing. 9: maximised, the kit's.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto song = doc.getSong();
            auto find = [&] (const char* name) { for (auto& t : doc.getSong().getTracks()) if (t.getName() == name) return t.getId(); return juce::String(); };
            const auto reverb = mixer::addFxBus (doc);
            ed.renameTrack (reverb, "Room Verb");
            for (auto& [name, db, fader, pan] : std::vector<std::tuple<const char*, double, double, double>> {
                     { "Vocal 1", -12.0, 0.0, 0.0 }, { "Ad-libs", -8.5, -6.5, -0.36 }, { "Guitar loop", -14.0, -11.0, 0.4 }, { "Kit", -100.0, -2.0, 0.0 } })
            {
                const auto id = find (name);
                for (auto& snd : doc.getSong().findTrack (id).getStrip().getSends())
                    if (snd.getTarget() == reverb && db > -99.0) ed.setSendLevel (id, snd.getId(), db);
                ed.setFader (id, fader);
                ed.setPan (id, pan);
            }
            ed.setFader (reverb, -4.0);
            mixer::sidechainTo (doc, find ("Kit"), find ("Guitar loop"));
            auto& m = main.getMixer();
            m.setDemoMeters (true);
            main.setMixerOpen (true, scene == 9);
            m.selectStrip (find (scene == 8 ? "Vocal 1" : "Kit"));
        }
        else if (scene == 10 || scene == 11)
        {
            // 10: Hook Vox's take lanes and comp (Spec 8), a comp segment selected and a boundary's
            // crossfade showing. 11: the Add vocal booth panel over the same view.
            for (auto& r : rows)
                if (r.track.getName() != "Hook Vox") s.trackHeights[r.track.getId()] = 40;
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            s.view.showRange (bar * 3 + ticksPerQuarter * 2, bar * 9);
            s.setPlayheadTick (bar * 6 + ticksPerQuarter);
            for (auto& r : s.layoutRows())
                if (r.track.getName() == "Hook Vox")
                {
                    s.selectedTracks = { r.track.getId() };
                    s.selectedTakeTrack = r.track.getId();
                    s.selectedCompSegment = 1;
                    auto comp = r.track.getComp();
                    if (comp.size() > 1) s.selectedTake = comp[1].take;
                    SongEditor (s.getDocument()).setPunch (bar * 6, bar * 7, true);
                }
            main.resized();
            if (scene == 11) main.showBoothPanel();
        }
        else if (scene >= 5 && scene <= 7)
        {
            // 5: the step grid on Beat 2. 6: the piano roll on its Keys row. 7: the grid maximised.
            auto& doc = s.getDocument();
            auto song = doc.getSong();
            auto kit = song.getTracks().front();
            Pattern beat2;
            for (auto& p : song.getPatterns()) if (p.getName() == "Beat 2") beat2 = p;
            if (beat2.isValid())
            {
                auto keys = kit.getRows()[7].getId();
                SongEditor ed (doc);
                // A small chord line for the picture (C minor-ish over two bars of the loop).
                std::vector<int> old;
                for (auto& rn : patterns::rowNotes (beat2, keys)) old.push_back (rn.index);
                ed.removeNotes (beat2.getId(), old);
                ed.addNotes (beat2.getId(), { { keys, 0, 720, 96, 60, false }, { keys, 0, 720, 84, 63, false }, { keys, 0, 720, 80, 67, false },
                                              { keys, 960, 480, 90, 58, false }, { keys, 960, 480, 80, 62, false }, { keys, 960, 480, 76, 65, false },
                                              { keys, 1920, 960, 92, 56, false }, { keys, 1920, 960, 82, 60, false }, { keys, 1920, 960, 78, 63, false },
                                              { keys, 3000, 360, 100, 67, true }, { keys, 3360, 240, 70, 66, false } });
                ed.setKey ("C", "minor");
                main.openPattern (beat2.getId());
                if (scene == 6) main.openPianoRoll (beat2.getId(), keys);
                if (scene == 7) main.getBottomPanel().setMaximised (true);
                s.setPlayheadTick (bar * 4 + ticksPerQuarter * 2);
            }
        }
        s.changed();
    }

    void takeScreenshot()
    {
        auto& main = window->getMain();
        auto img = main.createComponentSnapshot (main.getLocalBounds(), true, 2.0f);
        screenshotFile.deleteFile();
        juce::FileOutputStream out (screenshotFile);
        juce::PNGImageFormat png;
        const bool ok = out.openedOk() && png.writeImageToStream (img, out);
        out.flush();
        std::printf ("%s %s\n", ok ? "Wrote" : "Could not write", screenshotFile.getFullPathName().toRawUTF8());
        main.getSession().getDocument().markSaved();
        setApplicationReturnValue (ok ? 0 : 1);
        quit();
    }

    std::unique_ptr<MainWindow> window;
    juce::File screenshotFile;
};
} // namespace campus

START_JUCE_APPLICATION (campus::CampusApplication)
