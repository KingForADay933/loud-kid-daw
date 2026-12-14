// LKA Campus: WAV export render. AGPLv3.
#include "Exporter.h"
#include <LoudKidCore/dsp/LoudnessMeter.h>

namespace campus
{
using namespace exporting;

Exporter::Exporter (Job j) : job (std::move (j)), engine (job.factory) {}

Exporter::~Exporter()
{
    if (started && ! finished) cancel();
    engine.detach();
}

juce::Result Exporter::begin()
{
    if (job.doc == nullptr) return juce::Result::fail ("No song to export.");
    if (job.range.isEmpty())
        return juce::Result::fail (job.settings.range == ExportSettings::Range::song ? "The song is empty, so there is nothing to export."
                                   : job.settings.range == ExportSettings::Range::loop ? "There is no loop range to export."
                                                                                       : "There is no selection to export.");
    const auto sr = job.doc->getSong().getSampleRate();
    rate = sr > 0 ? (double) sr : 48000.0;

    // 1. The export copy of the graph (Spec 12 step 1, 2, 6).
    engine.setRenderMode (! job.settings.realTime, ! job.settings.mixOnly);
    engine.prepare (rate, renderBlock, 0, 2);
    engine.core().setDeviceRunning (true);
    engine.core().setMetronome (false);
    if (job.clipProcessor) engine.setClipProcessorSource (job.clipProcessor);
    engine.attach (*job.doc, job.songFolder);
    engine.rebuildNow();   // the graph's latency is known once the first block swaps it in

    // A new graph fades each track in over 5 ms (Spec 3, "No clicks on swap"). Every track is new
    // here, so a few stopped blocks first, or bar 1 would start with a fade the user never heard.
    {
        juce::AudioBuffer<float> warm (2, renderBlock);
        for (int i = 0; i < 4; ++i)
        {
            engine.core().process (nullptr, 0, warm.getArrayOfWritePointers(), 2, renderBlock);
            engine.service();
        }
    }

    // 2. Pre-roll for state: up to 2 seconds before the range, as much as the song has.
    preroll = std::min<juce::int64> (job.range.start, (juce::int64) std::llround (prerollSeconds * rate));
    rangeLength = job.range.end - job.range.start;
    engine.locate (job.range.start - preroll);
    engine.play();

    tail = std::make_unique<TailDetector> (rate, job.settings.tail, job.settings.tailSeconds);
    if (job.settings.dither && job.settings.bits < 32)
        dither = std::make_unique<Ditherer> (job.settings.bits);

    // 4. Written to a partial file next to the target, renamed when done.
    job.target.getParentDirectory().createDirectory();
    partial = job.target.getSiblingFile (job.target.getFileName() + ".partial");
    partial.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (partial);
    if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
        return juce::Result::fail ("Could not write to " + job.target.getParentDirectory().getFullPathName());
    juce::WavAudioFormat wav;
    auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (job.settings.bits);
    if (job.settings.bits == 32)
        options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    writer = wav.createWriterFor (stream, options);
    if (writer == nullptr)
        return juce::Result::fail ("Could not create the WAV file.");

    io.setSize (2, renderBlock);
    started = true;
    startedAt = juce::Time::getMillisecondCounter();
    return juce::Result::ok();
}

bool Exporter::renderSome (int maxMs)
{
    if (! started || finished) return false;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    if (job.settings.realTime)
        realTimeBudget += maxMs * 0.001 * rate;   // Real time: no faster than the song plays

    while (juce::Time::getMillisecondCounterHiRes() - t0 < maxMs)
    {
        if (job.settings.realTime && realTimeBudget < renderBlock) break;
        io.clear();
        engine.diskReader().serviceAllNow();
        const bool wasPlaying = engine.core().isPlaying();
        engine.core().process (nullptr, 0, io.getArrayOfWritePointers(), 2, renderBlock);
        engine.service();
        if (job.settings.realTime) realTimeBudget -= renderBlock;
        latency = juce::jmax (0, engine.getMixLatency());
        const juce::int64 skip = preroll + latency;
        if (! wasPlaying && ! engine.core().isPlaying())
            continue;   // still waiting for the disk to fill before the transport starts

        // 3. Skip the pre-roll and the graph's latency; keep the range, then the tail.
        int from = 0, n = renderBlock;
        if (framesIn < skip)
        {
            from = (int) std::min<juce::int64> (renderBlock, skip - framesIn);
            n -= from;
        }
        framesIn += renderBlock;
        if (n <= 0) continue;

        float* ch[2] { io.getWritePointer (0, from), io.getWritePointer (1, from) };
        int keep = n;
        if (framesWritten < rangeLength)
        {
            keep = (int) std::min<juce::int64> (n, rangeLength - framesWritten);
            if (keep < n)
            {
                // The rest of this block is the start of the tail.
                float* rest[2] { ch[0] + keep, ch[1] + keep };
                keep += tail->feed (rest, 2, n - keep);
            }
        }
        else
        {
            keep = tail->feed (ch, 2, n);
        }
        if (dither != nullptr) dither->apply (ch, 2, keep);
        if (keep > 0 && ! writer->writeFromFloatArrays (ch, 2, keep))
        {
            result = juce::Result::fail ("Could not write the file (is the disk full?).");
            cancel();
            return false;
        }
        framesWritten += keep;
        if (framesWritten >= rangeLength && tail->finished())
        {
            finish();
            return false;
        }
    }
    return true;
}

void Exporter::cancel()
{
    engine.stop();
    engine.core().setDeviceRunning (false);
    engine.detach();
    writer.reset();
    partial.deleteFile();
    finished = true;
    if (result.wasOk()) result = juce::Result::fail ("Export cancelled.");
}

void Exporter::finish()
{
    engine.stop();
    engine.core().setDeviceRunning (false);
    engine.detach();
    writer.reset();
    job.target.deleteFile();
    if (! partial.moveFileTo (job.target))
    {
        result = juce::Result::fail ("Could not rename the finished file to " + job.target.getFileName());
        partial.deleteFile();
        finished = true;
        return;
    }
    finished = true;
    if (job.measure) measure();
}

void Exporter::measure()
{
    report = {};
    report.fileName = job.target.isAChildOf (job.songFolder) ? job.target.getRelativePathFrom (job.songFolder).replaceCharacter ('\\', '/')
                                                             : job.target.getFullPathName();
    report.bits = job.settings.bits;
    report.sampleRate = rate;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (job.target.createInputStream().release(), true));
    if (reader == nullptr) return;
    report.seconds = (double) reader->lengthInSamples / reader->sampleRate;

    // Spec 12: measured from the file itself. Fed in 100 ms hops, so each hop gives one short-term
    // reading for the loudness range.
    lkc::LoudnessMeter meter;
    meter.prepare (reader->sampleRate, 2);
    const int hop = juce::jmax (1, (int) std::llround (reader->sampleRate / 10.0));
    juce::AudioBuffer<float> buf (2, hop);
    std::vector<float> shortTerm;
    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += hop)
    {
        const int n = (int) std::min<juce::int64> (hop, reader->lengthInSamples - pos);
        buf.clear();
        reader->read (&buf, 0, n, pos, true, true);
        meter.process (juce::dsp::AudioBlock<const float> (buf).getSubBlock (0, (size_t) n));
        if (pos >= (juce::int64) reader->sampleRate * 3 - hop)   // a full 3-second window
            shortTerm.push_back (meter.getShortTerm());
    }
    report.integratedLufs = meter.getIntegrated();
    report.truePeakDb = meter.getTruePeak();
    report.rangeLu = loudnessRange (shortTerm);
}

double Exporter::getProgress() const
{
    if (finished) return 1.0;
    const double maxTail = job.settings.tail == ExportSettings::Tail::off ? 0.0
                         : (job.settings.tail == ExportSettings::Tail::fixed ? job.settings.tailSeconds : autoTailMaxSeconds) * rate;
    const double total = (double) (preroll + latency + rangeLength) + maxTail;
    return total <= 0 ? 0.0 : juce::jlimit (0.0, 1.0, (double) framesIn / total);
}

double Exporter::getSecondsLeft() const
{
    const double p = getProgress();
    if (p <= 0.01) return -1.0;
    const double elapsed = (juce::Time::getMillisecondCounter() - startedAt) * 0.001;
    return elapsed * (1.0 - p) / p;
}
} // namespace campus
