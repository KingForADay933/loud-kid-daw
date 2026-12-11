// LKA Campus app entry point. AGPLv3.
//
//   Campus                         opens with a new song
//   Campus "<song>.campus"         opens that song
//   Campus --demo                  writes the "Late Bus" sample song to a temp folder and opens it
//   Campus --screenshot out.png [--scene N] [--size 1600x900]
//                                  opens the demo, saves a picture of the window, then quits
#include "DemoSong.h"
#include "MainComponent.h"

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

        window = std::make_unique<MainWindow> (std::make_unique<MainComponent>());
        auto& main = window->getMain();

        const int shotIndex = args.indexOf ("--screenshot");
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
