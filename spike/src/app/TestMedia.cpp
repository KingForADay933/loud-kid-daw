// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "TestMedia.h"
#include "WavFile.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace campus
{
juce::File TestMedia::folderFor (double sampleRate) const
{
    return root.getChildFile ("clips").getChildFile (juce::String ((int) sampleRate));
}

juce::Array<juce::File> TestMedia::clipsFor (double sampleRate) const
{
    juce::Array<juce::File> files;
    const auto folder = folderFor (sampleRate);
    for (int i = 0; i < numClips; ++i)
    {
        auto f = folder.getChildFile ("clip" + juce::String (i + 1).paddedLeft ('0', 2) + ".wav");
        const auto expectedBytes = (juce::int64) (clipSeconds * sampleRate) * 6;
        if (! f.existsAsFile() || f.getSize() < expectedBytes)
            return {};
        files.add (f);
    }
    return files;
}

void TestMedia::generate (double sampleRate)
{
    if (isThreadRunning()) return;
    rate = sampleRate;
    prog.store (0.0f);
    startThread();
}

void TestMedia::run()
{
    const auto folder = folderFor (rate);
    folder.createDirectory();
    const auto frames = (int64_t) (clipSeconds * rate);
    const double bpm = 92.0;
    const double beat = 60.0 / bpm;
    juce::Random rng (933);
    juce::AudioBuffer<float> buf (2, 4096);

    for (int k = 0; k < numClips && ! threadShouldExit(); ++k)
    {
        // Each clip: a different voice of a loop at 92 BPM. Tones, a pulse envelope and some
        // filtered noise, so the EQ and compressors have real work to do.
        const double rootHz = 55.0 * std::pow (2.0, (k % 12) / 12.0);
        const double partials[] = { 1.0, 2.0, 3.0, 5.0 };
        const double pulseEvery = beat / (1 + (k % 4));
        float lp[2] = { 0, 0 };
        auto file = folder.getChildFile ("clip" + juce::String (k + 1).paddedLeft ('0', 2) + ".wav");
        auto temp = file.getSiblingFile (file.getFileName() + ".part");
        WavFileWriter w;
        if (! w.open (temp, rate, 2, WavFileWriter::Format::pcm24))
            return;

        for (int64_t done = 0; done < frames && ! threadShouldExit();)
        {
            const int n = (int) juce::jmin<int64_t> (buf.getNumSamples(), frames - done);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) (done + i) / rate;
                const double phaseInPulse = std::fmod (t, pulseEvery) / pulseEvery;
                const double env = std::exp (-6.0 * phaseInPulse);
                double tone = 0;
                for (auto p : partials)
                    tone += std::sin (juce::MathConstants<double>::twoPi * rootHz * p * t) / p;
                for (int c = 0; c < 2; ++c)
                {
                    const float noise = rng.nextFloat() * 2.0f - 1.0f;
                    lp[c] += 0.15f * (noise - lp[c]);
                    const double v = 0.18 * env * tone + 0.05 * env * (noise - lp[c]) * (k % 3 == 0 ? 1.0 : 0.3);
                    buf.setSample (c, i, (float) v);
                }
            }
            w.write (buf.getArrayOfReadPointers(), n);
            done += n;
            prog.store (((float) k + (float) done / (float) frames) / (float) numClips);
        }
        w.close();
        if (! threadShouldExit())
            temp.moveFileTo (file);
        else
            temp.deleteFile();
    }
    prog.store (1.0f);
}
}
