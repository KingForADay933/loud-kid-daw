// LKA Campus: what the mixer panel reads from the audio engine (meters, plug-in processors). AGPLv3.
//
// EngineTransport implements it. Screenshots and tests run without it (the panel then shows
// still meters), so the panel only ever holds a pointer that may be null.
#pragma once
#include "Processor.h"

namespace campus
{
class MixerAudio
{
public:
    virtual ~MixerAudio() = default;

    struct Meter { float peakL = 0, peakR = 0, rmsL = 0, rmsR = 0; };
    /** Peak and loudest block RMS since the last call, linear. Message thread. */
    virtual Meter readMeter (const juce::String& trackId) = 0;
    /** Master output since the last call, for the loudness meters. Returns frames read. */
    virtual int readMasterTap (float* left, float* right, int maxFrames) = 0;
    /** The processor playing an insert, for its editor window (nullptr if none yet). */
    virtual std::shared_ptr<engine::Processor> findProcessor (const juce::String& insertId) = 0;
    virtual double getSampleRate() const = 0;
    virtual bool isPlaying() const = 0;
};
} // namespace campus
