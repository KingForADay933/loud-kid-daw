// LKA Campus: renders the song to a WAV file (Spec 12, "How a render works"). AGPLv3.
//
// An export builds its own engine with the same graph builder and processors as playback, so the
// file matches what the user heard, and runs it block by block with no audio device:
//
//   1. a fresh engine at the song's rate, 512-sample blocks, every processor told it renders
//      offline (Spec 11), no loop, no metronome, no recording;
//   2. 2 seconds of pre-roll before the range (as much as there is before bar 1), thrown away;
//   3. the graph's total latency (Honor Roll's lookahead and the rest) rendered past the end and
//      trimmed from the start, so the file's first sample is the range's first sample;
//   4. the tail (Auto / Off / fixed), TPDF dither for 16 and 24 bit, written in chunks to a
//      partial file that becomes the real one only when the render finishes;
//   5. the loudness report, measured from the written file with LoudKidCore's BS.1770 meter.
//
// The caller drives it: renderSome() from a timer (the export panel) or in a loop (Campus
// --export). Message thread, because the engine follows the song and plug-ins live there.
#pragma once
#include "Engine.h"
#include "ExportLogic.h"

namespace campus
{
class Exporter
{
public:
    struct Job
    {
        SongDocument* doc = nullptr;
        juce::File songFolder;
        engine::ProcessorFactory factory;
        exporting::ExportSettings settings;
        exporting::RenderRange range;   // song samples
        juce::File target;              // the .wav to write (an existing file is replaced)
        /** Inline tuning (Spec 14): the same source the playing engine uses, so export matches playback. */
        decltype (engine::SnapshotOptions::clipProcessor) clipProcessor;
        /** The loudness report when it finishes (Spec 12). Render in place has no use for it. */
        bool measure = true;
    };

    explicit Exporter (Job);
    ~Exporter();

    /** Builds the export graph. Fails when there is nothing to render. */
    juce::Result begin();
    /** Renders for about maxMs of wall time (Real time: no faster than the song plays).
        Returns true while there is more to do. */
    bool renderSome (int maxMs);
    /** Stops and deletes the partial file (Spec 12: Cancel deletes it). */
    void cancel();

    double getProgress() const;          // 0 to 1 (the tail counts as its longest)
    double getSecondsLeft() const;
    bool isFinished() const { return finished; }
    juce::Result getResult() const { return result; }
    const exporting::Report& getReport() const { return report; }
    /** Total latency the export trimmed (samples), for tests. */
    int getTrimmedLatency() const { return latency; }

private:
    void finish();
    void measure();

    Job job;
    engine::Engine engine;
    double rate = 48000.0;
    juce::int64 preroll = 0, rangeLength = 0, framesIn = 0, framesWritten = 0;
    int latency = 0;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    juce::File partial;
    juce::AudioBuffer<float> io;
    std::unique_ptr<exporting::TailDetector> tail;
    std::unique_ptr<exporting::Ditherer> dither;
    bool started = false, finished = false, inTail = false;
    juce::Result result = juce::Result::ok();
    exporting::Report report;
    juce::uint32 startedAt = 0;
    double realTimeBudget = 0.0;
};
} // namespace campus
