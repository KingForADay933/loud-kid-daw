// LKA Campus app entry point. AGPLv3.
//
//   Campus                         opens with a new song
//   Campus "<song>.campus"         opens that song
//   Campus --demo                  writes the "Late Bus" sample song to a temp folder and opens it
//   Campus --pan-check             times dragging the timeline on a busy song (PanCheck.h)
//   Campus --screenshot out.png [--scene N] [--size 1600x900]
//                                  scenes: 1-3 timeline tools, 4 new song, 5 step grid,
//                                  6 piano roll, 7 step grid maximised, 8 mixer, 9 mixer maximised,
//                                  12 export panel, 13 Options > Plug-ins, 14 mixer with VST3 slots,
//                                  15 Pitch tab (inline VPitch), 16 piano roll chord stamp and
//                                  ghosts, 17 piano roll vocal ghosts folded to Used,
//                                  18 clip gain line and clip FX marks, 19 clip FX strip,
//                                  22 pass colours across two vocal tracks + Capture light,
//                                  23 sound browser: Similar to a kick, its row swapped (Alt+Down),
//                                  24 sound browser: search across the library with filters
//                                  26 step grid: hat rolls on the Kit, a sliding 808 under it,
//                                  27 the 808's panel (26 and 27 also save the song, for --bounce)
//                                  28 sound browser: an added sample folder keeps its subfolders
//                                  29 step grid: every kit sound on its own mixer channel (row chips),
//                                  30 the mixer with those channels
//                                  31 sound browser: a sound picked from search, highlighted in its folder
//                                  32 sound browser: Type: Kick on, the tree shows what it hides
//                                  35 pre- and post-roll in the ruler around a selection
//                                  33 detailed waveforms on tall tracks (stereo pad left over right),
//                                  34 detailed waveforms zoomed all the way in on the vocal
//                                  36 waveform height per track: a vocal stretched, the guitar squashed,
//                                  37 the same tracks at the normal height
//                                  44 auto-hide browser: tucked away at the left edge, 45 slid out
//                                  opens the demo, saves a picture of the window, then quits
//   Campus --no-audio              runs without the audio engine (silent; the playhead still moves)
//   Campus --bounce out.wav [--seconds N] [--pattern] [song.campus]
//                                  plays the song (or the demo) through the engine offline, no
//                                  audio device (Song mode, or Pattern mode with --pattern), and
//                                  writes what it heard: a check that Campus
//                                  makes sound on a PC without an interface, and in CI
//   Campus --export out.wav [--mix] [--bits 16|24|32] [song.campus]
//                                  renders the song (or the demo) the way File > Export does
//                                  (Spec 12) and prints the loudness report
//   Campus --scan-plugins          scans the VST3 folders (Spec 11) and lists what it found
#include "BuiltinInstruments.h"
#include "DemoSong.h"
#include "BuiltinInserts.h"
#include "EffectEditor.h"
#include "EngineTransport.h"
#include "ExportPanel.h"
#include "Exporter.h"
#include "Renderer.h"
#include "MainComponent.h"
#include "PanCheck.h"
#include "ClipFxStrip.h"
#include "TunedClip.h"
#include "CrashMarker.h"
#include "PluginHost.h"
#include "PluginsWindow.h"
#include "Snapshot.h"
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
        const bool panCheck = args.contains ("--pan-check");
        if (shotIndex >= 0 || panCheck)
        {
            // Screenshots never touch the user's own sound library (Spec 20).
            auto lib = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("CampusScreenshotLibrary");
            lib.deleteRecursively();
            library::LibraryIndex::setFolderOverride (lib);
        }
        pluginHost = std::make_unique<plugins::PluginHost>();   // VST3 hosting (Spec 11)

        if (const int exportIndex = args.indexOf ("--export"); exportIndex >= 0)
        {
            juce::File song;
            for (auto& a : args) if (a.endsWithIgnoreCase (".campus")) song = juce::File::getCurrentWorkingDirectory().getChildFile (a);
            const int bitsIndex = args.indexOf ("--bits");
            setApplicationReturnValue (exportSong (juce::File::getCurrentWorkingDirectory().getChildFile (args[exportIndex + 1]), song,
                                                   args.contains ("--mix"), bitsIndex >= 0 ? args[bitsIndex + 1].getIntValue() : 24));
            quit();
            return;
        }
        if (args.contains ("--scan-plugins"))
        {
            setApplicationReturnValue (scanPlugins());
            quit();
            return;
        }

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
        if (shotIndex < 0 && ! panCheck && ! args.contains ("--no-audio"))
        {
            auto et = std::make_unique<EngineTransport> (pluginHost->factory (makeBuiltinFactory()));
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
        {
            main.onShowAudioSettings = [engineTransport] { showAudioSettings (*engineTransport); };
            // Plug-in window keys (Keys: Campus / Plug-in) are one choice per PC.
            auto& settings = engineTransport->getSettings();
            main.getMixer().setPluginKeyTarget (pluginwindow::keyTargetFromString (settings.getValue ("pluginWindowKeys")));
            main.getMixer().onPluginKeyTargetChanged = [engineTransport] (pluginwindow::KeyTarget t)
            {
                engineTransport->getSettings().setValue ("pluginWindowKeys", pluginwindow::toString (t));
                engineTransport->getSettings().saveIfNeeded();
            };
        }
        if (shotIndex < 0 && ! panCheck)
        {
            main.renderFactory = pluginHost->factory (makeBuiltinFactory());
            // Spec 11: the first launch scans everything (Options > Plug-ins shows progress and
            // Skip); later launches scan only new or changed files, in the background.
            const bool first = ! pluginHost->getCatalog().hasScannedOnce();
            if (pluginHost->startScan() > 0 && first)
                PluginsPanel::show();
            offerCrashRecovery (main);
        }

        if (args.contains ("--demo") || shotIndex >= 0 || panCheck)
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

        if (panCheck)
        {
            auto valueAfter = [&args] (const char* name) { const int i = args.indexOf (name); return i >= 0 ? args[i + 1] : juce::String(); };
            auto wh = juce::StringArray::fromTokens (valueAfter ("--size"), "x", "");
            window->setSize (wh.size() == 2 ? wh[0].getIntValue() : 1920, wh.size() == 2 ? wh[1].getIntValue() : 1040);
            const auto lib = valueAfter ("--library");
            runPanCheck (main, lib.isNotEmpty() ? juce::File::getCurrentWorkingDirectory().getChildFile (lib) : juce::File(), [this] (bool followed)
            {
                setApplicationReturnValue (followed ? 0 : 1);
                window->getMain().getSession().getDocument().markSaved();
                quit();
            });
            // Stretched waveforms cover more pixels: --wave-steps 4 is 4x, 10 is the tallest (32x).
            if (const int waveSteps = valueAfter ("--wave-steps").getIntValue(); waveSteps != 0)
                for (auto& r : main.getState().layoutRows())
                    if (TimelineState::hasWaveforms (r.track)) main.getState().setWaveSteps (r.track.getId(), waveSteps);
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
        shotComponent = nullptr;
        shotInsert = nullptr;
        if (window != nullptr)
        {
            window->getMain().saveViewSizes();
            window->getMain().getSession().closeCleanly();
        }
        window = nullptr;
        pluginHost = nullptr;   // a normal quit clears the plug-in crash marker
    }

    void systemRequestedQuit() override
    {
        if (window == nullptr) { quit(); return; }
        window->getMain().checkUnsavedThen ([] { juce::JUCEApplication::getInstance()->quit(); });
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    /** Spec 11: Campus died inside a plug-in last time. Offer (never force) to open songs with it
        bypassed; a plug-in that crashed Campus twice is also offered for the blocked list. */
    void offerCrashRecovery (MainComponent& main)
    {
        const auto name = pluginHost->getLastCrash();
        if (name.isEmpty()) return;
        if (pluginHost->lastCrashWasLoading())
        {
            pluginHost->clearLastCrash();
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::WarningIcon)
                                              .withTitle ("Campus closed unexpectedly")
                                              .withMessage (name + " crashed Campus while it was loading, so it is now blocked. Your autosave is safe, and songs that use it still open, with its slot silent or passed through.\n\n"
                                                            "After updating or repairing it, use Try again in Options > Plug-ins.")
                                              .withButton ("OK", 1), nullptr);
            return;
        }
        const int count = plugins::CrashMarker::get().crashCount (name);
        auto opts = juce::MessageBoxOptions()
                        .withIconType (juce::MessageBoxIconType::WarningIcon)
                        .withTitle ("Campus closed unexpectedly")
                        .withMessage ("Campus closed while " + name + " was running. Your autosave and the takes recorded so far are safe.\n\n"
                                      "Open songs with " + name + " bypassed?" + (count >= 2 ? "\n\nIt has crashed Campus " + juce::String (count) + " times." : juce::String()))
                        .withButton ("Bypass it", 1)
                        .withButton ("Leave it on", 0);
        if (count >= 2) opts = opts.withButton ("Block it", 2);
        auto sp = juce::Component::SafePointer<MainComponent> (&main);
        juce::AlertWindow::showAsync (opts, [this, sp, name] (int r)
        {
            if (sp == nullptr) return;
            if (r == 1) { sp->bypassPluginOnOpen = name; sp->getSession().onSongReplaced(); }
            if (r == 2 && pluginHost != nullptr) { pluginHost->block (name); sp->bypassPluginOnOpen = name; sp->getSession().onSongReplaced(); }
            if (pluginHost != nullptr) pluginHost->clearLastCrash();
        });
    }

    /** --export: what File > Export does, from the command line (CI runs it). */
    int exportSong (const juce::File& out, juce::File songFile, bool mixOnly, int bits)
    {
        if (songFile == juce::File())
            songFile = writeDemoSong (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                          .getChildFile ("Campus export " + juce::String (juce::Time::getCurrentTime().toMilliseconds())));
        SongSession session;
        auto opened = session.open (songFile);
        if (opened.result.failed()) { std::printf ("Could not open %s: %s\n", songFile.getFullPathName().toRawUTF8(), opened.result.getErrorMessage().toRawUTF8()); return 1; }
        auto& doc = session.getDocument();
        kit::fillEmptyKits (doc);
        SongEditor (doc).setPlayMode (PlayMode::song);

        Exporter::Job job;
        job.doc = &doc;
        job.songFolder = session.getFolder()->getFolder();
        job.factory = pluginHost != nullptr ? pluginHost->factory (makeBuiltinFactory()) : makeBuiltinFactory();
        job.settings.mixOnly = mixOnly;
        job.settings.bits = bits == 16 || bits == 32 ? bits : 24;
        // Inline VPitch (Spec 14): tuned clips export tuned. Building a snapshot queues the
        // analysis of any tuned clip whose cache is missing; wait for those first.
        pitch::PitchAnalyses analyses;
        pitch::TunedClips tuned (analyses);
        analyses.setSongFolder (job.songFolder);
        engine::SnapshotOptions o;
        o.clipProcessor = tuned.source();
        job.range = { 0, engine::makeSnapshot (doc.getSong(), job.songFolder, o).contentEnd };
        analyses.waitUntilIdle (600000);
        job.clipProcessor = tuned.source();
        job.target = out;
        Exporter ex (job);
        if (auto r = ex.begin(); r.failed()) { std::printf ("Export failed: %s\n", r.getErrorMessage().toRawUTF8()); return 1; }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (ex.renderSome (100)) {}
        if (ex.getResult().failed()) { std::printf ("Export failed: %s\n", ex.getResult().getErrorMessage().toRawUTF8()); return 1; }
        const auto& rep = ex.getReport();
        std::printf ("%s\nRendered in %.1f s (latency trimmed: %d samples)\n", rep.toText().toRawUTF8(),
                     (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, ex.getTrimmedLatency());
        doc.markSaved();
        session.closeCleanly();
        // Fails when the file is silent.
        return rep.integratedLufs > -70.0 ? 0 : 2;
    }

    /** --scan-plugins: scans in the foreground and prints the catalog. */
    int scanPlugins()
    {
        auto& cat = pluginHost->getCatalog();
        const auto onDisk = plugins::PluginScanner::listFiles (cat.searchPath());
        cat.forgetMissing (onDisk);
        auto scan = plugins::helperScanner (plugins::PluginHost::helperExe(), plugins::slowScanTimeoutMs);
        for (auto& s : onDisk)
            if (cat.filesToScan ({ s }).size() > 0)
            {
                std::printf ("Scanning %s\n", s.file.toRawUTF8());
                cat.applyScan (s, scan (s.file, {}));
            }
        cat.setScannedOnce();
        cat.save();
        for (auto& d : cat.effects())     std::printf ("  effect      %s (%s) %s\n", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), plugins::classIdOf (d).toRawUTF8());
        for (auto& d : cat.instruments()) std::printf ("  instrument  %s (%s) %s\n", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), plugins::classIdOf (d).toRawUTF8());
        for (auto& b : cat.getBlocked())  std::printf ("  blocked     %s: %s\n", (b.name.isNotEmpty() ? b.name : b.stamp.file).toRawUTF8(), b.reason.toRawUTF8());
        return 0;
    }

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
    void setUpScene (MainComponent& main, int scene)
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
        else if (scene == 12)
        {
            // File > Export (Spec 12), with a loop range set so "Loop range" is offered.
            SongEditor (s.getDocument()).setLoop (0, s.map().ticksPerBar() * 8, false);
            ExportPanel::Context c;
            c.doc = &s.getDocument();
            if (auto* f = main.getSession().getFolder()) c.songFolder = f->getFolder();
            c.songName = main.getSession().getSongName();
            c.loop = { 0, 48000 * 8 };
            shotComponent = std::make_unique<ExportPanel> (std::move (c));
        }
        else if (scene == 13)
        {
            shotComponent = std::make_unique<PluginsPanel>();
        }
        else if (scene == 14)
        {
            // VST3s in the mixer (Spec 11) on a PC that does not have them: the slots and their
            // settings are kept and marked "missing"; the Kit's instrument slot shows its name.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto find = [&] (const char* name) { for (auto& t : doc.getSong().getTracks()) if (t.getName() == name) return t.getId(); return juce::String(); };
            ed.setInsertPlugin (find ("Vocal 1"), 1, { "1A2B3C4D", "Shimmer Verb", "Example Audio", "2.1" });
            ed.setInsertPlugin (find ("Guitar loop"), 0, { "5E6F7A8B", "Tape Echo", "Example Audio", "1.0" });
            const auto keys = ed.addTrack (TrackType::instrument, "Keys");
            ed.setInstrument (keys, { "0C0FFEE0", "Grand Piano", "Example Audio", "3.0" });
            auto& m = main.getMixer();
            m.setDemoMeters (true);
            main.setMixerOpen (true, true);
            m.selectStrip (find ("Vocal 1"));
        }
        else if (scene == 8 || scene == 9)
        {
            // The mixer (Spec 10): a Reverb FX bus with vocal sends, Duck on the guitar loop
            // sidechained from the kit. 8: bottom panel, Vocal 1's routing. 9: maximised, the kit's.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto song = doc.getSong();
            auto find = [&] (const char* name) { for (auto& t : doc.getSong().getTracks()) if (t.getName() == name) return t.getId(); return juce::String(); };
            const auto reverb = find ("Reverb");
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
                if (r.track.getName() != "Hook Vox") s.trackSizes.setTrackHeight (r.track.getId(), 40);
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
        else if (scene == 22)
        {
            // 22 (Spec 19): a double recorded in passes 1 and 3 with Hook Vox. Each pass has one
            // colour and number ("P1", "P3") on both tracks. The Capture light is on.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto song = doc.getSong();
            Track hookVox;
            for (auto& t : song.getTracks()) if (t.getName() == "Hook Vox") hookVox = t;
            if (hookVox.isValid())
            {
                const auto dbl = ed.addVocalBooth ("Hook Double", "in2", false, false);
                auto takes = hookVox.getTakes();
                for (size_t i = 0; i < takes.size(); ++i)
                {
                    if (i == 1) continue;   // the punch pass was the lead only
                    auto clip = takes[i].getClips().front();
                    auto af = song.findAudioFile (clip.getSource());
                    RecordedFile rf { af.getFile(), af.getHash(), af.getChannels(), af.getLength() };
                    ed.recordPass (dbl, rf, { { clip.getStart(), clip.getOffset(), clip.getLength() } }, takes[i].getPassId());
                }
            }
            for (auto& r : s.layoutRows())
                if (r.track.getName() != "Hook Vox" && r.track.getName() != "Hook Double") s.trackSizes.setTrackHeight (r.track.getId(), 40);
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            s.view.showRange (bar * 3 + ticksPerQuarter * 2, bar * 9);
            main.resized();
        }
        else if (scene == 18 || scene == 19)
        {
            // Spec 17. 18: the clip gain line shown; Hook Vox's hook take levelled with a dip, a comp
            // FX range (the bar over bars 6 to 7), and the guitar loop at -3 dB with clip FX.
            // 19: that clip's clip FX strip.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto song = doc.getSong();
            juce::String guitarClip, hookTrack;
            for (auto& r : rows)
            {
                if (r.track.getName() == "Guitar loop" && ! clipsOf ((size_t) (&r - rows.data())).empty())
                    guitarClip = clipsOf ((size_t) (&r - rows.data())).back().getId();
                if (r.track.getName() == "Hook Vox") hookTrack = r.track.getId();
                if (r.track.getName() != "Hook Vox") s.trackSizes.setTrackHeight (r.track.getId(), 52);
            }
            if (guitarClip.isNotEmpty())
            {
                ed.setClipGain (guitarClip, -3.0);
                ed.setInsert (guitarClip, 0, InsertType::vstrip);
                ed.setInsertPlugin (guitarClip, 1, { "5E6F7A8B", "Tape Echo", "Example Audio", "1.0" });
            }
            auto hook = song.findTrack (hookTrack);
            for (auto& take : hook.getTakes())
                for (auto& c : take.getClips())
                {
                    const auto o = c.getOffset(), len = c.getLength();
                    juce::Array<juce::var> pts;
                    auto pt = [&] (juce::int64 at, double db, double curve = 0.0)
                    { juce::Array<juce::var> p { juce::var (o + at), juce::var (db) }; if (curve != 0.0) p.add (curve); pts.add (juce::var (p)); };
                    pt (0, 0.0); pt (len * 3 / 10, 0.0, 0.6); pt (len * 4 / 10, -7.5); pt (len * 5 / 10, -7.5, -0.5); pt (len * 6 / 10, 2.0); pt (len - 1, 2.0);
                    ed.setClipGainLine (c.getId(), juce::var (pts));
                }
            if (hookTrack.isNotEmpty())
            {
                const auto range = ed.addFxRange (hookTrack, map.ticksToSamples (bar * 6), map.ticksToSamples (bar * 7) - map.ticksToSamples (bar * 6));
                ed.setInsertPlugin (range, 0, { "1A2B3C4D", "Shimmer Verb", "Example Audio", "2.1" });
                s.selectedTracks = { hookTrack };
            }
            s.showGainLine = true;
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            s.view.showRange (bar * 3, bar * 10);
            s.setPlayheadTick (bar * 6 + ticksPerQuarter);
            main.resized();
            if (scene == 19 && guitarClip.isNotEmpty())
                shotComponent = std::make_unique<ClipFxStrip> (main.getMixer(), guitarClip);
        }
        else if (scene == 20 || scene == 21)
        {
            // Spec 18. 20: automation lanes: the guitar loop's fader (a fade-in, a dip and a smooth
            // swell, Touch), Hook Vox's pan as a linked automation clip pair repeating as a triangle LFO,
            // and the master row's fader. 21: the mixer showing the mode chips and lane dots.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto find = [&] (const char* name) { for (auto& t : doc.getSong().getTracks()) if (t.getName() == name) return t.getId(); return juce::String(); };
            const auto gtr = find ("Guitar loop"), hook = find ("Hook Vox");
            juce::String master;
            for (auto& t : doc.getSong().getTracks()) if (t.getType() == TrackType::master) master = t.getId();
            for (auto& r : rows)
            {
                s.trackSizes.setTrackHeight (r.track.getId(), 46);
                s.foldedTakes.insert (r.track.getId());   // room for the lanes
            }
            if (gtr.isNotEmpty())
            {
                autom::Points pts { { 0.0, -40.0 }, { (double) bar * 2, -3.0 }, { (double) bar * 5, -3.0, 0.0, autom::Shape::linear },
                                    { (double) bar * 5 + ticksPerQuarter * 2, -14.0 }, { (double) bar * 6, -14.0, 0.55 }, { (double) bar * 8, 0.0 } };
                const auto lane = ed.addAutoLane (gtr, autom::ParamId::fader, {}, pts);
                ed.setAutoMode (lane, autom::Mode::touch);
                ed.addAutoLane (gtr, autom::ParamId::mute, {}, { { 0.0, 0.0, 0.0, autom::Shape::hold }, { (double) bar * 9, 1.0, 0.0, autom::Shape::hold }, { (double) bar * 9 + ticksPerQuarter * 2, 0.0, 0.0, autom::Shape::hold } });
                s.shownAutomation.insert (gtr);
            }
            if (hook.isNotEmpty())
            {
                const auto lane = ed.addAutoLane (hook, autom::ParamId::pan, {}, { { 0.0, 0.0 } });
                const auto c1 = ed.addAutoClip (lane, bar * 4, bar * 2, { { 0.0, -0.5 }, { (double) bar, 0.5 }, { (double) bar * 2, -0.5 } });
                autom::Lfo lfo;
                lfo.on = true;
                lfo.wave = autom::Wave::triangle;
                lfo.rateTicks = ticksPerQuarter;
                lfo.depth = 0.5;
                ed.setAutoClipLfo (c1, lfo);
                ed.duplicateAutoClip (c1, bar * 7);
                s.shownAutomation.insert (hook);
                s.selectedTracks = { hook };
            }
            if (master.isNotEmpty())
            {
                ed.addAutoLane (master, autom::ParamId::fader, {}, { { 0.0, 0.0 }, { (double) bar * 9, 0.0 }, { (double) bar * 10, -60.0 } });
                s.shownAutomation.insert (master);
            }
            s.view.showRange (0, bar * 11);
            s.setPlayheadTick (bar * 5 + ticksPerQuarter * 3);
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            if (scene == 21)
            {
                main.getMixer().setDemoMeters (true);
                main.setMixerOpen (true, false);
                main.getMixer().selectStrip (gtr);
            }
            main.resized();
            s.changed();
        }
        else if (scene == 15)
        {
            // The Pitch tab (Spec 14) on Hook Vox's comp, a few notes tuned and one selected.
            main.getBottomPanel().setPanelHeight (430);
            s.view.showRange (bar * 4, bar * 8);
            for (auto& r : rows)
                if (r.track.getName() == "Hook Vox")
                {
                    s.selectedTracks = { r.track.getId() };
                    main.openPitchForScene (r.track.getId());
                }
            main.resized();
        }
        else if (scene == 16 || scene == 17)
        {
            auto& doc = s.getDocument();
            auto song = doc.getSong();
            auto kit = song.getTracks().front();
            auto& ui = main.getPatternUi();
            SongEditor ed (doc);
            ed.setKey ("C", "minor");
            const auto key = patterns::SongKey::of (doc.getSong());
            main.getBottomPanel().setPanelHeight (470);
            if (scene == 16)
            {
                // 16: chords stamped on Beat 2's Keys row (Cm, Ab / C, Fm7 in C minor),
                // a Bass row as ghosts, the Chord tool hovering a 1st-inversion Gm7 on the empty last beat.
                Pattern beat2;
                for (auto& p : song.getPatterns()) if (p.getName() == "Beat 2") beat2 = p;
                if (beat2.isValid())
                {
                    const auto keys = kit.getRows()[7].getId();
                    std::vector<int> old;
                    for (auto& rn : patterns::rowNotes (beat2, keys)) old.push_back (rn.index);
                    ed.removeNotes (beat2.getId(), old);
                    std::vector<NoteData> notes;
                    auto stamp = [&] (int root, int size, int inv, juce::int64 tick, juce::int64 len)
                    {
                        patterns::ChordSettings cs;
                        cs.setSize (size);
                        cs.inversion = inv;
                        for (int n : patterns::buildChord (root, cs, key).notes) notes.push_back ({ keys, tick, len, 92, n, false });
                    };
                    stamp (60, 3, 0, 0, 900);
                    stamp (56, 3, 1, 960, 900);
                    stamp (65, 4, 0, 1920, 900);
                    ed.addNotes (beat2.getId(), notes);
                    const auto bass = ed.addRow (kit.getId(), "Bass", RowKind::note, "", 36);
                    ed.addNotes (beat2.getId(), { { bass, 0, 720, 100, 60, false }, { bass, 720, 240, 90, 63, false }, { bass, 960, 960, 100, 56, false },
                                                  { bass, 1920, 720, 100, 65, false }, { bass, 2640, 240, 90, 63, false }, { bass, 2880, 960, 100, 67, false } });
                    main.openPattern (beat2.getId());
                    main.openPianoRoll (beat2.getId(), keys);
                    ui.ghosts = PatternUi::Ghosts::thisPattern;
                    ui.chordTool = true;
                    ui.chord.setSize (4);
                    ui.chord.inversion = 1;
                    s.changed();
                    main.getPianoRoll().refresh();
                    main.getPianoRoll().showChordHoverForScene (67, 2880);
                }
            }
            else
            {
                // 17: the Keys row of the pattern under Hook Vox, the singer's notes as ghosts, folded to Used.
                Clip under;
                juce::int64 vocalFrom = 0;
                for (auto& t : song.getTracks())
                    if (t.getName() == "Hook Vox" && ! t.getComp().empty()) vocalFrom = t.getComp().front().start;
                const auto tm = song.getTempoMap();
                for (auto& lane : kit.getLanes())
                    for (auto& c : lane.getClips())
                        if (c.getKind() == ClipKind::pattern && c.getStartSamples (tm) <= vocalFrom
                            && tm.ticksToSamples (tm.samplesToTicks (c.getStartSamples (tm)) + c.getLength()) > vocalFrom)
                            under = c;
                if (under.isValid())
                {
                    s.selectedClips = { under.getId() };
                    main.openPattern (under.getSource());
                    main.openPianoRoll (under.getSource(), kit.getRows()[7].getId());
                    ui.ghosts = PatternUi::Ghosts::vocal;
                    ui.fold = patterns::Fold::used;
                    s.changed();
                    main.getPianoRoll().refresh();
                    main.settlePitchAnalyses();
                }
            }
        }
        else if (scene == 25)
        {
            // 25 (Spec 21): the Kit's first four bars rendered in place With inserts, for real
            // (the built-in instruments, offline), to "Kit render" right under it; the rendered
            // pattern clips greyed on the Kit. Hook Vox is rendering, its bar and Cancel showing.
            auto& doc = s.getDocument();
            kit::fillEmptyKits (doc);
            auto song = doc.getSong();
            auto kitTrack = song.getTracks().front();
            render::Request req;
            req.trackId = kitTrack.getId();
            for (auto& lane : kitTrack.getLanes())
                for (auto& c : lane.getClips())
                    if (c.getKind() == ClipKind::pattern && c.getStart() < bar * 4) req.clipIds.add (c.getId());
            std::vector<render::Plan> plans;
            if (render::plan (song, req, render::Scope::withInserts, plans).wasOk() && ! plans.empty() && main.getSession().getFolder() != nullptr)
            {
                Renderer::Job job;
                job.doc = &doc;
                job.songFolder = main.getSession().getFolder()->getFolder();
                job.factory = makeBuiltinFactory();
                job.plan = plans.front();
                Renderer r (job);
                if (r.begin().wasOk())
                {
                    while (r.renderSome (50)) {}
                    juce::String newTrack;
                    if (r.getResult().wasOk() && render::apply (doc, plans.front(), r.getRendered(), &newTrack).wasOk())
                        s.selectedTracks = { newTrack };
                }
            }
            for (auto& t : doc.getSong().getTracks())
                if (t.getName() == "Hook Vox") s.rendering[t.getId()] = 0.62;
            s.foldedTakes.clear();
            for (auto& r : s.layoutRows()) { s.trackSizes.setTrackHeight (r.track.getId(), 62); s.foldedTakes.insert (r.track.getId()); }
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            s.transientMessage = "Rendered 4 pattern clips on Kit to a new track (Kit R1.wav). Right-click its name for Unrender.";
            main.resized();
        }
        else if (scene == 26 || scene == 27)
        {
            // The gliding 808 and hi-hat rolls: rolls on the Kit's hats (1/32, 1/32 T, 1/64 with
            // a fade in), and a new 808 track whose pattern slides between notes.
            auto& doc = s.getDocument();
            kit::fillEmptyKits (doc);
            SongEditor ed (doc);
            auto song = doc.getSong();
            auto kitTrack = song.getTracks().front();
            Pattern beat;
            for (auto& p : song.getPatterns()) if (p.getTrackId() == kitTrack.getId()) { beat = p; break; }
            const auto hat = kitTrack.getRows()[3].getId();
            if (beat.isValid())
            {
                patterns::setStepRoll (doc, beat.getId(), hat, 3, { 120, 0, 0 });
                patterns::setStepRoll (doc, beat.getId(), hat, 7, { 80, -40, 0 });
                patterns::setStepRoll (doc, beat.getId(), hat, 11, { 120, 0, 0 });
                patterns::setStepRoll (doc, beat.getId(), hat, 14, { 60, 60, 0 });
                patterns::setStepRoll (doc, beat.getId(), hat, 15, { 40, 75, 0 });
            }
            const auto bass = ed.add808Track ("808");
            const auto p808 = ed.addPattern (bass, "808 slides");
            const auto row = doc.getSong().findTrack (bass).getRows()[0].getId();
            if (doc.getSong().findPattern (p808).getLengthTicks() < bar * 2) ed.setPatternBars (p808, 2);
            ed.addNotes (p808, { { row, 0, 720, 120, 36, true }, { row, 720, 480, 110, 39, false },
                                 { row, 1920, 960, 120, 31, true }, { row, 2880, 480, 100, 36, false },
                                 { row, 3840, 720, 120, 36, false }, { row, 4800, 480, 110, 43, true }, { row, 5280, 1200, 110, 41, false },
                                 { row, 6720, 240, 100, 36, false }, { row, 7200, 240, 100, 48, false } });
            ed.setInstrumentParam (bass, "glide", 90.0);
            ed.setInstrumentParam (bass, "drive", 35.0);
            const auto lane = doc.getSong().findTrack (bass).getLanes().front().getId();
            for (int b = 0; b < 8; b += 2) ed.addPatternClip (lane, p808, (juce::int64) b * bar);
            auto& ui = main.getPatternUi();
            main.openPattern (p808);
            if (beat.isValid()) main.openPattern (beat.getId());
            ui.showOtherTracks = true;
            ui.rollBrush = { 80, -40, 0 };
            main.getBottomPanel().setMaximised (true);
            s.setPlayheadTick (ticksPerQuarter * 3 + 120);
            if (scene == 27)
                shotComponent.reset (main.getMixer().create808Panel (bass));
            // Save, so --bounce can play it (path printed for the build notes).
            if (auto* f = main.getSession().getFolder())
            {
                SongFolder copy (f->getFolder());
                copy.save (doc, "Campus screenshot");
                std::printf ("Saved %s\n", copy.getSessionFile().getFullPathName().toRawUTF8());
            }
        }
        else if (scene == 28 || scene == 31 || scene == 32)
        {
            // An added sample folder shown as its own tree: the starter kit sorted into
            // Drums/Kicks, Drums/Snares... in a temp folder, so the picture is the same on every PC.
            auto samples = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("CampusScreenshotSamples").getChildFile ("My Samples");
            samples.deleteRecursively();
            const std::pair<const char*, const char*> layout[] {
                { "kick", "Drums/Kicks" }, { "snare", "Drums/Snares" }, { "clap", "Drums/Claps" }, { "hat", "Drums/Hats/Closed" },
                { "ohat", "Drums/Hats/Open" }, { "perc", "Drums/Percussion" }, { "808", "808s" }, { "keys", "Melodic/Keys" },
            };
            for (auto& f : kit::folder().findChildFiles (juce::File::findFiles, false, "*.wav"))
                for (auto& [prefix, sub] : layout)
                    if (f.getFileName().upToFirstOccurrenceOf ("-", false, false) == prefix)
                    {
                        auto to = samples.getChildFile (sub).getChildFile (f.getFileName());
                        to.getParentDirectory().createDirectory();
                        f.copyFileTo (to);
                    }
            main.addLibraryFolder (samples);
            juce::Thread::sleep (100);
            main.waitForLibrary (20000);
            auto& b = main.getBrowser();
            b.setExpanded (samples.getChildFile ("Melodic").getFullPathName(), true);
            b.setExpanded (samples.getChildFile ("Drums/Hats").getFullPathName(), true);
            if (scene == 28)
                b.selectPlace (samples.getChildFile ("Drums/Kicks").getFullPathName());
            else if (scene == 32)
            {
                // 32: Type: Kick on. Counts say matching/all, and open folders say what's hidden.
                b.setTypeFilter ("kick");
                b.setExpanded (samples.getChildFile ("Drums/Snares").getFullPathName(), true);
                b.selectPlace (samples.getChildFile ("Drums/Kicks").getFullPathName());
            }
            else
            {
                // 31: search, pick a result, then open its folder: the same sound is highlighted there.
                b.selectPlace (BrowserPanel::everywhere);
                b.setSearchText ("hard");
                b.pickSound (samples.getChildFile ("Drums/Kicks/kick-3-trap-hard.wav").getFullPathName());
                b.setExpanded (samples.getFullPathName(), true);
                b.setExpanded (samples.getChildFile ("Drums").getFullPathName(), true);
                b.setExpanded (samples.getChildFile ("Drums/Kicks").getFullPathName(), true);
            }
        }
        else if (scene == 29 || scene == 30)
        {
            // Kit sounds on their own mixer channels (format 9): the demo kit split, Snare left on
            // the kit. 29: the step grid's channel chips. 30: the mixer, the kick's channel picked.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            auto kit = doc.getSong().getTracks().front();
            ed.splitKitToChannels (kit.getId());
            kit = doc.getSong().findTrack (kit.getId());
            juce::String kickBus;
            for (auto& r : kit.getRows())
            {
                if (r.getName().containsIgnoreCase ("snare")) ed.setRowOutput (kit.getId(), r.getId(), {});
                if (kickBus.isEmpty() && r.getName().containsIgnoreCase ("kick")) kickBus = r.getOutput();
            }
            if (auto p = doc.getSong().getPatterns(); ! p.empty()) main.openPattern (p.front().getId());
            if (scene == 30)
            {
                main.getMixer().setDemoMeters (true);
                main.setMixerOpen (true, true);
                main.getMixer().selectStrip (kickBus);
            }
        }
        else if (scene == 33 || scene == 34)
        {
            // Detailed waveforms. 33: tall tracks, a stereo pad (left over right), the guitar
            // and the vocal showing peaks and loudness. 34: zoomed all the way in on the vocal.
            auto& doc = s.getDocument();
            SongEditor ed (doc);
            main.getBottomPanel().setPanelHeight (0);   // as small as it goes: room for the lanes
            main.resized();
            juce::String padAudio;
            const auto pad = kit::folder().getChildFile ("keys-3-trap-pad.wav");
            if (pad.existsAsFile() && main.getSession().importAudio (pad, padAudio).wasOk())
            {
                const auto t = ed.addTrack (TrackType::audio, "Pad (stereo)");
                const auto lane = doc.getSong().findTrack (t).getLanes().front().getId();
                for (int i = 0; i < 3; ++i) ed.addAudioClip (lane, padAudio, map.ticksToSamples (bar * 2 * i), LockMode::time);
            }
            for (auto& r : s.layoutRows())
            {
                const auto name = r.track.getName();
                const bool tall = name == "Pad (stereo)" || name == "Guitar loop" || name == "Vocal 1";
                s.foldedTakes.insert (r.track.getId());
                s.trackSizes.setTrackHeight (r.track.getId(), scene == 34 ? (name == "Vocal 1" ? 300 : 34) : (tall ? 130 : 34));
            }
            if (scene == 34)
            {
                // About 1/8 note across the window: one column is a few dozen samples.
                s.view.setPixelsPerTick (TimelineView::maxPixelsPerTick);
                s.view.setScrollTick ((double) (bar * 4 + ticksPerQuarter));
                s.setPlayheadTick (bar * 4 + ticksPerQuarter + ticksPerQuarter / 2);
            }
            else
            {
                s.view.showBars (8, bar, 0);
            }
        }
        else if (scene >= 50 && scene <= 53)
        {
            // Spec 25: Reverb's window in Simple (50) and Advanced (51), Delay's in both (52, 53).
            const bool advanced = scene == 51 || scene == 53;
            engine::InsertInfo info;
            info.type = scene <= 51 ? InsertType::reverb : InsertType::delay;
            shotInsert = makeBuiltinInsert (info);
            auto& effect = dynamic_cast<ModuleEffect&> (dynamic_cast<PluginInsert&> (*shotInsert).getAudioProcessor());
            for (auto p : effect.getPresets())
                if (p.name == (scene == 50 ? "Vocal Plate" : scene == 51 ? "Long Plate" : "Quarter Throw")) effect.loadPreset (p);
            auto editor = std::make_unique<EffectEditor> (effect);
            editor->isBypassed = [] { return false; };
            editor->setAdvanced (advanced);
            editor->refresh();
            shotComponent = std::move (editor);
        }
        else if (scene == 36 || scene == 37)
        {
            // Waveform height per track. 36: Vocal 1 stretched (comp and take lane), the guitar squashed.
            // 37: the same view at the normal height, to compare.
            main.getBottomPanel().setPanelHeight (0);
            for (auto& r : s.layoutRows())
            {
                const auto name = r.track.getName();
                s.trackSizes.setTrackHeight (r.track.getId(), TimelineState::hasWaveforms (r.track) ? 90 : 34);
                if (name == "Vocal 1") s.selectedTracks = { r.track.getId() };
                if (scene == 37) continue;
                if (name == "Vocal 1") s.setWaveSteps (r.track.getId(), 4);
                if (name == "Guitar loop") s.setWaveSteps (r.track.getId(), -2);
            }
            s.view.showBars (8, bar, 0);
        }
        else if (scene == 40 || scene == 41)
        {
            // Take lane sizes. 40: Hook Vox's top take made tall for editing, the others small.
            // 41: every lane locked to Medium (the padlock on the track).
            main.getBottomPanel().setPanelHeight (0);
            for (auto& r : s.layoutRows())
            {
                if (r.track.getName() != "Hook Vox") { s.trackSizes.setTrackHeight (r.track.getId(), 34); s.foldedTakes.insert (r.track.getId()); continue; }
                s.selectedTracks = { r.track.getId() };
                if (scene == 41) s.trackSizes.lockLanes (r.track.getId(), "medium");
                else if (! r.takeLanes.empty()) s.trackSizes.setLaneHeight (r.track.getId(), r.takeLanes.front().takeId, 160);
            }
            s.view.showRange (bar * 3 + ticksPerQuarter * 2, bar * 9);
            main.resized();
        }
        else if (scene == 35)
        {
            // Pre- and post-roll in the ruler (Spec 4): Hook Vox armed, two bars selected,
            // dashed lines out to where a press of record would start and stop playback.
            main.getBottomPanel().setPanelHeight (BottomPanel::minHeight);
            for (auto& r : s.layoutRows())
                if (r.track.getName() == "Hook Vox")
                {
                    SongEditor (s.getDocument()).setArmed (r.track.getId(), true);
                    s.selectedTracks = { r.track.getId() };
                    s.range.trackIds = { r.track.getId() };
                }
            s.view.showRange (bar, bar * 9);
            s.setPlayheadTick (bar * 4);
            s.range.start = bar * 4;
            s.range.end = bar * 6;
            main.resized();
        }
        else if (scene == 44 || scene == 45)
        {
            // Auto-hide: only the strip at the left edge, then the browser over the timeline.
            main.waitForLibrary (20000);
            main.setBrowserAutoHide (true);
            if (scene == 45) main.showBrowser();
        }
        else if (scene == 23 || scene == 24)
        {
            // Spec 20. The library is a fresh one in a temp folder (set before the window opened),
            // holding the starter kit, so the picture is the same on every PC.
            auto& doc = s.getDocument();
            kit::fillEmptyKits (doc);   // the engine does this when a song opens; --no-audio has none
            auto song = doc.getSong();
            auto kitTrack = song.getTracks().front();
            main.waitForLibrary (20000);
            auto& b = main.getBrowser();
            Pattern beat2;
            for (auto& p : song.getPatterns()) if (p.getName() == "Beat 2") beat2 = p;
            if (beat2.isValid()) main.openPattern (beat2.getId());
            if (scene == 23)
            {
                b.showSimilarTo (kit::folder().getChildFile ("kick-1-trap-punch.wav").getFullPathName());
                main.getGrid().refresh();
                main.getGrid().selectRow (kitTrack.getRows()[0].getId());
                main.getGrid().swapRowSound (1);
            }
            else
            {
                b.selectPlace (BrowserPanel::everywhere);
                b.setSearchText ("trap");
            }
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
        juce::Component& target = shotComponent != nullptr ? *shotComponent : static_cast<juce::Component&> (main);
        auto img = target.createComponentSnapshot (target.getLocalBounds(), true, 2.0f);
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

    std::unique_ptr<plugins::PluginHost> pluginHost;   // before the window: the engine's VST3s use it
    std::unique_ptr<MainWindow> window;
    juce::File screenshotFile;
    std::shared_ptr<engine::Processor> shotInsert;    // the effect behind shotComponent, when it is one's window
    std::unique_ptr<juce::Component> shotComponent;   // scenes that picture a panel of their own
};
} // namespace campus

START_JUCE_APPLICATION (campus::CampusApplication)
