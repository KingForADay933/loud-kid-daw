// LKA Campus: bringing an audio file into a song's Audio/ folder (Spec 2 import rule). AGPLv3.
//
// Spec 2: every file in Audio/ is a WAV, and a file at another sample rate is converted once on
// import (the engine plays pool files sample for sample, so a 44.1 kHz beat in a 48 kHz song
// would otherwise play fast and sharp). So:
//   - a WAV already at the song's rate is copied byte for byte;
//   - anything else (MP3, OGG, FLAC, AIFF, or a WAV at another rate) is decoded and written as a
//     new WAV at the song's rate. Lossy files (MP3, OGG) and resampled files are written as
//     32-bit float, so peaks over 0 dB that decoding or resampling makes are kept, not clipped.
// The original file is never touched. Headless: tested in CampusTimelineTests.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>

namespace campus::audioimport
{
/** Extensions Campus can import, lower case with the dot. */
const juce::StringArray& extensions();
/** True if the file's extension is one Campus imports (any case). */
bool canImport (const juce::String& path);
/** "*.wav;*.mp3;..." for a file chooser. */
juce::String chooserPattern();

struct Imported
{
    juce::File file;          // the new file in Audio/
    int channels = 0;
    juce::int64 length = 0;   // samples, at the song's rate
    bool converted = false;   // false = copied byte for byte
};

/** Brings source into audioFolder (made if missing) under a free name ("Beat.wav", "Beat 2.wav"),
    as a WAV at songRate. progress, if given, gets 0..1 now and then. On failure nothing is left
    behind in audioFolder. */
juce::Result importInto (const juce::File& source, const juce::File& audioFolder, double songRate,
                         Imported& out, const std::function<void (double)>& progress = {});

/** Band-limited (windowed-sinc) sample-rate conversion from reader into writer, reading the
    source once from start to end (MP3 readers seek badly). Writes
    round (length * outRate / inRate) samples. */
bool resample (juce::AudioFormatReader& reader, juce::AudioFormatWriter& writer, double outRate,
               const std::function<void (double)>& progress = {});
} // namespace campus::audioimport
