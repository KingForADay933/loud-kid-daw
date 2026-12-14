// LKA Campus: a silent stand-in for the audio engine. AGPLv3.
//
// Moves the playhead on the system clock so the window can be built and tested before the
// engine library lands (the engine is its own piece of work). It makes no sound and records
// nothing; getStatusText() says so.
#pragma once
#include "Transport.h"

namespace campus
{
class StubTransport final : public Transport
{
public:
    void setSong (SongDocument* s) override { song = s; stop(); position = 0; }

    void play() override;
    void stop() override;
    bool isPlaying() const override { return playing; }

    void record() override { recording = true; play(); }
    bool isRecording() const override { return recording && playing; }

    juce::int64 getPositionSamples() const override;
    void setPositionSamples (juce::int64 p) override;

    juce::String getStatusText() const override { return "No audio engine yet"; }
    /** Lit when an audio or vocal track is armed, as the engine's would be (screenshots). */
    bool isCaptureOn() const override
    {
        if (song == nullptr) return false;
        for (auto& t : song->getSong().getTracks())
            if (t.isArmed() && (t.getType() == TrackType::vocal || t.getType() == TrackType::audio)) return true;
        return false;
    }

    /** Tests: the clock in milliseconds (defaults to the system's). */
    std::function<double()> clock = [] { return juce::Time::getMillisecondCounterHiRes(); };

private:
    double sampleRate() const;
    SongDocument* song = nullptr;
    bool playing = false, recording = false;
    juce::int64 position = 0;   // where play started, or where it stopped
    double startedAtMs = 0;
};
} // namespace campus
