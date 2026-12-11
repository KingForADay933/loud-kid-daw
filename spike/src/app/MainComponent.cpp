// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "MainComponent.h"
#include "Report.h"
#include "RtCheck.h"
#include "SystemInfo.h"

namespace campus
{
MainComponent::MainComponent()
{
    addAndMakeVisible (selector);
    for (auto* b : { &prepareButton, &playButton, &recordButton, &runAllButton, &stopButton, &killButton,
                     &yesButton, &noButton, &showTakeButton, &saveButton, &copyButton, &openResultsButton })
        addAndMakeVisible (b);
    addAndMakeVisible (fullToggle);
    fullToggle.setToggleState (true, juce::dontSendNotification);
    killButton.setColour (juce::TextButton::buttonColourId, juce::Colours::darkred);

    statusBox.setMultiLine (true);
    statusBox.setReadOnly (true);
    statusBox.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    addAndMakeVisible (statusBox);

    for (auto* l : { &liveLabel, &questionLabel, &footer })
        addAndMakeVisible (l);
    questionLabel.setColour (juce::Label::textColourId, juce::Colours::orange);
    footer.setText ("Results: " + core.resultsFolder.getFullPathName() + "    Work files: " + core.workFolder.getFullPathName(),
                    juce::dontSendNotification);
    footer.setFont (juce::FontOptions (12.0f));

    for (int i = 0; i < numChecks; ++i)
    {
        auto& r = rows[(size_t) i];
        r.title.setText (checkTitle ((CheckId) i), juce::dontSendNotification);
        r.title.setTooltip (checkPassRule ((CheckId) i));
        r.status.setTooltip (checkPassRule ((CheckId) i));
        addAndMakeVisible (r.run);
        addAndMakeVisible (r.title);
        addAndMakeVisible (r.status);
        r.run.onClick = [this, i]
        {
            if (manualRecording || core.engine.isPlaying()) { core.scene.stop(); manualRecording = false; }
            runner.start ((CheckId) i, fullLength());
        };
    }

    prepareButton.onClick = [this]
    {
        auto info = core.device->info();
        if (info.running) core.media.generate (info.sampleRate);
    };
    playButton.onClick = [this] { togglePlay(); };
    recordButton.onClick = [this] { toggleRecord(); };
    runAllButton.onClick = [this] { runner.runAll (fullLength()); };
    stopButton.onClick = [this] { runner.abort ("Stopped by you"); };
    killButton.onClick = [this] { runner.killNow(); };
    yesButton.onClick = [this] { if (askingFor) runner.confirm (*askingFor, true); };
    noButton.onClick = [this] { if (askingFor) runner.confirm (*askingFor, false); };
    showTakeButton.onClick = [this] { core.workFolder.getChildFile ("takes").revealToUser(); };
    saveButton.onClick = [this] { saveReport (runner.results, core.resultsFolder).revealToUser(); };
    copyButton.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (buildReport (runner.results)); };
    openResultsButton.onClick = [this] { core.resultsFolder.revealToUser(); };

    core.device->onDeviceStarted = [this]
    {
        runner.deviceRestarted();
        manualRecording = false;
        core.scene.clear(); // clips must match the new rate; checks rebuild their own scenes
        core.scene.commit();
    };
    core.device->onDeviceStopped = [this] { runner.deviceRestarted(); };

    runner.checkCrashMarker();

    if (auto type = juce::SystemStats::getEnvironmentVariable ("CAMPUS_SPIKE_DEVICE_TYPE", {}); type.isNotEmpty())
    {
        core.device->manager().setCurrentAudioDeviceType (type, true);
        auto setup = core.device->manager().getAudioDeviceSetup();
        setup.sampleRate = 48000.0;
        setup.bufferSize = 128;
        setup.useDefaultInputChannels = setup.useDefaultOutputChannels = false;
        setup.inputChannels.clear();  setup.inputChannels.setRange (0, 2, true);
        setup.outputChannels.clear(); setup.outputChannels.setRange (0, 2, true);
        core.device->manager().setAudioDeviceSetup (setup, true);
    }
    autorunMode = juce::SystemStats::getEnvironmentVariable ("CAMPUS_SPIKE_AUTORUN", {});
    if (autorunMode == "quick" || autorunMode == "crash" || autorunMode == "report" || autorunMode == "swap")
        autorunStage = 0;

    setSize (1180, 820);
    startTimerHz (20);
}

MainComponent::~MainComponent()
{
    stopTimer();
    runner.abort ("App closed");
    if (core.engine.recorder().isBusy())
    {
        core.engine.recorder().stopPass();
        for (int i = 0; i < 200 && core.engine.recorder().isBusy(); ++i)
            juce::Thread::sleep (10);
    }
}

void MainComponent::togglePlay()
{
    if (runner.busy()) return;
    if (core.engine.isPlaying())
    {
        if (manualRecording) toggleRecord();
        core.scene.stop();
        return;
    }
    auto info = core.device->info();
    auto files = core.media.clipsFor (info.sampleRate);
    if (! info.running || files.isEmpty())
    {
        liveLabel.setText ("Prepare the test clips first (and pick a device).", juce::dontSendNotification);
        return;
    }
    core.scene.stop();
    core.scene.clear();
    core.scene.setMaster ({ std::make_shared<BusGlueStandIn>(), std::make_shared<MasterStandIn>() });
    for (int i = 0; i < files.size(); ++i)
    {
        juce::String err;
        core.scene.addClipTrack (files[i], { std::make_shared<EqCompStandIn>() }, 0.22f,
                                 juce::jmap ((float) (i % 8), 0.0f, 7.0f, -0.7f, 0.7f), err);
    }
    core.scene.commit();
    // Give the builder a moment, then start from the top.
    juce::Timer::callAfterDelay (300, [this] { core.scene.playFromStart(); });
}

void MainComponent::toggleRecord()
{
    if (runner.busy()) return;
    auto& rec = core.engine.recorder();
    if (manualRecording)
    {
        rec.stopPass();
        manualRecording = false;
        return;
    }
    if (! core.engine.isPlaying()) togglePlay();
    auto r = rec.startPass (core.workFolder.getChildFile ("takes"),
                            "manual-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"), { 0, 1 }, 2.0);
    manualRecording = r.wasOk();
    if (r.failed()) liveLabel.setText (r.getErrorMessage(), juce::dontSendNotification);
}

void MainComponent::autorunTick()
{
    // 0: wait for the device; 1: clips; 2: run all (quick); 3: report and quit.
    const auto info = core.device->info();
    switch (autorunStage)
    {
        case 0:
            if (info.running)
            {
                if (core.media.clipsFor (info.sampleRate).isEmpty()) core.media.generate (info.sampleRate);
                autorunStage = 1;
            }
            break;
        case 1:
            if (autorunMode == "report")
            {
                autorunStage = 2;
            }
            else if (! core.media.generating() && ! core.media.clipsFor (info.sampleRate).isEmpty())
            {
                if (autorunMode == "crash")     runner.start (CheckId::crashSafety, false);
                else if (autorunMode == "swap") runner.start (CheckId::graphSwap, false);
                else                        runner.runAll (false);
                autorunStage = 2;
            }
            break;
        case 2:
            if (autorunMode == "crash" && runner.killAvailable())
            {
                if (++autorunKillDelay > 60) runner.killNow(); // about 3 s into the kill window
            }
            else if (! runner.busy())
            {
                saveReport (runner.results, core.resultsFolder);
                autorunStage = 3;
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
            }
            break;
        default: break;
    }
}

void MainComponent::timerCallback()
{
    runner.tick();
    if (autorunStage >= 0) autorunTick();
    if (auto take = (! runner.busy() ? core.engine.recorder().takeFinished() : std::nullopt))
        liveLabel.setText ("Saved take: " + take->files[0].getParentDirectory().getFullPathName(), juce::dontSendNotification);

    static int divider = 0;
    if (++divider % 2 == 0)
    {
        refreshStatus();
        refreshChecks();
    }
}

void MainComponent::refreshStatus()
{
    const auto info = core.device->info();
    auto& s = core.engine.stats;
    const double rate = info.sampleRate > 0 ? info.sampleRate : 48000.0;
    juce::String t;
    t << "Device        " << (info.running ? info.typeName + " / " + info.deviceName : juce::String ("not running")) << "\n";
    t << "Rate, buffer  " << juce::String (info.sampleRate, 0) << " Hz, " << info.bufferSize << " samples"
      << ((std::abs (info.sampleRate - 48000.0) < 1 && info.bufferSize == 128) ? "   (gate settings)" : "   (gate wants 48000 Hz, 128)") << "\n";
    t << "Channels      In 1 " << (info.hasIn1 ? "on" : "OFF") << ", In 2 " << (info.hasIn2 ? "on" : "OFF")
      << ", Out 1 " << (info.hasOut1 ? "on" : "OFF") << ", Out 2 " << (info.hasOut2 ? "on" : "OFF") << "\n";
    t << "Latency       driver in " << info.inputLatency << ", out " << info.outputLatency << " samples; graph L_mix "
      << s.mixLatency.load() << "; total " << juce::String ((info.inputLatency + info.outputLatency + s.mixLatency.load()) / rate * 1000.0, 1) << " ms\n";
    t << "CPU           " << juce::String (info.cpu * 100.0, 1) << "%   worst callback " << juce::String (s.loadMax.load() * 100.0f, 1) << "% of buffer time\n";
    t << "Dropouts      driver " << (info.xruns >= 0 ? juce::String (info.xruns) : juce::String ("n/a")) << ", late callbacks "
      << juce::String ((juce::int64) s.lateCallbacks.load()) << "\n";
    t << "Disk          under-runs " << juce::String ((juce::int64) s.underrunEvents.load()) << ", streams " << core.disk.numStreams() << "\n";
    t << "Graph         swaps " << juce::String ((juce::int64) s.graphSwaps.load()) << ", alive " << CompiledGraph::live.load()
      << ", tracks " << core.scene.numTracks() << "\n";
    t << "Audio thread  allocations " << juce::String ((juce::int64) rt::allocationsOnAudioThread()) << "\n";
    t << "Transport     " << (core.engine.isPlaying() ? "playing " : "stopped ")
      << juce::String ((double) core.engine.getPosition() / rate, 1) << " s"
      << (core.engine.recorder().isRecording() ? "   RECORDING" : "") << "\n";
    t << "Memory        " << juce::String ((double) sys::privateMemoryBytes() / 1048576.0, 1) << " MB private\n";
    if (core.media.generating())
        t << "Test clips    generating " << juce::String (core.media.progress() * 100.0f, 0) << "%\n";
    else
        t << "Test clips    " << (core.media.clipsFor (rate).isEmpty() ? "missing for this rate" : "ready") << "\n";
    statusBox.setText (t, false);

    playButton.setButtonText (core.engine.isPlaying() && ! runner.busy() ? "Stop" : "Play 16 tracks");
    recordButton.setButtonText (manualRecording ? "Stop recording" : "Record In 1 + In 2");
}

void MainComponent::refreshChecks()
{
    auto& d = runner.driver();
    askingFor.reset();
    juce::String question;
    for (int i = 0; i < numChecks; ++i)
    {
        auto& r = rows[(size_t) i];
        auto it = d.checks.find (i);
        juce::String text = "Not run";
        auto colour = juce::Colours::grey;
        if (it != d.checks.end())
        {
            const auto& c = it->second;
            text = statusText (c.status) + (c.status == Status::passed || c.status == Status::failed
                                                ? (c.fullLength ? "  (full)" : "  (quick)") : juce::String())
                   + "  " + c.summary;
            colour = c.status == Status::passed ? juce::Colours::lightgreen
                   : c.status == Status::failed ? juce::Colours::salmon
                   : c.status == Status::needsConfirmation ? juce::Colours::orange : juce::Colours::lightgrey;
            if (c.status == Status::needsConfirmation && ! askingFor)
            {
                askingFor = (CheckId) i;
                question = c.confirmQuestion;
            }
        }
        r.status.setText (text, juce::dontSendNotification);
        r.status.setColour (juce::Label::textColourId, colour);
        r.run.setEnabled (! runner.busy());
    }

    const bool busy = runner.busy();
    runAllButton.setEnabled (! busy);
    stopButton.setEnabled (busy);
    prepareButton.setEnabled (! busy && ! core.media.generating());
    playButton.setEnabled (! busy);
    recordButton.setEnabled (! busy);
    killButton.setVisible (runner.killAvailable());
    liveLabel.setText (busy ? runner.liveText() : liveLabel.getText(), juce::dontSendNotification);

    questionLabel.setText (question, juce::dontSendNotification);
    const bool asking = askingFor.has_value();
    yesButton.setVisible (asking);
    noButton.setVisible (asking);
    showTakeButton.setVisible (asking && *askingFor == CheckId::crashSafety);
    if (asking)
    {
        const bool swap = *askingFor == CheckId::graphSwap;
        yesButton.setButtonText (swap ? "No clicks heard" : "Yes, it opens and plays");
        noButton.setButtonText (swap ? "I heard clicks" : "No, it does not");
    }
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1d1b22));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("LKA Campus engine spike", 16, 8, 500, 28, juce::Justification::centredLeft);
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (32);
    footer.setBounds (area.removeFromBottom (20));

    auto left = area.removeFromLeft (440);
    selector.setBounds (left.removeFromTop (360));
    left.removeFromTop (8);
    statusBox.setBounds (left);

    area.removeFromLeft (12);
    auto row = area.removeFromTop (30);
    for (auto* b : { &prepareButton, &playButton, &recordButton })
    {
        b->setBounds (row.removeFromLeft (170));
        row.removeFromLeft (8);
    }
    area.removeFromTop (8);
    row = area.removeFromTop (30);
    fullToggle.setBounds (row.removeFromLeft (260));
    runAllButton.setBounds (row.removeFromLeft (180));
    row.removeFromLeft (8);
    stopButton.setBounds (row.removeFromLeft (110));
    area.removeFromTop (12);

    for (auto& r : rows)
    {
        auto line = area.removeFromTop (44);
        r.run.setBounds (line.removeFromLeft (60).reduced (0, 6));
        line.removeFromLeft (8);
        r.title.setBounds (line.removeFromLeft (190));
        r.status.setBounds (line);
    }
    area.removeFromTop (8);
    liveLabel.setBounds (area.removeFromTop (44));
    killButton.setBounds (area.removeFromTop (36).removeFromLeft (200));
    area.removeFromTop (8);
    questionLabel.setBounds (area.removeFromTop (44));
    row = area.removeFromTop (30);
    for (auto* b : { &yesButton, &noButton, &showTakeButton })
    {
        b->setBounds (row.removeFromLeft (180));
        row.removeFromLeft (8);
    }
    row = area.removeFromBottom (30);
    for (auto* b : { &saveButton, &copyButton, &openResultsButton })
    {
        b->setBounds (row.removeFromLeft (170));
        row.removeFromLeft (8);
    }
}
}
