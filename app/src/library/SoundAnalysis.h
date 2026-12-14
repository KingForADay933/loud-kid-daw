// LKA Campus sound browser: measuring a sound when it is indexed (Spec 20, "Tags" 2 and "Sound-alike"). AGPLv3.
//
// Ordinary DSP, no downloaded model, so it runs offline and costs nothing (open question 47):
//   - type from the sound's shape (attack, length, pitch, brightness, noisiness);
//   - key for tonal sounds (the pitch of a one-shot; a key profile match for loops);
//   - BPM for loops (onset rhythm, snapped to a whole number of bars when the length agrees);
//   - a short fingerprint: brightness, noisiness (overall and above 2 kHz), low-end share, attack
//     punch and bursts, decay, length, pitched or not, and
//     a 13-band timbre summary over the attack and over the body. Similarity is the distance
//     between fingerprints. The sound is normalised to its peak first, so level never matters,
//     and bands are in Hz, so the file's sample rate doesn't either.
// Headless; tested in CampusLibraryTests.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

namespace campus::library
{
struct Measurements
{
    bool ok = false;           // false: unreadable or silent
    double lengthSec = 0;      // the file's length
    double soundSec = 0;       // until it falls 60 dB under its peak
    double attackMs = 0;       // start to loudest point
    double decaySec = 0;       // loudest point to 20 dB down
    double centroidHz = 0;     // brightness
    double flatness = 0;       // noisiness, 0 (pure tone) to 1 (white noise)
    double pitchHz = 0;        // 0 = no clear pitch
    int onsets = 0;            // hits found
    int attackBursts = 1;      // separate bursts in the first 60 ms above 1 kHz (claps have several)
    double lowRatio = 0;       // share of the energy under 400 Hz (snares have a body; hats don't)
    double highFlatness = 0;   // noisiness above 2 kHz
    double bpm = 0;            // loops only, 0 = unknown
    juce::String key;          // "F", "C#m"; empty when not tonal
    juce::String type;         // the type the sound suggests (types() id)
    std::vector<float> fingerprint;
};

/** Fingerprint length (floats). */
constexpr int fingerprintSize = 35;

/** Measures up to the first 30 seconds of a sound. `nameSaysLoop` lets a long one-shot named
    "loop" be measured as a loop (key profile, BPM). */
Measurements analyse (const juce::AudioBuffer<float>&, double sampleRate, bool nameSaysLoop = false);
/** Reads and measures a file (WAV, AIFF, FLAC, MP3, OGG). */
Measurements analyseFile (const juce::File&, juce::AudioFormatManager&, bool nameSaysLoop = false);

/** Distance between two fingerprints: 0 = the same sound. */
float distance (const std::vector<float>&, const std::vector<float>&);

/** The MIDI note nearest a frequency (69 = A 440). */
int noteOf (double hz);
} // namespace campus::library
