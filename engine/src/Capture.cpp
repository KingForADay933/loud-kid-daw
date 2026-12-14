// LKA Campus engine: the capture buffer (Spec 19). AGPLv3.
#include "Capture.h"
#include "WavFile.h"

namespace campus::engine
{
CaptureBuffer::~CaptureBuffer()
{
    const juce::ScopedLock sl (lock);
    closeFiles();
    if (folder != juce::File())
        for (int c = 0; c < maxChannels; ++c)
            fileFor (c).deleteFile();
}

void CaptureBuffer::closeFiles()
{
    for (auto& f : files)
        f.reset();
}

void CaptureBuffer::forgetAll()
{
    closeFiles();
    keptFrom.fill (-1);
    segmentList.clear();
}

void CaptureBuffer::prepare (double sampleRate, int numInputs)
{
    const juce::ScopedLock sl (lock);
    rate = sampleRate;
    inputs = juce::jlimit (0, maxChannels, numInputs);
    // 8 s of slack: the writer drains every 20 ms, and an extract holds it up for a moment.
    ring.allocate (juce::jmax (1, inputs), (int) (sampleRate * 8.0));
    drain.setSize (juce::jmax (1, inputs), (int) (sampleRate * 0.5));
    Segment s;
    while (segmentQueue.pop (s)) {}
    audioFrame = 0;
    nextTimeline = -1;
    lastPlaying = anySegment = false;
    dropped.store (0);
    droppedSeen = 0;
    diskEnd.store (0);
    forgetAll();
    if (folder != juce::File())
        for (int c = 0; c < maxChannels; ++c)
            fileFor (c).deleteFile();
}

void CaptureBuffer::setStorage (const juce::File& newFolder, double minutes)
{
    const auto cap = newFolder != juce::File() && minutes > 0 ? (juce::int64) std::llround (minutes * 60.0 * rate) : 0;
    const juce::ScopedLock sl (lock);
    if (newFolder == folder && cap == capacity.load()) return;
    closeFiles();
    if (folder != juce::File())
        for (int c = 0; c < maxChannels; ++c)
            fileFor (c).deleteFile();
    forgetAll();
    folder = cap > 0 ? newFolder : juce::File();
    capacity.store (cap);
    if (folder != juce::File())
        folder.createDirectory();
}

juce::int64 CaptureBuffer::firstKept (juce::uint32 mask) const
{
    const juce::ScopedLock sl (lock);
    const auto e = diskEnd.load();
    auto first = juce::jmax<juce::int64> (0, e - capacity.load());
    bool any = false;
    for (int c = 0; c < maxChannels; ++c)
    {
        if ((mask & (1u << c)) == 0) continue;
        if (keptFrom[(size_t) c] < 0) return e;
        first = juce::jmax (first, keptFrom[(size_t) c]);
        any = true;
    }
    return any ? juce::jmin (first, e) : e;
}

std::vector<CaptureBuffer::Segment> CaptureBuffer::segments() const
{
    const juce::ScopedLock sl (lock);
    return { segmentList.begin(), segmentList.end() };
}

//==============================================================================
void CaptureBuffer::push (const float* const* in, int numIn, int n, juce::int64 timeline, bool playing) noexcept
{
    if (ring.capacityFrames() == 0 || n <= 0) return;
    if (! anySegment || playing != lastPlaying || (playing && timeline != nextTimeline))
    {
        segmentQueue.push ({ audioFrame, timeline, playing });
        anySegment = true;
        lastPlaying = playing;
    }
    nextTimeline = playing ? timeline + n : -1;
    const int written = ring.write (in, juce::jmin (numIn, inputs), n);
    if (written < n)
        dropped.fetch_add (n - written);
    audioFrame += n;
}

//==============================================================================
void CaptureBuffer::service()
{
    const juce::ScopedLock sl (lock);
    Segment s;
    while (segmentQueue.pop (s))
        segmentList.push_back (s);

    const auto mask = channelMask.load();
    const auto cap = capacity.load();
    const bool on = cap > 0 && folder != juce::File();

    // Channels that were disarmed are forgotten at once: an input is on disk only while armed.
    for (int c = 0; c < maxChannels; ++c)
        if ((! on || (mask & (1u << c)) == 0) && keptFrom[(size_t) c] >= 0)
        {
            keptFrom[(size_t) c] = -1;
            files[(size_t) c].reset();
            if (folder != juce::File()) fileFor (c).deleteFile();
        }

    const int numCh = ring.numChannels();
    for (;;)
    {
        float* dst[maxChannels] {};
        for (int c = 0; c < numCh && c < drain.getNumChannels(); ++c) dst[c] = drain.getWritePointer (c);
        const int got = ring.read (dst, juce::jmin (numCh, drain.getNumChannels()), drain.getNumSamples());
        if (got <= 0) break;
        const auto at = diskEnd.load();
        if (on)
        {
            for (int c = 0; c < juce::jmin (numCh, inputs); ++c)
            {
                if ((mask & (1u << c)) == 0) continue;
                auto& f = files[(size_t) c];
                if (keptFrom[(size_t) c] < 0) keptFrom[(size_t) c] = at; // armed now: kept from here
                if (f == nullptr)
                {
                    f = std::make_unique<juce::FileOutputStream> (fileFor (c));
                    if (f->failedToOpen()) { f.reset(); keptFrom[(size_t) c] = -1; continue; }
                }
                // Round and round: frame k lives at (k mod capacity).
                int done = 0;
                while (done < got)
                {
                    const auto slot = (at + done) % cap;
                    const int run = (int) juce::jmin<juce::int64> (got - done, cap - slot);
                    f->setPosition (slot * (juce::int64) sizeof (float));
                    f->write (dst[c] + done, sizeof (float) * (size_t) run);
                    done += run;
                }
            }
        }
        diskEnd.store (at + got);
    }

    // Overflow (the disk could not keep up): the frames are gone, so everything before them is
    // forgotten rather than played back out of time.
    const auto d = dropped.load();
    if (d > droppedSeen)
    {
        const auto e = diskEnd.load() + (d - droppedSeen);
        diskEnd.store (e);
        for (auto& k : keptFrom)
            if (k >= 0) k = e;
        droppedSeen = d;
    }

    for (auto& f : files)
        if (f != nullptr) f->flush();

    const auto oldest = diskEnd.load() - cap;
    while (segmentList.size() > 1 && segmentList[1].frame <= oldest)
        segmentList.pop_front();
}

//==============================================================================
bool CaptureBuffer::readFrames (int channel, juce::int64 from, int n, float* dst)
{
    const auto cap = capacity.load();
    juce::FileInputStream in (fileFor (channel));
    if (cap <= 0 || ! in.openedOk()) return false;
    int done = 0;
    while (done < n)
    {
        const auto slot = (from + done) % cap;
        const int run = (int) juce::jmin<juce::int64> (n - done, cap - slot);
        in.setPosition (slot * (juce::int64) sizeof (float));
        const auto want = (int) sizeof (float) * run;
        const auto got = in.read (dst + done, want);
        if (got < want) std::memset (reinterpret_cast<char*> (dst + done) + juce::jmax (0, got), 0, (size_t) (want - juce::jmax (0, got)));
        done += run;
    }
    return true;
}

juce::Result CaptureBuffer::extract (int firstChannel, int numChannels, juce::int64 from, juce::int64 to, const juce::File& wav)
{
    service();
    const juce::ScopedLock sl (lock);
    numChannels = juce::jlimit (1, 2, numChannels);
    juce::uint32 mask = 0;
    for (int c = 0; c < numChannels; ++c)
        if (firstChannel + c >= 0 && firstChannel + c < maxChannels) mask |= 1u << (firstChannel + c);
    if (mask == 0 || to <= from)
        return juce::Result::fail ("Nothing to capture");
    if (from < firstKept (mask) || to > diskEnd.load())
        return juce::Result::fail ("That part of the capture buffer is no longer kept");

    WavFileWriter w;
    if (! w.open (wav, rate, numChannels, WavFileWriter::Format::float32))
        return juce::Result::fail ("Cannot create " + wav.getFullPathName());
    constexpr int chunk = 65536;
    std::vector<float> a ((size_t) chunk), b ((size_t) chunk);
    for (auto pos = from; pos < to;)
    {
        const int n = (int) juce::jmin<juce::int64> (chunk, to - pos);
        readFrames (firstChannel, pos, n, a.data());
        if (numChannels > 1) readFrames (firstChannel + 1, pos, n, b.data());
        const float* src[2] { a.data(), b.data() };
        if (! w.write (src, n))
        {
            w.close();
            wav.deleteFile();
            return juce::Result::fail ("Could not write " + wav.getFullPathName() + " (is the disk full?)");
        }
        pos += n;
    }
    return w.close() ? juce::Result::ok() : juce::Result::fail ("Could not finish " + wav.getFullPathName());
}

bool CaptureBuffer::lastPhrase (juce::uint32 mask, float threshold, juce::int64 gapFrames, juce::int64 tail,
                                juce::int64& from, juce::int64& to)
{
    service();
    const juce::ScopedLock sl (lock);
    const auto first = firstKept (mask);
    const auto e = diskEnd.load();
    if (e <= first) return false;

    std::vector<int> chans;
    for (int c = 0; c < maxChannels; ++c)
        if ((mask & (1u << c)) != 0) chans.push_back (c);
    constexpr int chunk = 48000;
    std::vector<float> level ((size_t) chunk), buf ((size_t) chunk);

    juce::int64 last = -1, start = -1, silence = 0;
    for (auto chunkEnd = e; chunkEnd > first;)
    {
        const auto chunkStart = juce::jmax (first, chunkEnd - chunk);
        const int n = (int) (chunkEnd - chunkStart);
        std::fill (level.begin(), level.begin() + n, 0.0f);
        for (auto c : chans)
        {
            readFrames (c, chunkStart, n, buf.data());
            for (int i = 0; i < n; ++i) level[(size_t) i] = juce::jmax (level[(size_t) i], std::abs (buf[(size_t) i]));
        }
        for (int i = n - 1; i >= 0; --i)
        {
            const auto frame = chunkStart + i;
            const bool loud = level[(size_t) i] > threshold;
            if (last < 0)
            {
                if (loud) { last = frame; start = frame; }
                continue;
            }
            if (loud) { start = frame; silence = 0; }
            else if (++silence >= gapFrames) { chunkEnd = first; break; }
            if (last - frame >= capacity.load()) { chunkEnd = first; break; }
        }
        if (chunkEnd == first) break;
        chunkEnd = chunkStart;
    }
    if (last < 0) return false;
    from = juce::jmax (first, start - tail / 5);
    to = juce::jmin (e, last + 1 + tail);
    return to > from;
}
} // namespace campus::engine
