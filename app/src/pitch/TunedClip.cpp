// LKA Campus: tuned clip playback (Spec 14). AGPLv3.
#include "TunedClip.h"
#include <psola_shifter.h>

namespace campus::pitch
{
namespace
{
class TunedVoice : public engine::ClipVoice
{
public:
    explicit TunedVoice (const TunedClipProcessor& p) : proc (p)
    {
        const auto& c = proc.analysis->curve;
        for (auto& s : shifters)
            s.prepare (c.sampleRate, c.minHz, c.maxHz, 0);
        latency = shifters[0].latencySamples();
        driven.marks = c.marks.data();
        driven.markCount = c.marks.size();
        driven.bursts = c.bursts.data();
        driven.burstCount = c.bursts.size();
    }

    void render (juce::int64 from, int n, juce::AudioBuffer<float>& out, int outOffset, const Reader& read) override
    {
        if (from != nextOut)
            restart (from, read);
        if (in.getNumSamples() < n) in.setSize (2, n, false, false, true);
        read (inPos, n, in);
        const int chans = proc.channels > 1 ? 2 : 1;
        for (int i = 0; i < n; ++i)
        {
            const auto f = inPos + i;
            step (f);
            for (int c = 0; c < chans; ++c)
                out.setSample (c, outOffset + i, shifters[(size_t) c].process (in.getSample (c, i), period, ratio));
        }
        if (chans == 1)
            out.copyFrom (1, outOffset, out, 0, outOffset, n);
        inPos += n;
        nextOut = from + n;
    }

private:
    /** The driven values for input sample f (period and ratio describe that very sample). */
    void step (juce::int64 f)
    {
        const double s = (double) f;
        period = proc.analysis->curve.periodAt (s);
        ratio = proc.plan.ratioAt (s);
        if ((f & 63) == 0)
        {
            const float fm = proc.plan.formantAt (s);
            if (! juce::exactlyEqual (fm, formant))
            {
                formant = fm;
                for (auto& sh : shifters) sh.setFormantShift (fm);
            }
        }
    }

    /** A fresh start at file sample `at`: one latency of audio before it primes the grains, then
        one latency more fills the shifter, so the first sample out is `at` itself. */
    void restart (juce::int64 at, const Reader& read)
    {
        const int preroll = latency;
        const auto origin = at - preroll;
        driven.origin = origin;
        formant = 0.0f;
        for (auto& sh : shifters)
        {
            sh.reset();
            sh.setDriven (driven);
            sh.setFormantShift (0.0f);
        }
        const int prime = preroll + latency;
        if (in.getNumSamples() < prime) in.setSize (2, prime, false, false, true);
        read (origin, prime, in);
        const int chans = proc.channels > 1 ? 2 : 1;
        for (int i = 0; i < prime; ++i)
        {
            step (origin + i);
            for (int c = 0; c < chans; ++c)
                shifters[(size_t) c].process (in.getSample (c, i), period, ratio);
        }
        inPos = origin + prime;
        nextOut = at;
    }

    const TunedClipProcessor& proc;
    std::array<tuner::PsolaShifter, 2> shifters;
    tuner::PsolaShifter::Driven driven;
    int latency = 0;
    juce::int64 nextOut = std::numeric_limits<juce::int64>::min(), inPos = 0;
    float period = 0.0f, ratio = 1.0f, formant = 0.0f;
    juce::AudioBuffer<float> in;
};
} // namespace

TunedClipProcessor::TunedClipProcessor (std::shared_ptr<const ClipAnalysis> a, Plan p, juce::String k, int ch)
    : analysis (std::move (a)), plan (std::move (p)), key (std::move (k)), channels (ch)
{
}

std::unique_ptr<engine::ClipVoice> TunedClipProcessor::createVoice() const
{
    return std::make_unique<TunedVoice> (*this);
}

std::shared_ptr<const engine::ClipProcessor> TunedClips::processorFor (const Clip& clip, const AudioFile& af, const engine::FileRef& ref)
{
    const auto edits = PitchEdits::fromVar (clip.getPitch());
    if (edits.notes.empty()) return nullptr;
    auto analysis = analyses.get (ref.file, af.getHash(), edits.range, true, false);
    if (analysis == nullptr) return nullptr;
    const auto key = analysis->hash + "-" + toString (edits.range) + "-v" + juce::String (tuner::PitchAnalysis::kVersion)
                     + "-" + juce::JSON::toString (edits.toVar(), true);
    if (auto it = made.find (key); it != made.end())
        if (auto p = it->second.lock())
            return p;
    auto plan = buildPlan (analysis->curve, notesFor (analysis->curve, analysis->notes, edits));
    if (! plan.any) return nullptr;
    auto p = std::make_shared<const TunedClipProcessor> (analysis, std::move (plan), key, juce::jmax (1, ref.channels));
    made[key] = p;
    // Forget processors nobody plays any more.
    for (auto it = made.begin(); it != made.end();)
        it = it->second.expired() ? made.erase (it) : std::next (it);
    return p;
}

decltype (engine::SnapshotOptions::clipProcessor) TunedClips::source()
{
    return [this] (const Clip& c, const AudioFile& af, const engine::FileRef& ref) { return processorFor (c, af, ref); };
}
} // namespace campus::pitch
