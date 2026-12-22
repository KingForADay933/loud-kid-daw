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
#include <atomic>
#include <functional>
#include <vector>
#include "Editor.h"
#include "SongFolder.h"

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
                         Imported& out, const std::function<void (double)>& progress = {},
                         const std::function<bool()>& stop = {});

/** Band-limited (windowed-sinc) sample-rate conversion from reader into writer, reading the
    source once from start to end (MP3 readers seek badly). Writes
    round (length * outRate / inRate) samples. */
bool resample (juce::AudioFormatReader& reader, juce::AudioFormatWriter& writer, double outRate,
               const std::function<void (double)>& progress = {}, const std::function<bool()>& stop = {});

/** Imports files one after another on a worker thread, so a long MP3 doesn't freeze the window
    (it used to, for about 2 s per 3-minute beat). Only the files are written here: the song is
    changed on the message thread, by whoever polls isDone() and takes the results. Deleting the
    job stops it; the file it was converting is removed, finished ones stay in Audio/ (unused, so
    "Clean up unused audio" can take them). stop also gets each finished importInto's `stop`. */
class BackgroundImport : private juce::Thread
{
public:
    struct Item
    {
        juce::File source;
        juce::Result result = juce::Result::ok();
        Imported imported;
    };

    BackgroundImport (juce::StringArray files, juce::File audioFolder, double songRate);
    ~BackgroundImport() override;

    void start() { startThread(); }
    bool isDone() const noexcept { return done.load (std::memory_order_acquire); }
    /** 0..1 over all the files. Any thread. */
    double getProgress() const noexcept { return progress.load(); }
    /** The file being imported now ("Beat.mp3"), and how many in all. */
    juce::String currentName() const;
    int getNumFiles() const noexcept { return files.size(); }
    /** After isDone(): one item per file, in order. */
    std::vector<Item> takeResults();

private:
    void run() override;

    const juce::StringArray files;
    const juce::File audioFolder;
    const double songRate;
    std::vector<Item> results;
    std::atomic<bool> done { false };
    std::atomic<double> progress { 0.0 };
    mutable juce::CriticalSection nameLock;
    juce::String name;
};
/** One pool file brought to the song's rate by convertPoolToSongRate. */
struct PoolFix
{
    juce::String audioId, oldFile, newFile;  // files relative to the song folder
    double fromRate = 0;
};

struct PoolRateReport
{
    std::vector<PoolFix> fixed;
    juce::StringArray failed;                // "Beat.wav: why", for files that could not be converted
    bool anyFixed() const { return ! fixed.empty(); }
};

/** Repair for songs that hold a pool WAV at another rate than the song's: songs imported before
    imports were converted, or takes recorded while the interface ran at another rate. The engine
    plays pool files sample for sample, so such a file plays fast or slow and drifts away from
    its waveform. Each one is converted once to "<name> <rate>k.wav" next to it, at the song's
    rate, and its pool entry relinked (one undo step each). The original file stays in Audio/.
    Clip positions are already in song samples, so after this the sound lines up with the
    waveform as drawn. Missing files are skipped. Message thread. */
PoolRateReport convertPoolToSongRate (SongDocument&, const SongFolder&,
                                      const std::function<void (double)>& progress = {});

/** Pads that still play a sound from outside the song (a full path: a library sound given to a
    pad before the song was first saved, Spec 20) get a copy in Audio/ at the song's rate, and their
    entry becomes "song:<path>" with "source" kept as the library path. So a saved song plays the
    same on another PC or after the library moves. The same library file on several pads is copied
    once. Missing files are left as they are. One undo step. Returns how many pads changed; files
    that could not be copied are added to `failed` ("Kick.wav: why"). Message thread. */
int collectPadSounds (SongDocument&, const SongFolder&, juce::StringArray& failed);

/** The rate in a WAV's header, or 0 if it can't be read. */
double fileSampleRate (const juce::File&);
} // namespace campus::audioimport
