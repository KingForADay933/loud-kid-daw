// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Recorder.h"

namespace campus
{
void Recorder::prepare (double sampleRate)
{
    // A device restart during a pass ends the pass and keeps what was written (Spec 4: device lost).
    if (busy.load())
    {
        recording.store (false);
        audioStopped.store (true);
        serviceWriter();
    }
    const juce::ScopedLock sl (writerLock);
    rate = sampleRate;
    const int tenSeconds = (int) (sampleRate * 10.0);
    for (int i = 0; i < maxInputs; ++i)
    {
        history[(size_t) i].assign ((size_t) tenSeconds, 0.0f);
        rings[(size_t) i].allocate (1, tenSeconds);
        armed[(size_t) i].store (false);
        dropped[(size_t) i].store (0);
    }
    historyWrite = historyFilled = 0;
    drainBuffer.assign ((size_t) (sampleRate * 0.5), 0.0f);
    if (! isThreadRunning())
        startWriterThread();
}

juce::Result Recorder::startPass (const juce::File& folder, const juce::String& baseName,
                                  std::vector<int> inputs, double prerollSeconds)
{
    if (busy.load())
        return juce::Result::fail ("A recording pass is still running or finalising");
    if (history[0].empty())
        return juce::Result::fail ("The audio device is not running");

    const juce::ScopedLock sl (writerLock);
    pending = {};
    pending.inputs = inputs;
    for (int i = 0; i < maxInputs; ++i)
    {
        writers[(size_t) i].reset();
        rings[(size_t) i].reset();
        dropped[(size_t) i].store (0);
        droppedSeen[(size_t) i] = 0;
        armed[(size_t) i].store (false);
    }

    folder.createDirectory();
    for (int input : inputs)
    {
        if (input < 0 || input >= maxInputs) continue;
        auto file = folder.getChildFile (baseName + "_in" + juce::String (input + 1) + ".wav");
        auto w = std::make_unique<WavFileWriter>();
        if (! w->open (file, rate, 1, WavFileWriter::Format::float32))
            return juce::Result::fail ("Cannot create " + file.getFullPathName());
        pending.files.push_back (file);
        writers[(size_t) input] = std::move (w);
        armed[(size_t) input].store (true);
    }
    sidecar = folder.getChildFile (baseName + ".take.json");
    writeSidecar (sidecar, pending, rate, false);

    finished.reset();
    slowestHeader.store (0.0);
    ringFillMax.store (0.0f);
    captured.store (0);
    audioStopped.store (false);
    prerollWanted.store ((int) (prerollSeconds * rate));
    busy.store (true);
    lastHeaderUpdate = juce::Time::getMillisecondCounter();
    command.store (1);
    return juce::Result::ok();
}

void Recorder::stopPass()
{
    if (busy.load())
        command.store (2);
}

std::optional<Recorder::TakeInfo> Recorder::takeFinished()
{
    const juce::ScopedLock sl (writerLock);
    auto r = finished;
    finished.reset();
    return r;
}

juce::File Recorder::currentSidecar() const { return sidecar; }

void Recorder::processBlock (const float* const* inputs, int n, int64_t pos) noexcept
{
    if (history[0].empty()) return;
    const int cap = (int) history[0].size();

    const int cmd = command.exchange (0);
    if (cmd == 2 && recording.load())
    {
        recording.store (false);
        audioStopped.store (true);
    }
    if (cmd == 1 && ! recording.load())
    {
        // Copy the pre-roll handle out of the capture history first (Spec 4, step 3).
        const int pre = juce::jmin (prerollWanted.load(), historyFilled);
        for (int i = 0; i < maxInputs; ++i)
        {
            if (! armed[(size_t) i].load()) continue;
            int start = (historyWrite - pre + cap) % cap;
            int left = pre;
            while (left > 0)
            {
                const int run = juce::jmin (left, cap - start);
                const float* src = history[(size_t) i].data() + start;
                rings[(size_t) i].write (&src, 1, run);
                start = (start + run) % cap;
                left -= run;
            }
        }
        passStart.store (pos - pre);
        prerollTaken.store (pre);
        captured.store (pre);
        recording.store (true);
    }

    // Capture history: always on, raw input before any insert (Spec 4, step 2).
    for (int i = 0; i < maxInputs; ++i)
    {
        auto& h = history[(size_t) i];
        int w = historyWrite;
        int left = n, offset = 0;
        while (left > 0)
        {
            const int run = juce::jmin (left, cap - w);
            if (inputs[i] != nullptr)
                std::memcpy (h.data() + w, inputs[i] + offset, sizeof (float) * (size_t) run);
            else
                std::memset (h.data() + w, 0, sizeof (float) * (size_t) run);
            w = (w + run) % cap;
            offset += run;
            left -= run;
        }
    }
    historyWrite = (historyWrite + n) % cap;
    historyFilled = juce::jmin (cap, historyFilled + n);

    if (recording.load())
    {
        for (int i = 0; i < maxInputs; ++i)
        {
            if (! armed[(size_t) i].load()) continue;
            const float* src = inputs[i]; // nullptr makes the ring write silence
            const int written = rings[(size_t) i].write (&src, 1, n);
            if (written < n)
                dropped[(size_t) i].fetch_add (n - written);
            const float fill = 1.0f - (float) rings[(size_t) i].freeSpace() / (float) rings[(size_t) i].capacityFrames();
            if (fill > ringFillMax.load (std::memory_order_relaxed))
                ringFillMax.store (fill, std::memory_order_relaxed);
        }
        captured.fetch_add (n);
    }
}

void Recorder::run()
{
    while (! threadShouldExit())
    {
        serviceWriter();
        wait (20);
    }
}

void Recorder::serviceWriter()
{
    const juce::ScopedLock sl (writerLock);
    if (! busy.load()) return;

    const bool stopping = audioStopped.load(); // read before draining, so nothing is left behind
    for (int i = 0; i < maxInputs; ++i)
    {
        auto& w = writers[(size_t) i];
        if (w == nullptr) continue;

        const auto d = dropped[(size_t) i].load();
        if (d > droppedSeen[(size_t) i])
        {
            const auto gap = d - droppedSeen[(size_t) i];
            w->writeSilence ((int) gap); // keeps the take in time; the gap is reported
            pending.gapFrames += gap;
            ++pending.gapCount;
            droppedSeen[(size_t) i] = d;
        }

        float* dst = drainBuffer.data();
        for (;;)
        {
            const int got = rings[(size_t) i].read (&dst, 1, (int) drainBuffer.size());
            if (got <= 0) break;
            const float* src = dst;
            w->write (&src, got);
        }
    }

    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastHeaderUpdate >= headerIntervalMs)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (auto& w : writers)
            if (w != nullptr)
                w->updateHeader();
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        if (ms > slowestHeader.load()) slowestHeader.store (ms);
        lastHeaderUpdate = now;
    }

    if (stopping)
        finalise();
}

void Recorder::finalise()
{
    bool ok = true;
    pending.frames = 0;
    for (auto& w : writers)
    {
        if (w == nullptr) continue;
        pending.frames = juce::jmax (pending.frames, w->framesWritten());
        ok = w->close() && ok;
        w.reset();
    }
    pending.timelineStart = passStart.load();
    pending.prerollFrames = prerollTaken.load();
    pending.closedCleanly = ok;
    pending.maxRingFill = ringFillMax.load();
    writeSidecar (sidecar, pending, rate, true);
    for (auto& a : armed) a.store (false);
    finished = pending;
    busy.store (false);
}

void Recorder::writeSidecar (const juce::File& f, const TakeInfo& info, double sampleRate, bool finalised)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("finalised", finalised);
    obj->setProperty ("sampleRate", sampleRate);
    obj->setProperty ("timelineStart", (juce::int64) info.timelineStart);
    obj->setProperty ("prerollFrames", (juce::int64) info.prerollFrames);
    obj->setProperty ("frames", (juce::int64) info.frames);
    obj->setProperty ("gapFrames", (juce::int64) info.gapFrames);
    juce::Array<juce::var> files;
    for (auto& file : info.files)
        files.add (file.getFileName());
    obj->setProperty ("files", files);
    f.replaceWithText (juce::JSON::toString (juce::var (obj)));
}
}
