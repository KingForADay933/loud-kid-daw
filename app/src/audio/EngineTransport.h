// LKA Campus: the window's Transport, played by the real engine (engine/, Specs 3 and 4). AGPLv3.
//
// Owns the engine and the audio device. The device settings (driver, interface, rate, buffer,
// loopback correction) are saved per PC in Campus.settings, not in the song (Spec 4).
#pragma once
#include "Transport.h"
#include "DeviceHost.h"
#include "MixerAudio.h"

namespace campus
{
class EngineTransport final : public Transport, public MixerAudio, private juce::Timer
{
public:
    explicit EngineTransport (engine::ProcessorFactory factory);
    ~EngineTransport() override;

    void setSong (SongDocument*) override;
    void songFolderChanged() override;

    void play() override;
    void stop() override;
    bool isPlaying() const override { return engine.isPlaying(); }

    void record() override;
    bool isRecording() const override { return engine.isRecording(); }

    juce::int64 getPositionSamples() const override { return engine.getAudiblePosition(); }
    void setPositionSamples (juce::int64 p) override { engine.locate (p); }

    void setCurrentPattern (const juce::String& trackId, const juce::String& patternId) override;
    void previewNote (const juce::String& trackId, const juce::String& rowId, int note, int velocity) override;
    void setMetronome (bool on) override { engine.setMetronome (on); }
    bool getMetronome() const override { return engine.getMetronome(); }

    juce::String getStatusText() const override;

    // MixerAudio
    Meter readMeter (const juce::String& trackId) override
    {
        const auto m = engine.readMeter (trackId);
        return { m.left, m.right, m.rmsLeft, m.rmsRight };
    }
    int readMasterTap (float* l, float* r, int n) override { return engine.readMasterTap (l, r, n); }
    std::shared_ptr<engine::Processor> findProcessor (const juce::String& id) override { return engine.findProcessor (id); }
    double getSampleRate() const override { return engine.core().getSampleRate() > 0 ? engine.core().getSampleRate() : 48000.0; }

    juce::AudioDeviceManager& deviceManager() { return device.manager(); }
    /** Writes the device settings to Campus.settings (after the Audio settings window closes). */
    void saveDeviceSettings();

private:
    void timerCallback() override;
    static std::unique_ptr<juce::PropertiesFile> openSettings();

    engine::Engine engine;
    engine::DeviceHost device { engine };
    std::unique_ptr<juce::PropertiesFile> settings;
    SongDocument* song = nullptr;
    juce::String deviceError;
    std::map<juce::String, juce::String> currentPatterns;
    struct Held { juce::String track; int channel, note; juce::uint32 offAt; };
    std::vector<Held> held;   // preview notes waiting for their note-off
    mutable juce::String cachedStatus;
    mutable juce::uint32 statusAt = 0;
};
} // namespace campus
