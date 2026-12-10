// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "DeviceHost.h"

namespace campus
{
DeviceHost::DeviceHost (EngineCore& e) : engine (e)
{
    // ASIO first, WASAPI exclusive second (Spec 3, devices). Start on ASIO if a driver is installed.
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.sampleRate = 48000.0;
    setup.bufferSize = 128;
    deviceManager.initialise (2, 2, nullptr, true, {}, &setup);

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        if (type->getTypeName() == "ASIO" && deviceManager.getCurrentAudioDeviceType() != "ASIO")
        {
            type->scanForDevices();
            const auto names = type->getDeviceNames();
            int pick = -1;
            for (int i = 0; i < names.size(); ++i)
                if (names[i].containsIgnoreCase ("Focusrite") || names[i].containsIgnoreCase ("Scarlett"))
                    pick = i;
            if (pick >= 0)
            {
                deviceManager.setCurrentAudioDeviceType ("ASIO", true);
                auto s = deviceManager.getAudioDeviceSetup();
                s.outputDeviceName = s.inputDeviceName = names[pick];
                s.sampleRate = 48000.0;
                s.bufferSize = 128;
                s.useDefaultInputChannels = s.useDefaultOutputChannels = false;
                s.inputChannels.clear();  s.inputChannels.setRange (0, 2, true);
                s.outputChannels.clear(); s.outputChannels.setRange (0, 2, true);
                deviceManager.setAudioDeviceSetup (s, true);
            }
        }
    }

    deviceManager.addAudioCallback (this);
}

DeviceHost::~DeviceHost()
{
    alive.reset();
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
}

DeviceInfo DeviceHost::info()
{
    DeviceInfo d;
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        d.running = dev->isPlaying();
        d.typeName = dev->getTypeName();
        d.deviceName = dev->getName();
        d.sampleRate = dev->getCurrentSampleRate();
        d.bufferSize = dev->getCurrentBufferSizeSamples();
        d.inputLatency = dev->getInputLatencyInSamples();
        d.outputLatency = dev->getOutputLatencyInSamples();
        d.xruns = dev->getXRunCount();
        const auto ins = dev->getActiveInputChannels();
        const auto outs = dev->getActiveOutputChannels();
        d.hasIn1 = ins[0]; d.hasIn2 = ins[1];
        d.hasOut1 = outs[0]; d.hasOut2 = outs[1];
        d.cpu = deviceManager.getCpuUsage();
    }
    return d;
}

void DeviceHost::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    // The callback receives only active channels, packed in order. Find where In 1/2, Out 1/2 land.
    auto indexOf = [] (const juce::BigInteger& active, int physical)
    {
        if (! active[physical]) return -1;
        int idx = 0;
        for (int i = 0; i < physical; ++i)
            if (active[i]) ++idx;
        return idx;
    };
    const auto ins = device->getActiveInputChannels();
    const auto outs = device->getActiveOutputChannels();
    for (int i = 0; i < 2; ++i)
    {
        inIndex[(size_t) i] = indexOf (ins, i);
        outIndex[(size_t) i] = indexOf (outs, i);
    }

    engine.prepare (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
    engine.setDeviceRunning (true);
    juce::MessageManager::callAsync ([this, weak = std::weak_ptr<bool> (alive)] { if (! weak.expired() && onDeviceStarted) onDeviceStarted(); });
}

void DeviceHost::audioDeviceStopped()
{
    engine.setDeviceRunning (false);
    juce::MessageManager::callAsync ([this, weak = std::weak_ptr<bool> (alive)] { if (! weak.expired() && onDeviceStopped) onDeviceStopped(); });
}

void DeviceHost::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs,
                                                   int numOutputs, int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    std::array<const float*, 2> in {};
    std::array<float*, 2> out {};
    for (size_t i = 0; i < 2; ++i)
    {
        in[i] = inIndex[i] >= 0 && inIndex[i] < numInputs ? inputs[inIndex[i]] : nullptr;
        out[i] = outIndex[i] >= 0 && outIndex[i] < numOutputs ? outputs[outIndex[i]] : nullptr;
    }
    // Silence any other active outputs.
    for (int c = 0; c < numOutputs; ++c)
        if (c != outIndex[0] && c != outIndex[1])
            juce::FloatVectorOperations::clear (outputs[c], numSamples);

    engine.process (in.data(), 2, out.data(), 2, numSamples);
}
}
