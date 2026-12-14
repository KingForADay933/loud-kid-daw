// LKA Campus sound browser: measuring sounds (Spec 20). AGPLv3.
#include "SoundAnalysis.h"
#include "NameTags.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace campus::library
{
namespace
{
constexpr int numBands = 13;
constexpr double bandLo = 30.0, bandHi = 16000.0;

double bandEdge (int i) { return bandLo * std::pow (bandHi / bandLo, (double) i / numBands); }

/** YIN (de Cheveigne and Kawahara 2002) on a short mono window; returns Hz or 0. */
double yinPitch (const float* x, int len, double rate, double minHz, double maxHz, double& clarity)
{
    clarity = 0;
    const int tauMax = juce::jmin (len / 2, (int) (rate / minHz));
    const int tauMin = juce::jmax (2, (int) (rate / maxHz));
    const int w = len - tauMax;
    if (tauMax <= tauMin + 2 || w < 16) return 0;
    std::vector<double> d ((size_t) tauMax + 1, 0.0), cm ((size_t) tauMax + 1, 1.0);
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double s = 0;
        for (int j = 0; j < w; ++j) { const double diff = x[j] - x[j + tau]; s += diff * diff; }
        d[(size_t) tau] = s;
    }
    double running = 0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        running += d[(size_t) tau];
        cm[(size_t) tau] = running > 0 ? d[(size_t) tau] * tau / running : 1.0;
    }
    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
        if (cm[(size_t) tau] < 0.15)
        {
            while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
            best = tau;
            break;
        }
    if (best < 0)
    {
        best = tauMin;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (cm[(size_t) tau] < cm[(size_t) best]) best = tau;
    }
    clarity = 1.0 - cm[(size_t) best];
    double t = best;
    if (best > 1 && best < tauMax)
    {
        const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
        const double den = a - 2 * b + c;
        if (std::abs (den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    return t > 0 ? rate / t : 0;
}

/** Krumhansl-Kessler key profiles; returns the best key and its correlation. */
std::pair<juce::String, double> keyFromChroma (const double* chroma)
{
    static const double major[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [] (const double* a, const double* b)
    {
        double ma = 0, mb = 0;
        for (int i = 0; i < 12; ++i) { ma += a[i]; mb += b[i]; }
        ma /= 12; mb /= 12;
        double num = 0, da = 0, db = 0;
        for (int i = 0; i < 12; ++i) { num += (a[i] - ma) * (b[i] - mb); da += (a[i] - ma) * (a[i] - ma); db += (b[i] - mb) * (b[i] - mb); }
        return da > 0 && db > 0 ? num / std::sqrt (da * db) : 0.0;
    };
    double bestR = -2;
    juce::String best;
    for (int tonic = 0; tonic < 12; ++tonic)
        for (int m = 0; m < 2; ++m)
        {
            double rot[12];
            for (int i = 0; i < 12; ++i) rot[i] = chroma[(i + tonic) % 12];
            const double r = corr (rot, m == 0 ? major : minor);
            if (r > bestR) { bestR = r; best = keyName (tonic, m == 1); }
        }
    return { best, bestR };
}

juce::String guessType (const Measurements& m, bool nameSaysLoop)
{
    // Rules from the sound's shape. Names win over these when they say a type (NameTags), and the
    // user wins over both. Tuned on the starter kit; the browser shows them in grey as guesses.
    const bool pitched = m.pitchHz > 0;
    if (nameSaysLoop || (m.soundSec > 2.5 && m.onsets >= 4)) return "loop";
    if (pitched && m.pitchHz < 100) return m.decaySec > 0.35 ? "808" : "kick";           // 808s ring on; kicks drop away
    if (pitched && m.pitchHz < 200 && m.soundSec < 1.0 && m.lowRatio > 0.8) return "perc"; // toms
    if (! pitched && m.centroidHz < 300 && m.soundSec < 1.0) return "kick";
    if (pitched && m.soundSec > 0.5 && m.flatness < 0.2) return "keys";
    if (m.centroidHz > 4500 && m.lowRatio < 0.1)
    {
        if (m.attackMs > 15) return "perc";                                              // shakers swell in
        if (m.soundSec < 0.2 && m.decaySec < 0.12) return "hat";
        return m.soundSec < 1.6 ? "open hat" : "cymbal";
    }
    if (m.lowRatio >= 0.15 && m.centroidHz > 600 && m.soundSec < 1.5) return "snare";      // a body under the noise
    if (m.soundSec > 2.0) return m.flatness > 0.2 ? "fx" : "other";
    if (m.lowRatio < 0.1 && m.centroidHz > 1500 && (m.attackMs > 15 || m.attackBursts >= 2 || m.highFlatness > 0.1)) return "clap";
    return "perc";
}
} // namespace

int noteOf (double hz)
{
    return hz > 0 ? (int) std::lround (69.0 + 12.0 * std::log2 (hz / 440.0)) : -1;
}

float distance (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size() || a.empty()) return 1.0e9f;
    float s = 0;
    for (size_t i = 0; i < a.size(); ++i) { const float d = a[i] - b[i]; s += d * d; }
    return std::sqrt (s);
}

Measurements analyse (const juce::AudioBuffer<float>& buffer, double rate, bool nameSaysLoop)
{
    Measurements m;
    if (rate <= 0 || buffer.getNumSamples() == 0 || buffer.getNumChannels() == 0) return m;
    m.lengthSec = buffer.getNumSamples() / rate;
    const int n = juce::jmin (buffer.getNumSamples(), (int) (rate * 30.0));
    std::vector<float> x ((size_t) n, 0.0f);
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        juce::FloatVectorOperations::add (x.data(), buffer.getReadPointer (c), n);
    juce::FloatVectorOperations::multiply (x.data(), 1.0f / (float) buffer.getNumChannels(), n);
    const auto range = juce::FloatVectorOperations::findMinAndMax (x.data(), n);
    const float peak = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));
    if (peak < 1.0e-5f) return m;
    juce::FloatVectorOperations::multiply (x.data(), 1.0f / peak, n);

    // ---- envelope, 5 ms frames ----
    const int hopE = juce::jmax (1, (int) std::lround (rate * 0.005));
    const int framesE = (n + hopE - 1) / hopE;
    std::vector<float> env ((size_t) framesE);
    for (int f = 0; f < framesE; ++f)
    {
        const int a = f * hopE, b = juce::jmin (n, a + hopE);
        double s = 0;
        for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
        env[(size_t) f] = (float) std::sqrt (s / juce::jmax (1, b - a));
    }
    const int pk = (int) (std::max_element (env.begin(), env.end()) - env.begin());
    const float envPeak = env[(size_t) pk];
    int onset = 0;
    while (onset < pk && env[(size_t) onset] < envPeak * 0.1f) ++onset;
    int decayEnd = pk;
    while (decayEnd < framesE && env[(size_t) decayEnd] >= envPeak * 0.1f) ++decayEnd;
    int last = framesE - 1;
    while (last > pk && env[(size_t) last] < envPeak * 0.001f) --last;
    m.attackMs = (pk - onset) * 5.0 + 2.5;
    m.decaySec = (decayEnd - pk) * 0.005;
    m.soundSec = juce::jmin (m.lengthSec, (last + 1) * 0.005);
    const int onsetSample = onset * hopE;

    // ---- bursts in the attack: above 1 kHz, 2 ms frames over 60 ms ----
    {
        std::vector<float> hp (x.begin() + juce::jmax (0, onsetSample - (int) (rate * 0.005)),
                               x.begin() + juce::jmin (n, onsetSample + (int) (rate * 0.07)));
        juce::IIRFilter h1, h2;
        h1.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 1000.0));
        h2.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 1000.0));
        if (! hp.empty()) { h1.processSamples (hp.data(), (int) hp.size()); h2.processSamples (hp.data(), (int) hp.size()); }
        const int hop2 = juce::jmax (1, (int) std::lround (rate * 0.002));
        std::vector<float> e1;
        for (size_t a = 0; a + (size_t) hop2 <= hp.size(); a += (size_t) hop2)
        {
            double s = 0;
            for (size_t i = a; i < a + (size_t) hop2; ++i) s += (double) hp[i] * hp[i];
            e1.push_back ((float) std::sqrt (s / hop2));
        }
        const float mx = e1.empty() ? 0.0f : *std::max_element (e1.begin(), e1.end());
        int bursts = 0;
        float lastPeak = 0, dip = 1.0e9f;
        for (size_t k = 1; k + 1 < e1.size(); ++k)
        {
            dip = juce::jmin (dip, e1[k]);
            if (e1[k] >= e1[k - 1] && e1[k] > e1[k + 1] && e1[k] > 0.3f * mx)
            {
                if (bursts == 0 || dip < 0.5f * juce::jmin (lastPeak, e1[k])) { ++bursts; lastPeak = e1[k]; dip = 1.0e9f; }
                else lastPeak = juce::jmax (lastPeak, e1[k]);
            }
        }
        m.attackBursts = juce::jmax (1, bursts);
    }

    // ---- spectra ----
    const int order = juce::jlimit (9, 13, (int) std::ceil (std::log2 (rate * 0.04)));
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> window ((size_t) N), work ((size_t) N * 2);
    for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (N - 1));
    std::vector<int> edges (numBands + 1);
    for (int b = 0; b <= numBands; ++b) edges[(size_t) b] = juce::jlimit (1, N / 2, (int) std::lround (bandEdge (b) * N / rate));
    const int flatLo = juce::jmax (1, (int) (200.0 * N / rate)), flatHi = juce::jmin (N / 2, (int) (16000.0 * N / rate));

    /** Power spectrum of the frame centred on `centre` into work[0..N/2]. */
    auto spectrum = [&] (int centre)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        const int start = centre - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const int s = start + i;
            if (s >= 0 && s < n) work[(size_t) i] = x[(size_t) s] * window[(size_t) i];
        }
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        for (int i = 0; i <= N / 2; ++i) work[(size_t) i] *= work[(size_t) i];
    };

    double attack[numBands] {}, body[numBands] {};
    double centroidSum = 0, flatSum = 0, weightSum = 0, lowSum = 0, hiFlatSum = 0;
    const int lowBin = juce::jmax (1, (int) (400.0 * N / rate)), hiLo = juce::jmax (1, (int) (2000.0 * N / rate));
    const int hopD = N / 8;
    const int denseEnd = juce::jmin (n, onsetSample + (int) (rate * 0.7));
    for (int c = onsetSample; c < denseEnd; c += hopD)
    {
        spectrum (c);
        const double t = (c - onsetSample) / rate;
        double total = 0, weighted = 0, logSum = 0, linSum = 0;
        for (int b = 0; b < numBands; ++b)
        {
            double e = 0;
            for (int i = edges[(size_t) b]; i < juce::jmax (edges[(size_t) b] + 1, edges[(size_t) b + 1]); ++i) e += work[(size_t) i];
            (t < 0.06 ? attack : body)[b] += e;
        }
        for (int i = 1; i <= N / 2; ++i) { total += work[(size_t) i]; weighted += work[(size_t) i] * (i * rate / N); }
        for (int i = flatLo; i < flatHi; ++i) { logSum += std::log (work[(size_t) i] + 1.0e-12); linSum += work[(size_t) i]; }
        const int count = juce::jmax (1, flatHi - flatLo);
        const double flat = linSum > 0 ? std::exp (logSum / count) / (linSum / count) : 0.0;
        double low = 0, hLog = 0, hLin = 0;
        for (int i = 1; i < lowBin; ++i) low += work[(size_t) i];
        for (int i = hiLo; i < flatHi; ++i) { hLog += std::log (work[(size_t) i] + 1.0e-12); hLin += work[(size_t) i]; }
        const int hCount = juce::jmax (1, flatHi - hiLo);
        const double hFlat = hLin > 0 ? std::exp (hLog / hCount) / (hLin / hCount) : 0.0;
        if (total > 0)
        {
            lowSum += low;
            hiFlatSum += hFlat * total;
            centroidSum += weighted;     // energy-weighted: louder frames count more
            flatSum += flat * total;
            weightSum += total;
        }
    }
    m.centroidHz = weightSum > 0 ? centroidSum / weightSum : 0;
    m.flatness = weightSum > 0 ? flatSum / weightSum : 0;
    m.lowRatio = weightSum > 0 ? lowSum / weightSum : 0;
    m.highFlatness = weightSum > 0 ? hiFlatSum / weightSum : 0;
    double bodyTotal = 0;
    for (double v : body) bodyTotal += v;
    if (bodyTotal <= 0) std::copy (std::begin (attack), std::end (attack), std::begin (body));

    // ---- onsets, chroma, BPM: frames every N/2 over up to 30 s ----
    const int hopS = N / 2;
    std::vector<float> flux;
    std::vector<float> prev ((size_t) N / 2 + 1, 0.0f);
    double chroma[12] {};
    const int chromaLo = juce::jmax (1, (int) (55.0 * N / rate)), chromaHi = juce::jmin (N / 2, (int) (4000.0 * N / rate));
    const int fluxHi = juce::jmin (N / 2, (int) (8000.0 * N / rate));
    for (int c = 0; c < n + hopS; c += hopS)
    {
        spectrum (c);
        double f = 0;
        for (int i = 1; i <= fluxHi; ++i)
        {
            const float mag = std::sqrt (work[(size_t) i]);
            f += juce::jmax (0.0f, mag - prev[(size_t) i]);
            prev[(size_t) i] = mag;
        }
        flux.push_back ((float) f);
        for (int i = chromaLo; i < chromaHi; ++i)
        {
            const int note = noteOf (i * rate / N);
            chroma[((note % 12) + 12) % 12] += work[(size_t) i];
        }
    }
    {
        const float fmax = flux.empty() ? 0.0f : *std::max_element (flux.begin(), flux.end());
        int count = 0;
        for (size_t i = 1; i + 1 < flux.size(); ++i)
        {
            float local = 0;
            int k = 0;
            for (size_t j = (i >= 8 ? i - 8 : 0); j < juce::jmin (flux.size(), i + 9); ++j) { local += flux[j]; ++k; }
            local /= (float) juce::jmax (1, k);
            if (flux[i] > flux[i - 1] && flux[i] >= flux[i + 1] && flux[i] > local * 1.5f + 0.1f * fmax) ++count;
        }
        m.onsets = juce::jmax (1, count);
    }

    // ---- pitch: low-passed and decimated to about 4 kHz, YIN on 300 ms of the body ----
    {
        const int d = juce::jmax (1, (int) (rate / 4000.0));
        const double rd = rate / d;
        juce::IIRFilter lp1, lp2;
        lp1.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 1500.0));
        lp2.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 1500.0));
        const int from = juce::jmin (n, onsetSample + (int) (rate * juce::jmin (0.1, m.soundSec * 0.3)));
        const int want = (int) (rate * 0.3);
        const int to = juce::jmin (n, from + want);
        std::vector<float> seg (x.begin() + from, x.begin() + to);
        if (! seg.empty())
        {
            lp1.processSamples (seg.data(), (int) seg.size());
            lp2.processSamples (seg.data(), (int) seg.size());
        }
        std::vector<float> dec;
        for (size_t i = 0; i < seg.size(); i += (size_t) d) dec.push_back (seg[i]);
        double clarity = 0;
        const double hz = yinPitch (dec.data(), (int) dec.size(), rd, 30.0, 1000.0, clarity);
        if (hz > 0 && clarity > 0.8) m.pitchHz = hz;
    }

    m.type = guessType (m, nameSaysLoop);

    // ---- key ----
    if (m.type == "loop" || nameSaysLoop)
    {
        auto [k, r] = keyFromChroma (chroma);
        if (r > 0.6 && m.flatness < 0.3) m.key = k;
    }
    else if (m.pitchHz > 0)
        m.key = keyName (noteOf (m.pitchHz) % 12, false);

    // ---- BPM (loops): onset rhythm, snapped to whole bars when the length agrees ----
    if (m.type == "loop" && flux.size() > 16)
    {
        const double hopSec = hopS / rate;
        std::vector<double> o (flux.begin(), flux.end());
        const double mean = std::accumulate (o.begin(), o.end(), 0.0) / (double) o.size();
        for (auto& v : o) v = juce::jmax (0.0, v - mean);
        double bestScore = 0, bestBpm = 0;
        for (double bpm = 70.0; bpm <= 180.0; bpm += 0.5)
        {
            const double lag = 60.0 / bpm / hopSec;
            const int l0 = (int) lag;
            const double frac = lag - l0;
            double s = 0;
            for (size_t i = 0; i + (size_t) l0 + 1 < o.size(); ++i)
                s += o[i] * (o[i + (size_t) l0] * (1 - frac) + o[i + (size_t) l0 + 1] * frac);
            s /= (double) o.size() - lag;
            if (s > bestScore) { bestScore = s; bestBpm = bpm; }
        }
        m.bpm = bestBpm;
        for (int bars : { 1, 2, 4, 8, 16 })
        {
            const double cand = 240.0 * bars / m.lengthSec;
            for (double mult : { 1.0, 2.0, 0.5 })
                if (bestBpm > 0 && std::abs (cand - bestBpm * mult) / cand < 0.04 && cand >= 60 && cand <= 200)
                {
                    m.bpm = std::round (cand * 100.0) / 100.0;
                    bars = 99;
                    break;
                }
            if (bars == 99) break;
        }
    }

    // ---- fingerprint ----
    auto& fp = m.fingerprint;
    fp.reserve ((size_t) fingerprintSize);
    auto addShape = [&] (const double* bands)
    {
        double s = 0;
        for (int b = 0; b < numBands; ++b) s += bands[b];
        for (int b = 0; b < numBands; ++b) fp.push_back (s > 0 ? (float) std::sqrt (bands[b] / s) : 0.0f);
    };
    addShape (attack);
    addShape (body);
    fp.push_back ((float) (std::log2 (juce::jmax (20.0, m.centroidHz) / 1000.0) / 3.0));
    fp.push_back ((float) m.flatness);
    fp.push_back ((float) (std::log10 (m.attackMs + 1.0) / 2.0 * 0.5));
    fp.push_back ((float) (std::log10 (m.decaySec + 0.01) / 2.0));
    fp.push_back ((float) (std::log10 (m.soundSec + 0.01) / 2.0 * 0.5));
    fp.push_back (m.pitchHz > 0 ? 0.3f : 0.0f);
    fp.push_back ((float) juce::jlimit (0, 4, m.attackBursts - 1) * 0.08f);
    fp.push_back ((float) std::sqrt (m.lowRatio));
    fp.push_back ((float) m.highFlatness);
    jassert ((int) fp.size() == fingerprintSize);
    m.ok = true;
    return m;
}

Measurements analyseFile (const juce::File& f, juce::AudioFormatManager& formats, bool nameSaysLoop)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr || r->sampleRate <= 0) return {};
    const auto len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30.0));
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), juce::jmax (1, len));
    b.clear();
    r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    auto m = analyse (b, r->sampleRate, nameSaysLoop);
    m.lengthSec = r->lengthInSamples / r->sampleRate;
    return m;
}
} // namespace campus::library
