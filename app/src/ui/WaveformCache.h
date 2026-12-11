// LKA Campus: waveform overviews, built off the message thread (Spec 9, "Feel"). AGPLv3.
//
// The timeline never reads audio files while drawing. Each file is read once by a background
// job into min/max peaks (one pair per 256 samples); drawing aggregates those for the zoom.
// The engine's background workers (Spec 3) can take this over later; the drawing code only
// needs getPeaks().
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <map>
#include <memory>
#include <set>

namespace campus
{
class WaveformCache : private juce::AsyncUpdater
{
public:
    static constexpr int samplesPerBin = 256;

    struct Peaks
    {
        double fileSampleRate = 48000.0;
        std::vector<float> mins, maxs; // mono mix of all channels
    };

    WaveformCache();
    ~WaveformCache() override;

    /** Peaks for a file, or nullptr while they are being built (a job is started the first time). */
    std::shared_ptr<const Peaks> getPeaks (const juce::File&);
    /** Called on the message thread when a file's peaks are ready. */
    std::function<void()> onReady;
    void clear();

private:
    void handleAsyncUpdate() override;
    juce::AudioFormatManager formats;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (2).withThreadName ("Campus waveforms") };
    juce::CriticalSection lock;
    std::map<juce::String, std::shared_ptr<const Peaks>> ready;
    std::set<juce::String> pending;
};
} // namespace campus
