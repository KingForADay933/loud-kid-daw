// LKA Campus engine: the sound browser's preview bus (Spec 20). AGPLv3.
#include "Preview.h"

namespace campus::engine
{
PreviewPlayer::~PreviewPlayer()
{
    delete pending.exchange (nullptr);
    delete current;
    delete fading;
    collect();
}

void PreviewPlayer::play (std::shared_ptr<const juce::AudioBuffer<float>> sound, float gain, juce::int64 startAt)
{
    collect();
    auto* s = new Slot { std::move (sound), gain, startAt };
    active.store (s->sound != nullptr && s->sound->getNumSamples() > 0);
    delete pending.exchange (s);   // one the audio thread never took
}

void PreviewPlayer::stop()
{
    play (nullptr, 0.0f, -1);
}

void PreviewPlayer::collect()
{
    Slot* s = nullptr;
    while (retired.pop (s))
        delete s;
}

void PreviewPlayer::retire (Slot* s) noexcept
{
    if (s != nullptr && ! retired.push (s))
        jassertfalse;   // 64 slots unreturned: collect() isn't being called; leaks rather than frees here
}

void PreviewPlayer::mix (float* const* outs, int numOuts, int len, juce::int64 pos, bool playing) noexcept
{
    if (auto* next = pending.exchange (nullptr))
    {
        // The sound that was playing fades out over 64 samples instead of clicking off.
        retire (fading);
        fading = nullptr;
        if (current != nullptr && started && current->sound != nullptr && readPos < current->sound->getNumSamples())
        {
            fading = current;
            fadePos = readPos;
            fadeLeft = fadeSamples;
        }
        else
            retire (current);
        current = next;
        active.store (next->sound != nullptr && next->sound->getNumSamples() > 0);
        readPos = 0;
        started = false;
    }
    if (numOuts <= 0 || len <= 0) return;
    float* l = outs[0];
    float* r = numOuts > 1 ? outs[1] : nullptr;

    auto add = [&] (const juce::AudioBuffer<float>& b, juce::int64 from, int outOffset, int n, float g0, float g1)
    {
        const int chans = b.getNumChannels();
        for (int i = 0; i < n; ++i)
        {
            const float g = n > 1 ? g0 + (g1 - g0) * (float) i / (float) (n - 1) : g0;
            const float a = b.getSample (0, (int) (from + i)) * g;
            const float c = (chans > 1 ? b.getSample (1, (int) (from + i)) : b.getSample (0, (int) (from + i))) * g;
            if (l != nullptr) l[outOffset + i] += a;
            if (r != nullptr) r[outOffset + i] += c;
        }
    };

    if (fading != nullptr)
    {
        const auto& b = *fading->sound;
        const int n = (int) juce::jmin<juce::int64> ({ (juce::int64) len, (juce::int64) fadeLeft, b.getNumSamples() - fadePos });
        const float g0 = fading->gain * (float) fadeLeft / fadeSamples;
        const float g1 = fading->gain * (float) (fadeLeft - n) / fadeSamples;
        if (n > 0) add (b, fadePos, 0, n, g0, g1);
        fadePos += n;
        fadeLeft -= n;
        if (fadeLeft <= 0 || fadePos >= b.getNumSamples())
        {
            retire (fading);
            fading = nullptr;
        }
    }

    if (current == nullptr || current->sound == nullptr)
    {
        if (current != nullptr) { retire (current); current = nullptr; }
        active.store (false);
        return;
    }
    const auto& b = *current->sound;
    int offset = 0;
    if (! started)
    {
        if (current->startAt >= 0 && playing)
        {
            if (current->startAt >= pos + len) return;                 // not this block yet
            offset = (int) juce::jmax<juce::int64> (0, current->startAt - pos);
        }
        started = true;
    }
    const int n = (int) juce::jmin<juce::int64> (len - offset, b.getNumSamples() - readPos);
    if (n > 0)
    {
        add (b, readPos, offset, n, current->gain, current->gain);
        readPos += n;
    }
    if (readPos >= b.getNumSamples())
    {
        retire (current);
        current = nullptr;
        active.store (false);
    }
}
} // namespace campus::engine
