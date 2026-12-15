// LKA Campus: 808, the built-in gliding sub-bass generator. AGPLv3.
#include "Bass808.h"
#include <cmath>

namespace campus
{
namespace
{
constexpr double twoPi = 6.283185307179586;
constexpr float silent = 1.0e-5f;   // -100 dB: the voice stops
constexpr double attackMs = 2.0;    // every hit fades in this fast from where it was (no click)
constexpr double cutReleaseMs = 30.0;

double midiToHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
} // namespace

const std::array<Bass808::Param, Bass808::numParams>& Bass808::params()
{
    static const std::array<Param, numParams> p { {
        { "level",     "Level",      -24.0,     6.0,   -6.0, "dB" },
        { "length",    "Length",     100.0,  5000.0, 1500.0, "ms" },   // to -60 dB
        { "glide",     "Glide",       10.0,   500.0,   60.0, "ms" },   // Spec 7's slide time
        { "punch",     "Punch",        0.0,    24.0,   12.0, "st" },   // pitch drop at each hit
        { "punchTime", "Punch time",   5.0,   200.0,   35.0, "ms" },
        { "drive",     "Drive",        0.0,   100.0,   20.0, "%" },
        { "tone",      "Tone",       200.0, 12000.0, 4000.0, "Hz" },
        { "velocity",  "Velocity",     0.0,   100.0,   50.0, "%" },    // how much velocity changes level
        { "cut",       "Cut at note end", 0.0,  1.0,    0.0, "" },
    } };
    return p;
}

Bass808::Bass808 (const juce::var& savedParams)
{
    for (size_t i = 0; i < values.size(); ++i)
        values[i].store ((float) params()[i].def);
    if (auto* obj = savedParams.getDynamicObject())
        for (auto& prop : obj->getProperties())
            setParameter (prop.name.toString(), (double) prop.value);
}

void Bass808::setParameter (const juce::String& id, double value)
{
    const int i = automationIndex (id);
    if (i >= 0) setAutomatedValue (i, value);
}

double Bass808::getParameter (const juce::String& id) const
{
    const int i = automationIndex (id);
    return i >= 0 ? (double) values[(size_t) i].load() : 0.0;
}

std::vector<engine::Processor::AutoParam> Bass808::automatableParameters() const
{
    std::vector<AutoParam> out;
    for (int i = 0; i < numParams; ++i)
        out.push_back ({ params()[(size_t) i].id, params()[(size_t) i].name, automationRange (i) });
    return out;
}

int Bass808::automationIndex (const juce::String& id) const
{
    for (int i = 0; i < numParams; ++i)
        if (id == params()[(size_t) i].id) return i;
    return -1;
}

autom::Range Bass808::automationRange (int i) const
{
    autom::Range r;
    if (! juce::isPositiveAndBelow (i, (int) numParams)) return r;
    const auto& p = params()[(size_t) i];
    r.min = p.min; r.max = p.max; r.def = p.def; r.unit = p.unit;
    if (i == cut) r.scale = autom::Range::Scale::toggle;
    else if (i == length || i == glide || i == punchTime || i == tone)
    {
        r.scale = autom::Range::Scale::skewed;
        r.skew = 0.4;
    }
    return r;
}

void Bass808::setAutomatedValue (int i, double v) noexcept
{
    if (! juce::isPositiveAndBelow (i, (int) numParams)) return;
    const auto& p = params()[(size_t) i];
    values[(size_t) i].store ((float) juce::jlimit (p.min, p.max, v), std::memory_order_relaxed);
}

void Bass808::prepare (double sampleRate, int)
{
    rate = sampleRate > 0 ? sampleRate : 48000.0;
    numHeld = 0;
    active = releasing = false;
    amp = 0.0f;
    tone1 = tone2 = 0.0f;
    glideLeft = attackLeft = 0;
    smoothedCutoff = values[tone].load();
    smoothedLevel = juce::Decibels::decibelsToGain (values[level].load());
    shownPitch = -1.0;
}

void Bass808::startGlide (double toNote) noexcept
{
    target = toNote;
    const double ms = values[glide].load (std::memory_order_relaxed);
    glideLeft = juce::jmax (1, (int) std::lround (ms * 0.001 * rate));
    glideStep = (target - pitch) / (double) glideLeft;
}

void Bass808::noteOn (int note, int vel) noexcept
{
    // Keep the held list unique and in press order.
    for (int i = 0; i < numHeld; ++i)
        if (held[(size_t) i] == note)
        {
            for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
            --numHeld;
            break;
        }
    const bool legato = numHeld > 0 && active && ! releasing;
    if (numHeld == (int) held.size())   // full: forget the oldest
    {
        for (int j = 0; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
        --numHeld;
    }
    held[(size_t) numHeld++] = note;

    if (legato)
    {
        // A slide: the voice bends to the new note and its envelope carries on.
        startGlide (note);
        return;
    }
    const float vs = values[velocity].load (std::memory_order_relaxed) / 100.0f;
    peak = (1.0f - vs) + vs * (float) juce::jlimit (1, 127, vel) / 127.0f;
    pitch = target = note;
    glideLeft = 0;
    punchAmount = values[punch].load (std::memory_order_relaxed);
    // Fade from wherever the envelope is to the peak; the phase carries on, so no click.
    attackLeft = juce::jmax (1, (int) std::lround (attackMs * 0.001 * rate));
    attackStep = (peak - amp) / (float) attackLeft;
    active = true;
    releasing = false;
}

void Bass808::noteOff (int note) noexcept
{
    int found = -1;
    for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] == note) found = i;
    if (found < 0) return;
    const bool wasTop = found == numHeld - 1;
    for (int j = found; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
    --numHeld;
    if (! active) return;
    if (numHeld > 0)
    {
        if (wasTop) startGlide (held[(size_t) numHeld - 1]);   // back to the key still held
        return;
    }
    if (values[cut].load (std::memory_order_relaxed) >= 0.5f) releasing = true;
}

void Bass808::render (float* left, float* right, int n) noexcept
{
    if (n <= 0) return;
    const float lengthMs = values[length].load (std::memory_order_relaxed);
    const float decay = (float) std::exp (std::log (0.001) / (juce::jmax (1.0, (double) lengthMs) * 0.001 * rate));
    const float release = (float) std::exp (std::log (0.001) / (cutReleaseMs * 0.001 * rate));
    const double punchTau = juce::jmax (1.0, (double) values[punchTime].load (std::memory_order_relaxed)) * 0.001 * rate / 3.0;
    const double punchDecay = std::exp (-1.0 / punchTau);   // ~95 % gone after Punch time
    const float driveAmt = values[drive].load (std::memory_order_relaxed) / 100.0f;
    const float driveGain = 1.0f + 14.0f * driveAmt * driveAmt;
    const float driveNorm = 1.0f / std::tanh (driveGain);

    // Tone and level glide over ~10 ms so automation and knob moves don't zipper.
    const float smooth = 1.0f - std::exp (-(float) n / (0.01f * (float) rate));
    smoothedCutoff += (values[tone].load (std::memory_order_relaxed) - smoothedCutoff) * smooth;
    const float targetLevel = juce::Decibels::decibelsToGain (values[level].load (std::memory_order_relaxed));
    const float levelFrom = smoothedLevel;
    smoothedLevel += (targetLevel - smoothedLevel) * smooth;
    const float levelStep = (smoothedLevel - levelFrom) / (float) n;
    float lvl = levelFrom;

    // 2-pole state-variable low-pass (topology-preserving), Q = 0.707.
    const float g = (float) std::tan (juce::MathConstants<double>::pi * juce::jmin ((double) smoothedCutoff, rate * 0.45) / rate);
    const float k = 1.41421356f;
    const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;

    for (int i = 0; i < n; ++i)
    {
        lvl += levelStep;
        if (! active) { continue; }
        if (glideLeft > 0)
        {
            pitch += glideStep;
            if (--glideLeft == 0) pitch = target;
        }
        punchAmount *= punchDecay;
        phase += midiToHz (pitch + punchAmount) / rate;
        phase -= std::floor (phase);

        if (attackLeft > 0) { amp += attackStep; --attackLeft; }
        else amp *= releasing ? release : decay;

        float x = (float) std::sin (twoPi * phase);
        if (driveAmt > 0.0005f) x = std::tanh (driveGain * x) * driveNorm;
        // Filter.
        const float v3 = x - tone2;
        const float v1 = a1 * tone1 + a2 * v3;
        const float v2 = tone2 + a2 * tone1 + a3 * v3;
        tone1 = 2.0f * v1 - tone1;
        tone2 = 2.0f * v2 - tone2;
        const float y = v2 * amp * lvl;
        left[i] += y;
        if (right != nullptr) right[i] += y;

        if (attackLeft == 0 && amp < silent)
        {
            active = releasing = false;
            amp = 0.0f;
        }
    }
    if (! juce::isPositiveAndBelow (std::abs (tone1) + std::abs (tone2), 100.0f)) tone1 = tone2 = 0.0f;   // never let a NaN stick
}

void Bass808::process (float* const* ch, int numChannels, int n, const engine::ProcessContext& ctx) noexcept
{
    if (n <= 0 || numChannels <= 0) return;
    float* left = ch[0];
    float* right = numChannels > 1 ? ch[1] : nullptr;
    if (silenceNext.exchange (false))
    {
        numHeld = 0;
        active = releasing = false;
        amp = 0.0f;
        glideLeft = attackLeft = 0;
    }
    int pos = 0;
    if (ctx.midi != nullptr)
        for (const auto meta : *ctx.midi)
        {
            const int at = juce::jlimit (0, n, meta.samplePosition);
            if (at > pos) { render (left + pos, right != nullptr ? right + pos : nullptr, at - pos); pos = at; }
            const auto m = meta.getMessage();
            if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getVelocity());
            else if (m.isNoteOff()) noteOff (m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { numHeld = 0; releasing = active; }
        }
    render (left + pos, right != nullptr ? right + pos : nullptr, n - pos);
    shownPitch.store (active ? pitch : -1.0, std::memory_order_relaxed);
}
} // namespace campus
