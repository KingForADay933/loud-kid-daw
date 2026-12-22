// LKA Campus: the window's Transport, played by the real engine (engine/, Specs 3 and 4). AGPLv3.
//
// Owns the engine and the audio device. The device settings (driver, interface, rate, buffer,
// loopback correction) are saved per PC in Campus.settings, not in the song (Spec 4).
#pragma once
#include "Transport.h"
#include "DeviceHost.h"
#include "MixerAudio.h"
#include <deque>
#include <optional>

namespace campus
{
class EngineTransport final : public Transport, public MixerAudio, private juce::Timer, private juce::MidiInputCallback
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
    void recordRange (std::optional<std::pair<juce::int64, juce::int64>>) override;
    void setPrePostRoll (double pre, double post) override { engine.setPrerollBars (pre); engine.setPostrollBars (post); }
    void playRoll (const RollPlan& plan) override { engine.playRoll (plan); }
    RollPhase getRollPhase() const override { return static_cast<RollPhase> (engine.getRollPhase()); }
    void setLoopRecord (bool on) override { engine.setLoopRecord (on); }
    void discardPass() override { engine.discardPass(); }
    bool isPunchedIn() const override { return engine.isPunchedIn(); }
    void setListenTake (const juce::String& trackId, const juce::String& takeId) override { engine.setListenTake (trackId, takeId); }

    juce::StringArray getInputChannelNames() const override;
    int getNumOutputPairs() const override;
    juce::Array<int> getBufferSizes() const override;
    int getBufferSize() const override;
    void setBufferSize (int) override;
    double getDeviceSampleRate() const override;
    double getRoundTripMs() const override;

    juce::int64 getPositionSamples() const override { return engine.getAudiblePosition(); }
    void setPositionSamples (juce::int64 p) override { engine.locate (p); }

    void setCurrentPattern (const juce::String& trackId, const juce::String& patternId) override;
    void previewNote (const juce::String& trackId, const juce::String& rowId, int note, int velocity) override;
    void holdNotes (const juce::String& trackId, const juce::String& rowId, const std::vector<HeldNote>&) override;
    void setMetronome (bool on) override { engine.setMetronome (on); }
    bool getMetronome() const override { return engine.getMetronome(); }

    juce::String getStatusText() const override;
    uint64_t takeLateBlocks() override;

    void setAutomationOverride (const juce::String& laneId, bool active, float value, int glideSamples) override
    {
        engine.setAutomationOverride (laneId, active, value, glideSamples);
    }
    void releaseAutomationOverrides() override { engine.releaseAllAutomationOverrides(); }

    // Sound browser preview (Spec 20)
    bool previewSound (const juce::File&, bool startOnBar, double semitones, double gainDb) override;
    void stopPreview() override { engine.stopPreview(); }
    bool isPreviewing() const override { return engine.isPreviewing(); }

    // Capture (Spec 19)
    CaptureOutcome captureAudio (const juce::File& capturesFolder) override;
    bool isCaptureOn() const override { return engine.isCaptureOn(); }
    /** Saved per user in Campus.settings, not in the song. */
    void setCaptureSettings (bool enabled, double minutes) override;
    bool getCaptureEnabled() const override { return engine.getCaptureEnabled(); }
    double getCaptureMinutes() const override { return engine.getCaptureMinutes(); }
    void setMidiHistory (bool on, double keepSeconds) override;
    std::vector<TimedMidi> recentMidi() const override;

    // MIDI keyboard (Spec 16)
    void setLiveMidiTarget (const juce::String& trackId, int noteChannel) override;
    void setMidiCapture (bool on) override;
    std::vector<TimedMidi> takeCapturedMidi() override;
    juce::StringArray getMidiInputNames() const override;
    void playWithCountIn (juce::int64 samples) override { engine.playWithCountIn (samples); }
    bool isCountingIn() const override { return engine.core().getCountInLeft() > 0; }

    // MixerAudio
    Meter readMeter (const juce::String& trackId) override
    {
        const auto m = engine.readMeter (trackId);
        return { m.left, m.right, m.rmsLeft, m.rmsRight };
    }
    int readMasterTap (float* l, float* r, int n) override { return engine.readMasterTap (l, r, n); }
    std::shared_ptr<engine::Processor> findProcessor (const juce::String& id) override { return engine.findProcessor (id); }
    double getSampleRate() const override { return engine.core().getSampleRate() > 0 ? engine.core().getSampleRate() : 48000.0; }

    /** Inline VPitch (Spec 14): what tunes a clip while it plays. clipProcessorsChanged() after an
        analysis finishes, so clips waiting for one are built again. */
    void setClipProcessorSource (decltype (engine::SnapshotOptions::clipProcessor) s) { engine.setClipProcessorSource (std::move (s)); }
    void clipProcessorsChanged() { engine.songChanged(); }

    juce::AudioDeviceManager& deviceManager() { return device.manager(); }
    /** Writes the device settings to Campus.settings (after the Audio settings window closes). */
    void saveDeviceSettings();
    /** Campus.settings (per PC): the device, and app choices such as where plug-in window keys go. */
    juce::PropertiesFile& getSettings() { return *settings; }

private:
    void timerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    /** Listens to every MIDI input, including ones plugged in later (checked every 2 s). */
    void openMidiInputs();
    void followSongRate();
    static std::unique_ptr<juce::PropertiesFile> openSettings();

    engine::Engine engine;
    engine::DeviceHost device { engine };
    std::unique_ptr<juce::PropertiesFile> settings;
    SongDocument* song = nullptr;
    juce::String deviceError;
    std::map<juce::String, juce::String> currentPatterns;
    struct Held { juce::String track; int channel, note; juce::uint32 offAt; };
    std::vector<Held> held;   // preview notes waiting for their note-off
    struct LiveNote { int channel = 1, note = 60; };
    /** The MIDI channel and note that play `note` of a row on its track's instrument. */
    std::optional<LiveNote> liveNoteFor (const juce::String& trackId, const juce::String& rowId, int note) const;
    struct Pinned { juce::String track; int channel, note; juce::int64 start; };
    std::vector<Pinned> pinned;   // notes holdNotes() keeps sounding
    juce::String rateTriedFor;   // "<device>@<rate>" we last tried to switch, so a refusal is said once
    mutable juce::String cachedStatus;
    uint64_t lateSeen = 0;
    mutable juce::uint32 statusAt = 0;

    // MIDI keyboard: the MIDI thread reads these.
    std::atomic<int> liveChannel { 0 };
    std::atomic<bool> capturing { false };
    mutable juce::CriticalSection captureLock;
    std::vector<TimedMidi> captured;
    std::atomic<bool> keepHistory { false };
    double historySeconds = 300.0;
    std::deque<TimedMidi> history;     // Spec 19: the keyboard while an Instrument track is armed
    juce::String liveTrack;
    juce::uint32 midiCheckedAt = 0;
    juce::StringArray midiInputNames;
};
} // namespace campus
