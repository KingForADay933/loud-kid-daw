// LKA Campus: render in place, the render. AGPLv3.
#include "Renderer.h"
#include "SongFolder.h"

namespace campus
{
Renderer::Renderer (Job j) : job (std::move (j)) {}

Renderer::~Renderer()
{
    if (exporter != nullptr && ! finished) cancel();
}

juce::Result Renderer::begin()
{
    if (job.doc == nullptr) return juce::Result::fail ("No song to render.");
    const auto& plan = job.plan;
    if (plan.end <= plan.start) return juce::Result::fail ("There is nothing to render.");
    auto song = job.doc->getSong();

    renderDoc = std::make_unique<SongDocument> (render::makeRenderSong (song, plan));

    // The pan law the source plays with (Spec 10): constant power, -3 dB at the centre, for mono
    // sources. Known from the same snapshot the engine will build.
    {
        engine::SnapshotOptions opts;
        opts.clipProcessor = job.clipProcessor;
        const auto snap = engine::makeSnapshot (renderDoc->getSong(), job.songFolder, opts);
        if (const int i = snap.indexOf (plan.trackId); i >= 0)
            monoPanLaw = snap.tracks[(size_t) i].monoPanLaw;
    }

    SongFolder folder (job.songFolder);
    folder.getSubfolder ("Audio").createDirectory();
    target = folder.newRenderFile (plan.trackName);
    raw = target.getSiblingFile ("." + target.getFileNameWithoutExtension() + " render.wav");

    Exporter::Job ex;
    ex.doc = renderDoc.get();
    ex.songFolder = job.songFolder;
    ex.factory = job.factory;
    ex.clipProcessor = job.clipProcessor;
    ex.settings.bits = 32;
    ex.settings.dither = false;
    ex.settings.mixOnly = true;   // the render song's master is plain anyway
    ex.settings.realTime = false;
    ex.settings.tail = plan.tail ? exporting::ExportSettings::Tail::automatic : exporting::ExportSettings::Tail::off;
    ex.range = { plan.start, plan.end };
    ex.target = raw;
    ex.measure = false;
    exporter = std::make_unique<Exporter> (ex);
    if (auto r = exporter->begin(); r.failed())
    {
        exporter.reset();
        return r;
    }
    return juce::Result::ok();
}

bool Renderer::renderSome (int maxMs)
{
    if (finished || exporter == nullptr) return false;
    if (exporter->renderSome (maxMs)) return true;
    if (exporter->getResult().failed())
    {
        result = exporter->getResult();
        finished = true;
        raw.deleteFile();
        return false;
    }
    finish();
    return false;
}

void Renderer::cancel()
{
    if (exporter != nullptr && ! exporter->isFinished()) exporter->cancel();
    raw.deleteFile();
    target.getSiblingFile (target.getFileName() + ".partial").deleteFile();
    finished = true;
    if (result.wasOk()) result = juce::Result::fail ("Render cancelled.");
}

double Renderer::getProgress() const
{
    if (finished) return 1.0;
    return exporter != nullptr ? exporter->getProgress() * 0.97 : 0.0;
}

void Renderer::finish()
{
    finished = true;
    const auto& plan = job.plan;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (raw.createInputStream().release(), true));
    if (reader == nullptr)
    {
        result = juce::Result::fail ("Could not read the render back.");
        raw.deleteFile();
        return;
    }
    const auto total = reader->lengthInSamples;
    const auto rangeLength = juce::jmin (total, plan.end - plan.start);
    const auto maxLength = plan.maxEnd == std::numeric_limits<juce::int64>::max() ? total
                                                                                  : juce::jmax (rangeLength, plan.maxEnd - plan.start);
    constexpr int chunk = 65536;
    juce::AudioBuffer<float> buf (2, chunk);

    // Pass 1: is it mono, and where does the tail fall below -90 dB?
    bool mono = true;
    juce::int64 lastLoud = -1;
    for (juce::int64 pos = 0; pos < total; pos += chunk)
    {
        const int n = (int) juce::jmin<juce::int64> (chunk, total - pos);
        buf.clear();
        reader->read (&buf, 0, n, pos, true, true);
        const float* l = buf.getReadPointer (0);
        const float* r = buf.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            if (mono && std::abs (l[i] - r[i]) > 1.0e-6f) mono = false;
            if (std::abs (l[i]) > tailThreshold || std::abs (r[i]) > tailThreshold) lastLoud = pos + i;
        }
    }
    const auto length = juce::jlimit<juce::int64> (juce::jmin<juce::int64> (1, total), juce::jmin (total, maxLength),
                                                   juce::jmax (rangeLength, lastLoud + 1));
    // The mono pan law's -3 dB comes back off a mono render; a render made stereo by its inserts
    // keeps it, since the new clip plays with the stereo (balance) law.
    appliedGain = mono && monoPanLaw ? juce::MathConstants<float>::sqrt2 : 1.0f;
    const int channels = mono ? 1 : 2;

    // Pass 2: write the real file.
    const auto partial = target.getSiblingFile (target.getFileName() + ".partial");
    partial.deleteFile();
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (partial);
        if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
        {
            result = juce::Result::fail ("Could not write to " + target.getParentDirectory().getFullPathName());
            raw.deleteFile();
            return;
        }
        auto options = juce::AudioFormatWriterOptions()
                           .withSampleRate (reader->sampleRate)
                           .withNumChannels (channels)
                           .withBitsPerSample (32)
                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
        {
            result = juce::Result::fail ("Could not create the WAV file.");
            raw.deleteFile();
            return;
        }
        for (juce::int64 pos = 0; pos < length; pos += chunk)
        {
            const int n = (int) juce::jmin<juce::int64> (chunk, length - pos);
            buf.clear();
            reader->read (&buf, 0, n, pos, true, true);
            if (! juce::exactlyEqual (appliedGain, 1.0f)) buf.applyGain (0, n, appliedGain);
            const float* ch[2] { buf.getReadPointer (0), buf.getReadPointer (1) };
            if (! writer->writeFromFloatArrays (ch, channels, n))
            {
                writer.reset();
                partial.deleteFile();
                raw.deleteFile();
                result = juce::Result::fail ("Could not write the file (is the disk full?).");
                return;
            }
        }
    }
    reader.reset();
    raw.deleteFile();
    if (! partial.moveFileTo (target))
    {
        partial.deleteFile();
        result = juce::Result::fail ("Could not finish " + target.getFileName());
        return;
    }
    SongFolder folder (job.songFolder);
    rendered.file.file = folder.relativePathOf (target);
    rendered.file.hash = SongFolder::hashFile (target);
    rendered.file.channels = channels;
    rendered.file.length = length;
}
} // namespace campus
