// LKA Campus engine: the audio device (Spec 3, "Devices"). AGPLv3.
#pragma once
#include "Engine.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace campus::engine
{
/** What the transport bar and settings show about the running device. */
struct DeviceStatus
{
    bool running = false;
    juce::String typeName, deviceName;
    double sampleRate = 0;
    int bufferSize = 0;
    int inputLatency = 0, outputLatency = 0;   // as the driver reports them
    int numInputs = 0, numOutputs = 0;         // physical channels the engine sees
    int xruns = -1;                            // -1 = the driver does not report them
    double cpu = 0;                            // 0..1
};

/** Owns the device manager and feeds the engine from the device callback. Physical channels keep
    their numbers (In 1 = 0) whatever the driver has switched on, so "in2" in the song always means
    the interface's second input.

    ASIO first, Windows Audio (WASAPI) exclusive second; 48 kHz with 128-sample buffers by default,
    64 and 256 offered (Spec 3). A device or buffer change stops the engine, rebuilds and restarts. */
class DeviceHost : private juce::AudioIODeviceCallback
{
public:
    explicit DeviceHost (Engine&);
    ~DeviceHost() override;

    /** Opens the saved device, or the first ASIO driver, or the default device. Returns an error
        text, empty when it worked. */
    juce::String initialise (const juce::XmlElement* savedState = nullptr);
    /** The device settings to save (Spec 4: L_cal is stored with them, not with the song). */
    std::unique_ptr<juce::XmlElement> saveState() const;

    juce::AudioDeviceManager& manager() noexcept { return deviceManager; }
    DeviceStatus status();

    void setLoopbackCorrection (int samples) { latCal = samples; engine.setLoopbackCorrection (samples); }
    int getLoopbackCorrection() const { return latCal; }

    /** Spec 3: the interface runs at the song's rate. The engine never resamples, so a 48 kHz song
        on an interface at 44.1 kHz would play 8% slow and flat (and record takes at the wrong
        rate). Switches the open device to `rate` if its driver offers it. Returns an empty string
        when the device now runs at `rate` (or no device is open), else a text for the user.
        Restarts the device, so call it while stopped. Message thread. */
    juce::String matchSampleRate (double rate);
    /** The rate in `available` that equals `rate` (within 1 Hz), or 0 if there is none. */
    static double findRate (const juce::Array<double>& available, double rate);

    static constexpr int defaultBufferSize = 128;
    static constexpr double defaultSampleRate = 48000.0;

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String&) override;

    static constexpr int maxChannels = 64;
    Engine& engine;
    juce::AudioDeviceManager deviceManager;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::array<int, maxChannels> inIndex {}, outIndex {};  // physical channel -> callback index, or -1
    int numPhysIn = 0, numPhysOut = 0;
    int latCal = 0;
    juce::String lastDeviceName;
};
} // namespace campus::engine
