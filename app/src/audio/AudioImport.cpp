// LKA Campus: bringing an audio file into a song's Audio/ folder. AGPLv3.
#include "AudioImport.h"
#include <map>
#include <cmath>
#include <vector>

namespace campus::audioimport
{
namespace
{
    // Resampler kernel: a Kaiser-windowed sinc, 24 zero crossings each side, cut off at 95% of the
    // lower of the two Nyquist frequencies (about 20.9 kHz for 44.1 kHz <-> 48 kHz). Stopband is
    // around -90 dB, well under what an MP3 keeps.
    constexpr int zeroCrossings = 24;
    constexpr int tableRes = 512;     // kernel table points per zero crossing
    constexpr double kaiserBeta = 8.6;
    constexpr double passband = 0.95;

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < sum * 1e-12) break;
        }
        return sum;
    }

    const std::vector<float>& kernelTable()
    {
        static const std::vector<float> table = []
        {
            std::vector<float> t ((size_t) (zeroCrossings * tableRes + 2), 0.0f);
            const double i0b = besselI0 (kaiserBeta);
            for (int i = 0; i <= zeroCrossings * tableRes; ++i)
            {
                const double u = (double) i / tableRes;
                const double sinc = i == 0 ? 1.0 : std::sin (juce::MathConstants<double>::pi * u) / (juce::MathConstants<double>::pi * u);
                const double r = u / zeroCrossings;
                const double w = besselI0 (kaiserBeta * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / i0b;
                t[(size_t) i] = (float) (sinc * w);
            }
            return t;
        }();
        return table;
    }

    /** dir/base.wav, or "base 2.wav", "base 3.wav"... if taken (same rule as SongFolder). */
    juce::File freeChild (const juce::File& dir, const juce::String& base, const juce::String& ext)
    {
        auto f = dir.getChildFile (base + ext);
        for (int n = 2; f.exists(); ++n)
            f = dir.getChildFile (base + " " + juce::String (n) + ext);
        return f;
    }

    bool sameRate (double a, double b) { return std::abs (a - b) < 0.01; }
} // namespace

const juce::StringArray& extensions()
{
    static const juce::StringArray e { ".wav", ".mp3", ".aif", ".aiff", ".flac", ".ogg" };
    return e;
}

bool canImport (const juce::String& path)
{
    return extensions().contains (juce::File (path).getFileExtension().toLowerCase());
}

juce::String chooserPattern()
{
    juce::StringArray p;
    for (auto& e : extensions()) p.add ("*" + e);
    return p.joinIntoString (";");
}

bool resample (juce::AudioFormatReader& reader, juce::AudioFormatWriter& writer, double outRate,
               const std::function<void (double)>& progress, const std::function<bool()>& stop)
{
    const double inRate = reader.sampleRate;
    const int nCh = juce::jmax (1, (int) reader.numChannels);
    const juce::int64 inLen = reader.lengthInSamples;
    if (inRate <= 0 || outRate <= 0 || inLen <= 0) return false;
    const juce::int64 outLen = (juce::int64) std::llround ((double) inLen * outRate / inRate);

    const double step = inRate / outRate;                       // input samples per output sample
    const double fc = passband * juce::jmin (1.0, outRate / inRate); // cutoff, relative to input Nyquist
    const int W = (int) std::ceil (zeroCrossings / fc);         // taps each side, in input samples
    const auto& table = kernelTable();
    const double tableMax = (double) zeroCrossings * tableRes;

    // Input history: in[c][i] is input sample (base + i). Starts with W zeros before the file.
    std::vector<std::vector<float>> in ((size_t) nCh, std::vector<float> ((size_t) W, 0.0f));
    juce::int64 base = -W;
    juce::int64 readPos = 0;
    constexpr int readChunk = 65536;
    juce::AudioBuffer<float> chunk (nCh, readChunk);

    auto ensure = [&] (juce::int64 hiExclusive)
    {
        while (base + (juce::int64) in[0].size() < hiExclusive)
        {
            if (readPos < inLen)
            {
                const int n = (int) juce::jmin ((juce::int64) readChunk, inLen - readPos);
                chunk.clear();
                if (! reader.read (&chunk, 0, n, readPos, true, true)) return false;
                for (int c = 0; c < nCh; ++c)
                    in[(size_t) c].insert (in[(size_t) c].end(), chunk.getReadPointer (c), chunk.getReadPointer (c) + n);
                readPos += n;
            }
            else
            {
                const auto need = (size_t) (hiExclusive - (base + (juce::int64) in[0].size()));
                for (auto& ch : in) ch.insert (ch.end(), need, 0.0f);
            }
        }
        return true;
    };

    constexpr int outBlock = 4096;
    juce::AudioBuffer<float> out (nCh, outBlock);
    std::vector<float> weights ((size_t) (2 * W + 2));

    for (juce::int64 j0 = 0; j0 < outLen; j0 += outBlock)
    {
        const int n = (int) juce::jmin ((juce::int64) outBlock, outLen - j0);
        for (int k = 0; k < n; ++k)
        {
            const double t = (double) (j0 + k) * step;
            const auto i0 = (juce::int64) std::floor (t);
            const juce::int64 lo = i0 - W + 1, hi = i0 + W + 1;
            if (! ensure (hi)) return false;

            double sum = 0.0;
            const int taps = (int) (hi - lo);
            for (int m = 0; m < taps; ++m)
            {
                const double u = std::abs (t - (double) (lo + m)) * fc * tableRes;
                float w = 0.0f;
                if (u < tableMax)
                {
                    const auto idx = (int) u;
                    const auto frac = (float) (u - idx);
                    w = table[(size_t) idx] + frac * (table[(size_t) idx + 1] - table[(size_t) idx]);
                }
                weights[(size_t) m] = w;
                sum += w;
            }
            const float norm = sum > 1e-9 ? (float) (1.0 / sum) : 0.0f; // unity gain at DC

            const auto offset = (size_t) (lo - base);
            for (int c = 0; c < nCh; ++c)
            {
                const float* x = in[(size_t) c].data() + offset;
                float acc = 0.0f;
                for (int m = 0; m < taps; ++m) acc += x[m] * weights[(size_t) m];
                out.setSample (c, k, acc * norm);
            }
        }
        if (! writer.writeFromAudioSampleBuffer (out, 0, n)) return false;

        // Drop history no later output needs.
        const auto nextLo = (juce::int64) std::floor ((double) (j0 + n) * step) - W + 1;
        if (nextLo - base > (juce::int64) readChunk)
        {
            const auto drop = (size_t) (nextLo - base);
            for (auto& ch : in) ch.erase (ch.begin(), ch.begin() + (std::ptrdiff_t) drop);
            base += (juce::int64) drop;
        }
        if (progress) progress ((double) (j0 + n) / (double) outLen);
        if (stop && stop()) return false;
    }
    return true;
}

juce::Result importInto (const juce::File& source, const juce::File& audioFolder, double songRate,
                         Imported& out, const std::function<void (double)>& progress,
                         const std::function<bool()>& stop)
{
    const auto name = source.getFileName();
    if (! source.existsAsFile()) return juce::Result::fail (name + " is not there any more.");
    if (! canImport (source.getFullPathName()))
        return juce::Result::fail ("Campus can't import " + name + ". It takes WAV, MP3, AIFF, FLAC and OGG files.");
    if (songRate <= 0) return juce::Result::fail ("The song has no sample rate.");

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (source));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->sampleRate <= 0)
        return juce::Result::fail ("Campus can't read " + name + ". It may be damaged, or not really the kind of file its name says.");

    if (! audioFolder.createDirectory())
        return juce::Result::fail ("Could not make the song's Audio folder.");
    auto base = juce::File::createLegalFileName (source.getFileNameWithoutExtension().trim());
    if (base.isEmpty()) base = "Imported";
    const auto dest = freeChild (audioFolder, base, ".wav");

    const auto ext = source.getFileExtension().toLowerCase();
    const bool isWav = reader->getFormatName() == juce::WavAudioFormat().getFormatName();
    const bool rateOk = sameRate (reader->sampleRate, songRate);

    out = {};
    out.file = dest;
    out.channels = (int) reader->numChannels;

    if (isWav && rateOk)
    {
        if (! source.copyFileTo (dest))
            return juce::Result::fail ("Could not copy " + name + " into the song folder.");
        out.length = reader->lengthInSamples;
        out.converted = false;
        if (progress) progress (1.0);
        return juce::Result::ok();
    }

    const bool lossy = ext == ".mp3" || ext == ".ogg";
    const bool useFloat = lossy || ! rateOk || reader->usesFloatingPointData || reader->bitsPerSample > 24;
    const int bits = useFloat ? 32 : (reader->bitsPerSample <= 16 ? 16 : 24);

    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (dest);
        if (! static_cast<juce::FileOutputStream&> (*stream).openedOk())
            return juce::Result::fail ("Could not write into the song's Audio folder.");
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                       .withSampleRate (songRate)
                                                       .withNumChannels ((int) reader->numChannels)
                                                       .withBitsPerSample (bits)
                                                       .withSampleFormat (useFloat ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                   : juce::AudioFormatWriterOptions::SampleFormat::integral));
        if (writer == nullptr)
        {
            dest.deleteFile();
            return juce::Result::fail ("Could not write a WAV for " + name + ".");
        }
        const bool ok = rateOk ? writer->writeFromAudioReader (*reader, 0, -1)
                               : resample (*reader, *writer, songRate, progress, stop);
        writer.reset();
        if (! ok && stop && stop())
        {
            dest.deleteFile();
            return juce::Result::fail ("Importing " + name + " was stopped.");
        }
        if (! ok)
        {
            dest.deleteFile();
            return juce::Result::fail ("Campus couldn't finish converting " + name + ". The disk may be full.");
        }
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> check (wav.createReaderFor (dest.createInputStream().release(), true));
    if (check == nullptr || check->lengthInSamples <= 0)
    {
        dest.deleteFile();
        return juce::Result::fail ("Campus couldn't convert " + name + ".");
    }
    out.length = check->lengthInSamples;
    out.converted = true;
    if (progress) progress (1.0);
    return juce::Result::ok();
}

double fileSampleRate (const juce::File& f)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    return r != nullptr ? r->sampleRate : 0.0;
}

PoolRateReport convertPoolToSongRate (SongDocument& doc, const SongFolder& folder,
                                      const std::function<void (double)>& progress)
{
    PoolRateReport report;
    if (doc.isReadOnly()) return report;
    const double songRate = (double) doc.getSong().getSampleRate();
    if (songRate <= 0) return report;

    struct Todo { juce::String id, relPath; juce::File file; double rate; };
    std::vector<Todo> todo;
    for (auto& a : doc.getSong().getAudioFiles())
    {
        const auto f = folder.getFolder().getChildFile (a.getFile());
        if (a.getFile().isEmpty() || ! f.existsAsFile()) continue;
        const auto rate = fileSampleRate (f);
        if (rate > 0 && ! sameRate (rate, songRate))
            todo.push_back ({ a.getId(), a.getFile(), f, rate });
    }

    SongEditor ed (doc);
    for (size_t i = 0; i < todo.size(); ++i)
    {
        const auto& t = todo[i];
        auto step = [&] (double p) { if (progress) progress (((double) i + p) / (double) todo.size()); };
        Imported imp;
        auto r = importInto (t.file, t.file.getParentDirectory(), songRate, imp, step);
        if (r.failed()) { report.failed.add (t.file.getFileName() + ": " + r.getErrorMessage()); continue; }

        // "Beat 2.wav" -> "Beat 48k.wav" (or "Beat 44.1k.wav"), so the folder says what it is.
        const auto kHz = juce::String (songRate / 1000.0, ((juce::int64) std::llround (songRate)) % 1000 == 0 ? 0 : 1);
        const auto named = freeChild (t.file.getParentDirectory(), t.file.getFileNameWithoutExtension() + " " + kHz + "k", ".wav");
        if (imp.file.moveFileTo (named)) imp.file = named;

        RecordedFile rf;
        rf.file = folder.relativePathOf (imp.file);
        rf.hash = SongFolder::hashFile (imp.file);
        rf.channels = imp.channels;
        rf.length = imp.length;
        if (! ed.relinkAudioFile (t.id, rf))
        {
            imp.file.deleteFile();
            report.failed.add (t.file.getFileName() + ": the song could not be changed.");
            continue;
        }
        report.fixed.push_back ({ t.id, t.relPath, rf.file, t.rate });
    }
    return report;
}
int collectPadSounds (SongDocument& doc, const SongFolder& folder, juce::StringArray& failed)
{
    struct Change { juce::String trackId, pad; juce::var entry; };
    std::vector<Change> changes;
    std::map<juce::String, juce::String> copied;   // library path -> "song:<path>"
    const auto audio = folder.getSubfolder ("Audio");
    const double rate = doc.getSong().getSampleRate();

    for (auto& t : doc.getSong().getTracks())
    {
        auto* pads = t.getInstrument().getExtra().getProperty ("pads", {}).getDynamicObject();
        if (pads == nullptr) continue;
        for (auto& p : pads->getProperties())
        {
            const auto file = p.value.getProperty ("file", {}).toString();
            if (file.isEmpty() || file.startsWith ("song:") || file.startsWith ("starter:") || ! juce::File::isAbsolutePath (file))
                continue;
            const juce::File src (file);
            if (! src.existsAsFile()) continue;   // missing: it stays named, as any missing file
            auto it = copied.find (file);
            if (it == copied.end())
            {
                Imported im;
                if (auto r = importInto (src, audio, rate, im); r.failed())
                {
                    failed.add (src.getFileName() + ": " + r.getErrorMessage());
                    continue;
                }
                it = copied.emplace (file, "song:" + folder.relativePathOf (im.file)).first;
            }
            auto entry = p.value.clone();
            if (auto* o = entry.getDynamicObject())
            {
                o->setProperty ("file", it->second);
                if (o->getProperty ("source").toString().isEmpty()) o->setProperty ("source", file);
            }
            changes.push_back ({ t.getId(), p.name.toString(), entry });
        }
    }
    if (changes.empty()) return 0;
    ScopedCommand cmd (doc, "Copy library sounds into the song");
    SongEditor ed (doc);
    for (auto& c : changes) ed.setInstrumentPad (c.trackId, c.pad, c.entry);
    return (int) changes.size();
}

// ---- BackgroundImport -------------------------------------------------------------------------

BackgroundImport::BackgroundImport (juce::StringArray f, juce::File folder, double rate)
    : juce::Thread ("Campus import"), files (std::move (f)), audioFolder (std::move (folder)), songRate (rate)
{
}

BackgroundImport::~BackgroundImport()
{
    // The resampler checks between blocks, so this is quick; a plain copy just finishes.
    stopThread (10000);
}

juce::String BackgroundImport::currentName() const
{
    const juce::ScopedLock sl (nameLock);
    return name;
}

std::vector<BackgroundImport::Item> BackgroundImport::takeResults()
{
    if (! isDone()) return {};
    return std::move (results);
}

void BackgroundImport::run()
{
    const int n = files.size();
    for (int i = 0; i < n && ! threadShouldExit(); ++i)
    {
        Item item;
        item.source = juce::File (files[i]);
        {
            const juce::ScopedLock sl (nameLock);
            name = item.source.getFileName();
        }
        item.result = importInto (item.source, audioFolder, songRate, item.imported,
                                  [this, i, n] (double p) { progress.store (((double) i + juce::jlimit (0.0, 1.0, p)) / (double) n); },
                                  [this] { return threadShouldExit(); });
        progress.store ((double) (i + 1) / (double) n);
        results.push_back (std::move (item));
    }
    done.store (true, std::memory_order_release);
}

} // namespace campus::audioimport
