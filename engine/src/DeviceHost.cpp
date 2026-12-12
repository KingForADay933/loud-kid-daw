// LKA Campus engine: the audio device. AGPLv3.
#include "DeviceHost.h"
#include <cmath>

namespace campus::engine
{
DeviceHost::DeviceHost (Engine& e) : engine (e)
{
    inIndex.fill (-1);
    outIndex.fill (-1);
}

DeviceHost::~DeviceHost()
{
    *alive = false;
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
}

juce::String DeviceHost::initialise (const juce::XmlElement* saved)
{
    if (saved != nullptr)
        latCal = saved->getIntAttribute ("loopbackCorrection", 0);
    engine.setLoopbackCorrection (latCal);

    const auto* devices = saved != nullptr ? saved->getChildByName ("DEVICESETUP") : nullptr;
    juce::AudioDeviceManager::AudioDeviceSetup preferred;
    preferred.sampleRate = defaultSampleRate;
    preferred.bufferSize = defaultBufferSize;
    auto error = deviceManager.initialise (maxChannels, maxChannels, devices, true, {}, devices == nullptr ? &preferred : nullptr);

    // ASIO first (Spec 3): when nothing was saved and an ASIO driver exists, switch to it.
    if (devices == nullptr)
    {
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            if (type->getTypeName() != "ASIO") continue;
            type->scanForDevices();
            if (type->getDeviceNames().isEmpty()) break;
            deviceManager.setCurrentAudioDeviceType ("ASIO", true);
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.sampleRate = defaultSampleRate;
            setup.bufferSize = defaultBufferSize;
            setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
            error = deviceManager.setAudioDeviceSetup (setup, true);
            break;
        }
    }
    deviceManager.addAudioCallback (this);
    return error;
}

std::unique_ptr<juce::XmlElement> DeviceHost::saveState() const
{
    auto xml = std::make_unique<juce::XmlElement> ("CAMPUSDEVICE");
    xml->setAttribute ("loopbackCorrection", latCal);
    if (auto setup = deviceManager.createStateXml())
        xml->addChildElement (setup.release());
    return xml;
}

double DeviceHost::findRate (const juce::Array<double>& available, double rate)
{
    for (auto r : available)
        if (std::abs (r - rate) < 1.0) return r;
    return 0.0;
}

juce::String DeviceHost::matchSampleRate (double rate)
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr || rate <= 0) return {};
    if (std::abs (dev->getCurrentSampleRate() - rate) < 1.0) return {};

    const auto kHz = juce::String (rate / 1000.0, ((juce::int64) std::llround (rate)) % 1000 == 0 ? 0 : 1) + " kHz";
    const auto exact = findRate (dev->getAvailableSampleRates(), rate);
    if (exact <= 0)
        return dev->getName() + " can't run at " + kHz + ", the song's rate, so the song plays at the wrong speed. "
               "Pick another interface in Audio settings.";

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.sampleRate = exact;
    const auto error = deviceManager.setAudioDeviceSetup (setup, true);
    if (error.isNotEmpty())
        return "Could not switch " + dev->getName() + " to " + kHz + " (the song's rate): " + error;
    if (auto* now = deviceManager.getCurrentAudioDevice(); now == nullptr || std::abs (now->getCurrentSampleRate() - rate) >= 1.0)
        return "Your interface stayed at another rate than the song's " + kHz + ", so the song plays at the wrong speed. "
               "Set it to " + kHz + " in its own control panel.";
    return {};
}

DeviceStatus DeviceHost::status()
{
    DeviceStatus s;
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        s.running = dev->isPlaying();
        s.typeName = dev->getTypeName();
        s.deviceName = dev->getName();
        s.sampleRate = dev->getCurrentSampleRate();
        s.bufferSize = dev->getCurrentBufferSizeSamples();
        s.inputLatency = dev->getInputLatencyInSamples();
        s.outputLatency = dev->getOutputLatencyInSamples();
        s.xruns = dev->getXRunCount();
        s.numInputs = numPhysIn;
        s.numOutputs = numPhysOut;
        s.cpu = deviceManager.getCpuUsage();
    }
    return s;
}

void DeviceHost::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    // The callback receives only active channels, packed in order. Remember where each lands.
    auto map = [] (const juce::BigInteger& active, std::array<int, maxChannels>& index)
    {
        index.fill (-1);
        int packed = 0, highest = 0;
        for (int i = 0; i < maxChannels; ++i)
            if (active[i]) { index[(size_t) i] = packed++; highest = i + 1; }
        return highest;
    };
    numPhysIn = map (device->getActiveInputChannels(), inIndex);
    numPhysOut = map (device->getActiveOutputChannels(), outIndex);
    lastDeviceName = device->getName();

    engine.core().setDeviceRunning (false);
    engine.core().prepare (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(), numPhysIn, numPhysOut);
    engine.setDeviceLatencies (device->getInputLatencyInSamples(), device->getOutputLatencyInSamples());
    engine.core().setDeviceRunning (true);
    juce::MessageManager::callAsync ([this, weak = std::weak_ptr<bool> (alive)]
    {
        if (! weak.expired() && *weak.lock())
            engine.deviceConfigured();
    });
}

void DeviceHost::audioDeviceStopped()
{
    engine.core().setDeviceRunning (false);
    juce::MessageManager::callAsync ([this, weak = std::weak_ptr<bool> (alive), name = lastDeviceName]
    {
        if (! weak.expired() && *weak.lock())
            engine.deviceStopped (name);
    });
}

void DeviceHost::audioDeviceError (const juce::String&)
{
    audioDeviceStopped();
}

void DeviceHost::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs,
                                                   int numOutputs, int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    std::array<const float*, maxChannels> in {};
    std::array<float*, maxChannels> out {};
    for (int i = 0; i < numPhysIn; ++i)
        in[(size_t) i] = inIndex[(size_t) i] >= 0 && inIndex[(size_t) i] < numInputs ? inputs[inIndex[(size_t) i]] : nullptr;
    for (int i = 0; i < numPhysOut; ++i)
        out[(size_t) i] = outIndex[(size_t) i] >= 0 && outIndex[(size_t) i] < numOutputs ? outputs[outIndex[(size_t) i]] : nullptr;
    engine.core().process (in.data(), numPhysIn, out.data(), numPhysOut, numSamples);
}
} // namespace campus::engine
