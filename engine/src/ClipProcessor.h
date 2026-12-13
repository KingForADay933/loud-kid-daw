// LKA Campus engine: clip audio changed on its way off the disk (Spec 14, inline tuning). AGPLv3.
//
// The engine knows nothing about tuning. A Region can carry a ClipProcessor: the disk reader then
// plays that stretch of the file through one of its voices instead of copying it. The disk reader
// already renders about 2 s ahead of the play position, so a voice can read as far ahead of the
// audio it writes as it needs: tuning adds no latency to the track and needs no delay compensation
// (Spec 3), and nothing heavy ever runs on the audio thread.
//
// The app implements these (app/src/pitch/TunedClip.*) with VPitch's PSOLA shifter.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <memory>

namespace campus::engine
{
/** Plays one stretch of one file. Disk-reader thread only; may allocate when it (re)starts. */
class ClipVoice
{
public:
    virtual ~ClipVoice() = default;

    /** Reads file frames [start, start + n) into dst (2 channels, from sample 0, at least n long).
        dst is cleared first; frames outside the file stay silent. */
    using Reader = std::function<void (juce::int64 start, int n, juce::AudioBuffer<float>& dst)>;

    /** Writes the processed sound of file frames [from, from + n) into out at outOffset (2
        channels, overwriting). Successive calls normally continue where the last one ended; any
        other `from` (a locate, a loop) is a fresh start. */
    virtual void render (juce::int64 from, int n, juce::AudioBuffer<float>& out, int outOffset, const Reader& read) = 0;
};

/** What to do to a region's audio. Immutable and shared by every snapshot that plays it. */
class ClipProcessor
{
public:
    virtual ~ClipProcessor() = default;
    virtual std::unique_ptr<ClipVoice> createVoice() const = 0;
    /** Two processors with the same key sound the same: a new snapshot whose regions differ only by
        processor objects with equal keys keeps the playing stream (and its voices). */
    virtual juce::String contentKey() const = 0;
};
} // namespace campus::engine
