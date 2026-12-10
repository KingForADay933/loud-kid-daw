// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Engine.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace campus
{
/** Snapshot of the running device, for the UI and the report. */
struct DeviceInfo
{
    bool running = false;
    juce::String typeName, deviceName;
    double sampleRate = 0;
    int bufferSize = 0;
    int inputLatency = 0, outputLatency = 0;   // as the driver reports them
    int xruns = -1;                            // -1 = driver does not report
    bool hasIn1 = false, hasIn2 = false, hasOut1 = false, hasOut2 = false;
    double cpu = 0;                            // AudioDeviceManager's measure, 0..1
};

/** Owns the device manager and feeds the engine from the device callback.
    Maps physical In 1/In 2 and Out 1/Out 2 onto whatever channels the driver has active. */
class DeviceHost : private juce::AudioIODeviceCallback
{
public:
    explicit DeviceHost (EngineCore& e);
    ~DeviceHost() override;

    juce::AudioDeviceManager& manager() noexcept { return deviceManager; }
    DeviceInfo info();

    /** Called on the message thread after the device (re)starts, with the engine prepared. */
    std::function<void()> onDeviceStarted;
    std::function<void()> onDeviceStopped;

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    EngineCore& engine;
    juce::AudioDeviceManager deviceManager;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::array<int, 2> inIndex { -1, -1 }, outIndex { -1, -1 }; // callback index of physical channel 0 and 1
};
}
