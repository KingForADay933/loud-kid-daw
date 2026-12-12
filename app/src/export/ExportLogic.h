// LKA Campus: WAV export settings and the small pieces of a render that need no engine (Spec 12). AGPLv3.
//
// Headless and tested (CampusTimelineTests). The render itself is Exporter (app/src/audio).
#pragma once
#include <juce_core/juce_core.h>

namespace campus::exporting
{
/** The export panel (Spec 12 table). Saved with the song (Song "export"), so the next export of
    the same song is one click. */
struct ExportSettings
{
    enum class Range { song, loop, selection };
    enum class Tail { automatic, off, fixed };

    Range range = Range::song;
    bool mixOnly = false;          // before the master's inserts, for a mastering engineer
    int bits = 24;                 // 16, 24 or 32 (float)
    bool dither = true;            // 16- and 24-bit only
    Tail tail = Tail::automatic;
    double tailSeconds = 2.0;      // Tail::fixed
    bool realTime = false;
    juce::String folder;           // empty = Exports/ in the song folder
    bool showInFolder = true;

    juce::var toVar() const;
    static ExportSettings fromVar (const juce::var&);
};

/** Spec 12 "Tail Auto": until below -90 dBFS for 1 second, at most 10 seconds. */
inline constexpr double autoTailThresholdDb = -90.0, autoTailQuietSeconds = 1.0, autoTailMaxSeconds = 10.0;
/** Spec 12 "Pre-roll for state". */
inline constexpr double prerollSeconds = 2.0;
/** Spec 12: the export graph runs in 512-sample blocks. */
inline constexpr int renderBlock = 512;

/** "<Song name> (Master).wav" or "<Song name> (Mix).wav", with characters Windows forbids
    replaced. */
juce::String defaultFileName (const juce::String& songName, bool mixOnly);
juce::String safeFileName (const juce::String&);
/** The file to write, never an existing one: "Late Night (Master) 2.wav" and so on. The panel
    asks before overwriting; this is the name it proposes instead. */
juce::File freeFile (const juce::File& wanted);

/** Samples to render, in song samples. Whole song runs from bar 1 to the end of the last clip. */
struct RenderRange { juce::int64 start = 0, end = 0; bool isEmpty() const { return end <= start; } };
RenderRange rangeFor (ExportSettings::Range, juce::int64 contentEnd, RenderRange loop, RenderRange selection);

/** Decides when an automatic tail ends (Spec 12). Feed it the output after the range end. */
class TailDetector
{
public:
    TailDetector (double sampleRate, ExportSettings::Tail, double fixedSeconds);
    /** Returns how many of these n frames belong in the file; fewer than n means the tail ended. */
    int feed (const float* const* channels, int numChannels, int n);
    bool finished() const { return done; }

private:
    ExportSettings::Tail mode;
    juce::int64 maxFrames, quietNeeded, written = 0, quietRun = 0;
    float threshold;
    bool done = false;
};

/** TPDF dither, once, at the very end, when going below 32-bit float (Spec 12). Adds triangular
    noise of one LSB peak to each sample. Deterministic for a given seed. */
class Ditherer
{
public:
    explicit Ditherer (int bits, juce::int64 seed = 0x10adc1d);
    void apply (float* const* channels, int numChannels, int n) noexcept;

private:
    float lsb;
    juce::Random random;
};

/** EBU Tech 3342 loudness range from short-term (3 s) loudness readings taken every 100 ms:
    absolute gate -70 LUFS, relative gate -20 LU, then the 10th to 95th percentile spread. */
double loudnessRange (std::vector<float> shortTermLufs);

/** The report shown when an export finishes (Spec 12, "The loudness report"). */
struct Report
{
    juce::String fileName;     // relative to the song folder when inside it
    int bits = 24;
    double sampleRate = 48000.0, seconds = 0.0;
    double integratedLufs = -100.0, truePeakDb = -100.0, rangeLu = 0.0;
    juce::String toText() const;
    /** "True peak is above -1 dBTP ..." when it is, else empty. */
    juce::String note() const;
};
juce::String formatDuration (double seconds);   // "3:12"
} // namespace campus::exporting
