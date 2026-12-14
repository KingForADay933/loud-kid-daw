// LKA Campus engine: the recording path. AGPLv3.
#include "Recorder.h"
#include <juce_cryptography/juce_cryptography.h>

namespace campus::engine
{
Recorder::~Recorder()
{
    stopThread (4000);
    closeAll();
}

void Recorder::closeAll()
{
    for (auto& w : writers)
        if (w != nullptr) { w->close(); w.reset(); }
}

void Recorder::prepare (double sampleRate, int numInputs)
{
    if (open.load())
    {
        // Device restart or loss during a pass: end it and keep what was written (Spec 4).
        audioEnded.store (true);
        serviceWriter();
    }
    const juce::ScopedLock sl (writerLock);
    rate = sampleRate;
    inputs = juce::jlimit (0, maxInputChannels, numInputs);
    const int tenSeconds = (int) (sampleRate * 10.0);
    for (int i = 0; i < maxInputChannels; ++i)
        history[(size_t) i].assign (i < inputs ? (size_t) tenSeconds : 0, 0.0f);
    for (auto& r : rings)
        r.allocate (2, tenSeconds);
    historyWrite = historyFilled = 0;
    historyFilledAtomic.store (0);
    drain.setSize (2, (int) (sampleRate * 0.5));
    writing = false;
}

juce::Result Recorder::openPass (std::vector<PassTrack> tracks, const juce::String& passId, int passNumber,
                                 juce::int64 shift, bool loopRecord)
{
    if (open.load())
        return juce::Result::fail ("A recording pass is still running or finalising");
    if (tracks.empty())
        return juce::Result::fail ("No armed track has an input");
    if ((int) tracks.size() > maxPassTracks)
        return juce::Result::fail ("Campus records up to " + juce::String (maxPassTracks) + " tracks at once");

    const juce::ScopedLock sl (writerLock);
    closeAll();
    pending = {};
    pending.passId = passId;
    pending.passNumber = passNumber;
    pending.shift = shift;
    pending.loopRecord = loopRecord;
    for (size_t i = 0; i < tracks.size(); ++i)
    {
        auto& t = tracks[i];
        t.numChannels = juce::jlimit (1, 2, t.numChannels);
        auto w = std::make_unique<WavFileWriter>();
        if (! w->open (t.file, rate, t.numChannels, WavFileWriter::Format::float32))
        {
            closeAll();
            return juce::Result::fail ("Cannot create " + t.file.getFullPathName());
        }
        writers[i] = std::move (w);
        rings[i].reset();
        dropped[i].store (0);
        droppedSeen[i] = 0;
        trackFirst[i] = t.inputFirst;
        trackChannels[i] = t.numChannels;
    }
    PassMark m;
    while (marks.pop (m)) {}
    passTracks = std::move (tracks);
    pending.tracks = passTracks;
    numTracks.store ((int) passTracks.size());
    finished.reset();
    ringFillMax.store (0.0f);
    writtenFrames.store (0);
    audioEnded.store (false);
    discardRequested.store (false);
    failed.store (false);
    lastHeaderUpdate = juce::Time::getMillisecondCounter();
    open.store (true);
    return juce::Result::ok();
}

std::optional<PassResult> Recorder::takeFinished()
{
    const juce::ScopedLock sl (writerLock);
    auto r = std::move (finished);
    finished.reset();
    return r;
}

//==============================================================================
void Recorder::capture (const float* const* in, int numIn, int n) noexcept
{
    if (inputs == 0 || history[0].empty()) return;
    const int cap = (int) history[0].size();
    for (int i = 0; i < inputs; ++i)
    {
        auto& h = history[(size_t) i];
        const float* src = i < numIn ? in[i] : nullptr;
        int w = historyWrite, left = n, offset = 0;
        while (left > 0)
        {
            const int run = juce::jmin (left, cap - w);
            if (src != nullptr) std::memcpy (h.data() + w, src + offset, sizeof (float) * (size_t) run);
            else                std::memset (h.data() + w, 0, sizeof (float) * (size_t) run);
            w = (w + run) % cap;
            offset += run;
            left -= run;
        }
    }
    historyWrite = (historyWrite + n) % cap;
    historyFilled = juce::jmin (cap, historyFilled + n);
    historyFilledAtomic.store (historyFilled, std::memory_order_relaxed);
}

void Recorder::beginAudio (juce::int64 timelinePos, int preroll) noexcept
{
    if (writing || ! open.load (std::memory_order_acquire)) return;
    const int tracks = numTracks.load();
    preroll = juce::jlimit (0, historyFilled, preroll);
    const int cap = history[0].empty() ? 0 : (int) history[0].size();

    // The handle before the press comes out of the capture history first (Spec 4, step 3).
    if (preroll > 0 && cap > 0)
        for (int t = 0; t < tracks; ++t)
        {
            int start = (historyWrite - preroll + cap) % cap, left = preroll;
            while (left > 0)
            {
                const int run = juce::jmin (left, cap - start);
                const float* src[2] {};
                for (int c = 0; c < trackChannels[(size_t) t]; ++c)
                {
                    const int ch = trackFirst[(size_t) t] + c;
                    src[c] = ch >= 0 && ch < inputs ? history[(size_t) ch].data() + start : nullptr;
                }
                if (rings[(size_t) t].write (src, trackChannels[(size_t) t], run) < run)
                    dropped[(size_t) t].fetch_add (run);
                start = (start + run) % cap;
                left -= run;
            }
        }
    startTimeline.store (timelinePos - preroll);
    frames = preroll;
    writing = true;
}

void Recorder::write (const float* const* in, int numIn, int n) noexcept
{
    if (! writing) return;
    const int tracks = numTracks.load (std::memory_order_relaxed);
    for (int t = 0; t < tracks; ++t)
    {
        const float* src[2] {};
        for (int c = 0; c < trackChannels[(size_t) t]; ++c)
        {
            const int ch = trackFirst[(size_t) t] + c;
            src[c] = ch >= 0 && ch < numIn ? in[ch] : nullptr; // nullptr records silence
        }
        auto& ring = rings[(size_t) t];
        const int written = ring.write (src, trackChannels[(size_t) t], n);
        if (written < n)
            dropped[(size_t) t].fetch_add (n - written);
        const float fill = 1.0f - (float) ring.freeSpace() / (float) ring.capacityFrames();
        if (fill > ringFillMax.load (std::memory_order_relaxed))
            ringFillMax.store (fill, std::memory_order_relaxed);
    }
    frames += n;
}

void Recorder::mark (PassMark::Kind kind, juce::int64 timelinePos) noexcept
{
    if (! writing) return;
    marks.push ({ kind, frames, timelinePos });
}

void Recorder::endAudio (bool discard) noexcept
{
    if (! writing) return;
    writing = false;
    discardRequested.store (discard);
    audioEnded.store (true, std::memory_order_release);
}

//==============================================================================
void Recorder::run()
{
    while (! threadShouldExit())
    {
        serviceWriter();
        if (captureBuffer != nullptr) captureBuffer->service();
        wait (20);
    }
}

void Recorder::serviceWriter()
{
    const juce::ScopedLock sl (writerLock);
    if (! open.load()) return;

    const bool ending = audioEnded.load (std::memory_order_acquire); // read before draining
    PassMark m;
    while (marks.pop (m))
        pending.marks.push_back (m);

    for (size_t t = 0; t < passTracks.size(); ++t)
    {
        auto& w = writers[t];
        if (w == nullptr) continue;
        const auto d = dropped[t].load();
        if (d > droppedSeen[t])
        {
            const auto gap = d - droppedSeen[t];
            w->writeSilence ((int) gap); // keeps the take in time; the gap is reported (Spec 4)
            pending.gapFrames += gap;
            ++pending.gapCount;
            droppedSeen[t] = d;
        }
        float* dst[2] { drain.getWritePointer (0), drain.getWritePointer (1) };
        for (;;)
        {
            const int got = rings[t].read (dst, w->numChannels(), drain.getNumSamples());
            if (got <= 0) break;
            const float* src[2] { dst[0], dst[1] };
            if (! w->write (src, got))
                failed.store (true); // disk full or gone: the engine stops the pass (Spec 4)
        }
    }
    if (! passTracks.empty() && writers[0] != nullptr)
        writtenFrames.store ((juce::int64) writers[0]->framesWritten());

    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastHeaderUpdate >= headerIntervalMs)
    {
        for (auto& w : writers)
            if (w != nullptr && ! w->updateHeader())
                failed.store (true);
        lastHeaderUpdate = now;
    }

    if (ending)
        finalise();
}

void Recorder::finalise()
{
    pending.frames = 0;
    for (size_t t = 0; t < passTracks.size(); ++t)
    {
        auto& w = writers[t];
        if (w == nullptr) continue;
        pending.frames = juce::jmax (pending.frames, (juce::int64) w->framesWritten());
        if (! w->close()) pending.writeFailed = true;
        w.reset();
    }
    pending.writeFailed = pending.writeFailed || failed.load();
    pending.startTimeline = startTimeline.load();
    pending.discarded = discardRequested.load();
    pending.maxRingFill = ringFillMax.load();

    bool anyPunch = false;
    for (auto& mk : pending.marks)
        anyPunch = anyPunch || mk.kind == PassMark::Kind::punchIn;

    if (! anyPunch && ! pending.discarded)
    {
        // Played with a track armed but never punched in: nothing to keep (Spec 4).
        for (auto& t : passTracks)
            t.file.deleteFile();
        pending.deleted = true;
    }
    else
    {
        for (auto& t : passTracks) // hashed here so the message thread never waits on a big file
        {
            juce::FileInputStream in (t.file);
            pending.hashes.add (in.openedOk() ? juce::SHA256 (in).toHexString() : juce::String());
        }
    }
    finished = std::move (pending);
    pending = {};
    passTracks.clear();
    numTracks.store (0);
    open.store (false);
}
} // namespace campus::engine
