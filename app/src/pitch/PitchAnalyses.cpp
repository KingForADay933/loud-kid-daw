// LKA Campus: background pitch analysis (Spec 14). AGPLv3.
#include "PitchAnalyses.h"

namespace campus::pitch
{
namespace
{
constexpr juce::uint32 fileMagic = 0x31415043; // "CPA1"

template <typename T>
void writeVec (juce::OutputStream& out, const std::vector<T>& v)
{
    out.writeInt64 ((juce::int64) v.size());
    if (! v.empty()) out.write (v.data(), v.size() * sizeof (T));
}

template <typename T>
bool readVec (juce::InputStream& in, std::vector<T>& v, juce::int64 maxCount)
{
    const auto n = in.readInt64();
    if (n < 0 || n > maxCount) return false;
    v.resize ((size_t) n);
    if (n == 0) return true;
    const auto bytes = (size_t) n * sizeof (T);
    return in.read (v.data(), bytes) == (int) bytes;
}

juce::String safeHash (const juce::String& hash, const juce::File& audio)
{
    if (hash.isNotEmpty()) return hash.retainCharacters ("0123456789abcdefABCDEF").toLowerCase();
    // No pool hash (should not happen): the path, size and time stand in for it.
    return juce::String::toHexString (audio.getFullPathName().hashCode64() ^ audio.getSize()
                                      ^ audio.getLastModificationTime().toMilliseconds());
}
} // namespace

juce::Result writeAnalysis (const ClipAnalysis& a, const juce::File& file)
{
    file.getParentDirectory().createDirectory();
    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk()) return juce::Result::fail ("Can't write " + file.getFullPathName());
        const auto& c = a.curve;
        out.writeInt ((int) fileMagic);
        out.writeInt (tuner::PitchAnalysis::kVersion);
        out.writeInt ((int) a.range);
        out.writeDouble (c.sampleRate);
        out.writeInt64 (c.length);
        out.writeFloat (c.minHz);
        out.writeFloat (c.maxHz);
        out.writeInt64 (c.frameStart);
        out.writeInt (c.hop);
        writeVec (out, c.f0Hz);
        writeVec (out, c.rawF0Hz);
        writeVec (out, c.confidence);
        writeVec (out, c.marks);
        writeVec (out, c.bursts);
        out.flush();
        if (out.getStatus().failed()) return out.getStatus();
    }
    return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok() : juce::Result::fail ("Can't replace " + file.getFullPathName());
}

std::shared_ptr<ClipAnalysis> readAnalysis (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) return nullptr;
    if ((juce::uint32) in.readInt() != fileMagic || in.readInt() != tuner::PitchAnalysis::kVersion)
        return nullptr; // another analysis version: rebuilt (the edits are by sample, so they stay)
    auto a = std::make_shared<ClipAnalysis>();
    a->range = (VoiceRange) juce::jlimit (0, 2, in.readInt());
    auto& c = a->curve;
    c.sampleRate = in.readDouble();
    c.length = in.readInt64();
    c.minHz = in.readFloat();
    c.maxHz = in.readFloat();
    c.frameStart = in.readInt64();
    c.hop = in.readInt();
    const juce::int64 cap = 1LL << 30;
    if (c.hop <= 0 || c.sampleRate <= 0.0 || ! readVec (in, c.f0Hz, cap) || ! readVec (in, c.rawF0Hz, cap)
        || ! readVec (in, c.confidence, cap) || ! readVec (in, c.marks, cap) || ! readVec (in, c.bursts, cap))
        return nullptr;
    a->notes = tuner::segmentNotes (c);
    return a;
}

bool readMono (const juce::File& file, std::vector<float>& out, double& sampleRate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
    if (r == nullptr || r->lengthInSamples <= 0 || r->lengthInSamples > (1LL << 31)) return false;
    sampleRate = r->sampleRate;
    const int ch = (int) juce::jmax (1u, r->numChannels);
    out.assign ((size_t) r->lengthInSamples, 0.0f);
    juce::AudioBuffer<float> buf (ch, 65536);
    for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += buf.getNumSamples())
    {
        const int n = (int) juce::jmin<juce::int64> (buf.getNumSamples(), r->lengthInSamples - pos);
        r->read (&buf, 0, n, pos, true, true);
        for (int c = 0; c < ch; ++c)
        {
            const float* s = buf.getReadPointer (c);
            for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] += s[i] / (float) ch;
        }
    }
    return true;
}

std::shared_ptr<ClipAnalysis> analyseFile (const juce::File& audio, const juce::String& hash, VoiceRange range,
                                           const std::function<bool (double)>& progress)
{
    std::vector<float> x;
    double rate = 0.0;
    if (! readMono (audio, x, rate)) return nullptr;
    auto a = std::make_shared<ClipAnalysis>();
    a->hash = hash;
    a->range = range;
    if (! tuner::analyzeBuffer (x.data(), (std::int64_t) x.size(), rate, yinFor (range), a->curve, progress))
        return nullptr;
    a->notes = tuner::segmentNotes (a->curve);
    return a;
}

//==============================================================================
PitchAnalyses::PitchAnalyses() : juce::Thread ("Campus pitch analysis")
{
    startThread (juce::Thread::Priority::low);
}

PitchAnalyses::~PitchAnalyses()
{
    cancelRunning = true;
    signalThreadShouldExit();
    wake.signal();
    stopThread (5000);
    cancelPendingUpdate();
}

void PitchAnalyses::setSongFolder (const juce::File& f)
{
    const juce::ScopedLock sl (lock);
    if (f == songFolder) return;
    songFolder = f;
    ready.clear();
    failed.clear();
    queue.clear();
    if (running.isNotEmpty()) cancelRunning = true;
}

juce::File PitchAnalyses::cacheFileFor (const juce::String& hash, VoiceRange r) const
{
    if (songFolder == juce::File()) return {};
    return songFolder.getChildFile ("Cache").getChildFile ("pitch").getChildFile (keyOf (hash, r) + ".pitch");
}

std::shared_ptr<const ClipAnalysis> PitchAnalyses::get (const juce::File& audio, const juce::String& rawHash, VoiceRange r,
                                                        bool request, bool urgent)
{
    const auto hash = safeHash (rawHash, audio);
    const auto key = keyOf (hash, r);
    {
        const juce::ScopedLock sl (lock);
        if (auto it = ready.find (key); it != ready.end()) return it->second;
        if (! request || failed.count (key) != 0) return nullptr;
        if (running == key) return nullptr;
        for (auto it = queue.begin(); it != queue.end(); ++it)
            if (keyOf (it->hash, it->range) == key)
            {
                if (urgent && it != queue.begin()) { auto job = *it; queue.erase (it); queue.push_front (job); }
                return nullptr;
            }
        if (urgent) queue.push_front ({ audio, hash, r });
        else queue.push_back ({ audio, hash, r });
    }
    wake.signal();
    return nullptr;
}

double PitchAnalyses::progress (const juce::String& rawHash, VoiceRange r) const
{
    const auto key = keyOf (safeHash (rawHash, {}), r);
    const juce::ScopedLock sl (lock);
    if (ready.count (key) != 0) return 1.0;
    if (running == key) return runningProgress.load();
    for (auto& j : queue)
        if (keyOf (j.hash, j.range) == key) return 0.0;
    return -1.0;
}

void PitchAnalyses::queueVocalTakes (const Song& song, const juce::File& folder)
{
    for (auto& t : song.getTracks())
    {
        if (t.getType() != TrackType::vocal) continue;
        for (auto& take : t.getTakes())
            for (auto& clip : take.getClips())
            {
                auto af = song.findAudioFile (clip.getSource());
                if (! af.isValid() || af.isMissing()) continue;
                const auto range = clip.hasPitch() ? PitchEdits::fromVar (clip.getPitch()).range : VoiceRange::mid;
                get (folder.getChildFile (af.getFile()), af.getHash(), range, true, false);
            }
    }
}

bool PitchAnalyses::waitUntilIdle (int timeoutMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < until)
    {
        {
            const juce::ScopedLock sl (lock);
            if (queue.empty() && running.isEmpty()) return true;
        }
        juce::Thread::sleep (5);
    }
    return false;
}

void PitchAnalyses::run()
{
    while (! threadShouldExit())
    {
        Job job;
        juce::File cacheFile;
        {
            const juce::ScopedLock sl (lock);
            if (! queue.empty())
            {
                job = queue.front();
                queue.pop_front();
                running = keyOf (job.hash, job.range);
                runningProgress = 0.0;
                cancelRunning = false;
                cacheFile = cacheFileFor (job.hash, job.range);
            }
        }
        if (running.isEmpty())
        {
            wake.wait (500);
            continue;
        }

        std::shared_ptr<ClipAnalysis> result;
        if (cacheFile.existsAsFile())
            result = readAnalysis (cacheFile);
        if (result != nullptr)
            result->hash = job.hash;
        else
        {
            result = analyseFile (job.audio, job.hash, job.range, [this] (double p)
            {
                runningProgress = p;
                return ! cancelRunning.load() && ! threadShouldExit();
            });
            if (result != nullptr && cacheFile != juce::File())
                writeAnalysis (*result, cacheFile);
        }

        {
            const juce::ScopedLock sl (lock);
            if (result != nullptr && ! cancelRunning.load())
                ready[running] = std::move (result);
            else if (result == nullptr && ! cancelRunning.load() && ! threadShouldExit())
                failed.insert (running);
            running.clear();
        }
        triggerAsyncUpdate();
    }
}

void PitchAnalyses::handleAsyncUpdate()
{
    if (onAnalysed) onAnalysed();
}
} // namespace campus::pitch
