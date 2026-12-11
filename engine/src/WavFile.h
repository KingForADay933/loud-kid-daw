// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <juce_core/juce_core.h>

namespace campus::engine
{
/** Minimal WAV writer: 32-bit float (recordings, Spec 2) or 24-bit PCM (test clips).
    updateHeader() rewrites the RIFF and data sizes and flushes to disk, so the file
    is readable up to that point even if the app dies (Spec 4, take writer). */
class WavFileWriter
{
public:
    enum class Format { float32, pcm24 };

    ~WavFileWriter() { close(); }

    bool open (const juce::File& file, double sampleRate, int numChannels, Format format);
    bool write (const float* const* channels, int numFrames);
    bool writeSilence (int numFrames);
    bool updateHeader();
    bool close();

    bool isOpen() const noexcept          { return stream != nullptr; }
    int numChannels() const noexcept      { return channels; }
    int64_t framesWritten() const noexcept { return frames; }
    const juce::File& getFile() const noexcept { return file; }

private:
    bool writeHeader();

    juce::File file;
    std::unique_ptr<juce::FileOutputStream> stream;
    std::vector<char> scratch;
    Format format = Format::float32;
    int channels = 0;
    double rate = 48000.0;
    int64_t frames = 0;
    static constexpr int64_t dataStart = 44;
};

/** What a header check found in a WAV file, read independently of JUCE's reader. */
struct WavInspection
{
    bool parsed = false;
    juce::String error;
    int formatTag = 0, channels = 0, bitsPerSample = 0;
    double sampleRate = 0;
    int64_t framesInHeader = 0;   // data-chunk size from the header, in frames
    int64_t framesOnDisk = 0;     // frames the file's length can hold
};

WavInspection inspectWav (const juce::File& file);
}
