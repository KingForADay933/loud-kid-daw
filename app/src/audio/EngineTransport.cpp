// LKA Campus: the engine-backed Transport. AGPLv3.
#include "EngineTransport.h"
#include "StarterKit.h"

namespace campus
{
std::unique_ptr<juce::PropertiesFile> EngineTransport::openSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Campus";
    o.filenameSuffix = "settings";
    o.folderName = "Loud Kid Audio" + juce::String (juce::File::getSeparatorString()) + "Campus";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

EngineTransport::EngineTransport (engine::ProcessorFactory factory)
    : engine (std::move (factory)), settings (openSettings())
{
    engine.startThreads();
    auto saved = settings->getXmlValue ("audioDevice");
    deviceError = device.initialise (saved.get());

    engine.onProblem = [this] (const juce::String& text) { if (onProblem) onProblem (text); };
    engine.onPassFinished = [this] (const engine::PassResult&, const engine::CommitResult&)
    {
        if (onRecordingFinished) onRecordingFinished();
    };
    startTimerHz (60);
}

EngineTransport::~EngineTransport()
{
    stopTimer();
    saveDeviceSettings();
    engine.stop();
    engine.detach();
    device.manager().closeAudioDevice();
    engine.stopThreads();
}

void EngineTransport::saveDeviceSettings()
{
    if (auto xml = device.saveState())
    {
        settings->setValue ("audioDevice", xml.get());
        settings->saveIfNeeded();
    }
}

void EngineTransport::setSong (SongDocument* s)
{
    if (engine.isPlaying()) engine.stop();
    song = s;
    if (s == nullptr) { engine.detach(); return; }
    kit::fillEmptyKits (*s);
    currentPatterns.clear();
    engine.attach (*s, songFolder ? songFolder() : juce::File());
    engine.locate (0);
}

void EngineTransport::songFolderChanged()
{
    if (song == nullptr) return;
    const auto pos = engine.getPosition();
    const auto patterns = currentPatterns;
    engine.attach (*song, songFolder ? songFolder() : juce::File());
    for (auto& [track, pattern] : patterns)
        setCurrentPattern (track, pattern);
    engine.locate (pos);
}

void EngineTransport::play()
{
    if (! device.status().running && onProblem)
        onProblem ("No audio device is open, so nothing will be heard. Options > Audio settings picks one."
                   + (deviceError.isNotEmpty() ? " (" + deviceError + ")" : juce::String()));
    engine.play();
}

void EngineTransport::stop() { engine.stop(); }

void EngineTransport::record()
{
    if (song != nullptr && (songFolder == nullptr || songFolder() == juce::File()))
    {
        if (onProblem) onProblem ("Save the song first: recordings are written into the song's folder.");
        return;
    }
    auto r = engine.record();
    if (r.failed() && onProblem) onProblem (r.getErrorMessage());
}

void EngineTransport::setCurrentPattern (const juce::String& trackId, const juce::String& patternId)
{
    auto& current = currentPatterns[trackId];
    if (current == patternId) return;
    current = patternId;
    engine.setCurrentPattern (trackId, patternId);
}

juce::String EngineTransport::getStatusText() const
{
    // The top bar repaints often; the device status is cheap but not free.
    const auto now = juce::Time::getMillisecondCounter();
    if (cachedStatus.isNotEmpty() && now - statusAt < 500) return cachedStatus;
    statusAt = now;

    auto st = const_cast<engine::DeviceHost&> (device).status();
    if (! st.running)
        cachedStatus = "No audio device";
    else
    {
        juce::String s = st.deviceName + "\n" + juce::String (st.sampleRate / 1000.0, 1) + " kHz, "
                       + juce::String (st.bufferSize) + " samples, " + juce::String (engine.liveLatencyMs(), 1) + " ms";
        if (engine.sampleRateMismatch()) s << " (song rate differs)";
        cachedStatus = s;
    }
    return cachedStatus;
}

void EngineTransport::timerCallback()
{
    engine.service();
}
} // namespace campus
