// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>

namespace campus
{
/** The 16 stereo test clips the long-playback check streams (Spec 3 pass table).
    Generated here, so no third-party audio is needed: 90 s each, 24-bit, at the device rate. */
class TestMedia : private juce::Thread
{
public:
    static constexpr int numClips = 16;
    static constexpr double clipSeconds = 90.0;

    explicit TestMedia (juce::File workFolder) : juce::Thread ("Campus test media"), root (std::move (workFolder)) {}
    ~TestMedia() override { stopThread (5000); }

    juce::File folderFor (double sampleRate) const;
    juce::Array<juce::File> clipsFor (double sampleRate) const; // empty if any are missing
    bool generating() const { return isThreadRunning(); }
    float progress() const { return prog.load(); }

    void generate (double sampleRate);

private:
    void run() override;
    juce::File root;
    double rate = 48000.0;
    std::atomic<float> prog { 0.0f };
};
}
