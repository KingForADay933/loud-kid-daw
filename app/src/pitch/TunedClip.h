// LKA Campus: a clip played tuned, with VPitch's PSOLA shifter in driven mode (Spec 14). AGPLv3.
//
// The engine's disk reader calls the voice ahead of the play position, so the voice reads the file
// ahead by the shifter's latency and the tuned voice lands exactly where the take was recorded:
// no added track latency, no delay compensation, no render wait after an edit. Grains go on the
// pitch marks found by the analysis and consonant bursts pass once, untouched, so a clip sounds
// the same played from any point.
#pragma once
#include "PitchAnalyses.h"
#include <ClipProcessor.h>
#include <Snapshot.h>

namespace campus::pitch
{
class TunedClipProcessor : public engine::ClipProcessor
{
public:
    TunedClipProcessor (std::shared_ptr<const ClipAnalysis>, Plan, juce::String key, int channels);
    std::unique_ptr<engine::ClipVoice> createVoice() const override;
    juce::String contentKey() const override { return key; }

    const std::shared_ptr<const ClipAnalysis> analysis;
    const Plan plan;
    const juce::String key;
    const int channels;
};

/** For engine::SnapshotOptions::clipProcessor: the processor of a clip with pitch edits, or null
    (no audible edits, or its analysis is not ready yet; it is queued, and onAnalysed fires when it
    is). Processors are shared while their content is the same. Message thread. */
class TunedClips
{
public:
    explicit TunedClips (PitchAnalyses& a) : analyses (a) {}
    std::shared_ptr<const engine::ClipProcessor> processorFor (const Clip&, const AudioFile&, const engine::FileRef&);
    decltype (engine::SnapshotOptions::clipProcessor) source();

private:
    PitchAnalyses& analyses;
    std::map<juce::String, std::weak_ptr<const TunedClipProcessor>> made;
};
} // namespace campus::pitch
