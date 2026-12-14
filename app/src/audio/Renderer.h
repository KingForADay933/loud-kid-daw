// LKA Campus: render in place (Spec 21), the render itself. AGPLv3.
//
// Uses the export path (Spec 12) on a copy of the song that holds only what the plan renders
// (render::makeRenderSong), so the rendered audio matches what was heard: offline, 2 seconds of
// state pre-roll, latency trimmed, the tail kept while it rings. Then the file is finished:
//
//   - the tail is trimmed to its last sample above -90 dB (and never past plan.maxEnd);
//   - a source that is mono, through inserts that kept it mono, is written mono, and the -3 dB
//     the mono pan law put on it at the centre is taken back off (the new clip gets that law
//     again where it plays), so the render sits in the mix at the same level;
//   - 32-bit float WAV at the song's rate, Audio/<Track> R<n>.wav, never replacing a file.
//
// The caller drives it with renderSome() from a timer, so playback keeps going (its own engine).
#pragma once
#include "Exporter.h"
#include "RenderLogic.h"

namespace campus
{
class Renderer
{
public:
    struct Job
    {
        const SongDocument* doc = nullptr;
        juce::File songFolder;
        engine::ProcessorFactory factory;
        decltype (engine::SnapshotOptions::clipProcessor) clipProcessor;
        render::Plan plan;
    };

    explicit Renderer (Job);
    ~Renderer();

    juce::Result begin();
    /** Renders for about maxMs. True while there is more to do. */
    bool renderSome (int maxMs);
    /** Stops and deletes every file it was writing. */
    void cancel();

    double getProgress() const;
    bool isFinished() const { return finished; }
    juce::Result getResult() const { return result; }
    /** When finished: the file, relative to the song folder, with its hash, channels and length. */
    const render::Rendered& getRendered() const { return rendered; }
    const render::Plan& getPlan() const { return job.plan; }
    /** For tests: the gain the finish applied (1, or +3 dB for a mono pan-law source). */
    float getAppliedGain() const { return appliedGain; }

    /** -90 dB: where a tail counts as ended (Spec 12's auto tail). */
    static constexpr float tailThreshold = 3.1622777e-5f;

private:
    void finish();

    Job job;
    std::unique_ptr<SongDocument> renderDoc;
    std::unique_ptr<Exporter> exporter;
    juce::File raw, target;
    bool monoPanLaw = false, finished = false;
    float appliedGain = 1.0f;
    juce::Result result = juce::Result::ok();
    render::Rendered rendered;
};
} // namespace campus
