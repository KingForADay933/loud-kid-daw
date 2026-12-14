// LKA Campus sound browser: scanning (Spec 20). AGPLv3.
#include "LibraryScanner.h"

namespace campus::library
{
juce::String scanPattern() { return "*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg"; }

juce::String contentHash (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return {};
    juce::uint64 h = 1469598103934665603ull;
    juce::HeapBlock<juce::uint8> buf (65536);
    for (;;)
    {
        const int got = in.read (buf.get(), 65536);
        if (got <= 0) break;
        for (int i = 0; i < got; ++i) { h ^= buf[i]; h *= 1099511628211ull; }
    }
    return juce::String::toHexString ((juce::int64) h).paddedLeft ('0', 16);
}

ScanReport scanPlace (LibraryIndex& index, const juce::File& place, juce::AudioFormatManager& formats,
                      const std::function<bool()>& shouldStop, const std::function<void (int, int)>& progress)
{
    ScanReport r;
    if (! place.isDirectory()) { index.sweep (place.getFullPathName(), {}); return r; }
    juce::Array<juce::File> files;
    for (const auto& entry : juce::RangedDirectoryIterator (place, true, scanPattern(), juce::File::findFiles))
    {
        if (entry.isHidden()) continue;
        files.add (entry.getFile());
        if (shouldStop && (files.size() % 256) == 0 && shouldStop()) { r.stopped = true; return r; }
    }
    r.files = files.size();
    std::set<juce::String> seen;
    const auto placePath = place.getFullPathName();
    index.beginBatch();
    int sinceCommit = 0;
    for (int i = 0; i < files.size(); ++i)
    {
        if (shouldStop && shouldStop()) { r.stopped = true; break; }
        const auto& f = files.getReference (i);
        const auto path = f.getFullPathName();
        seen.insert (path);
        const auto size = f.getSize();
        const auto modified = f.getLastModificationTime().toMilliseconds();
        const auto state = index.stateOf (path);
        if (state.has_value() && state->size == size && state->modified == modified)
        {
            ++r.unchanged;
        }
        else
        {
            const auto hash = contentHash (f);
            if (state.has_value() && hash == state->hash && hash.isNotEmpty())
            {
                index.touch (state->id, size, modified);
                ++r.unchanged;
            }
            else
            {
                juce::StringArray folders;
                const auto rel = f.getParentDirectory().getRelativePathFrom (place);
                if (rel != ".") folders.addTokens (rel.replaceCharacter ('\\', '/'), "/", {});
                folders.removeEmptyStrings();
                const auto names = readNames (f.getFileNameWithoutExtension(), folders);
                const auto m = analyseFile (f, formats, names.saysLoop);
                if (! m.ok) ++r.failed;
                else { index.store (f, placePath, size, modified, hash, names, m); ++r.measured; }
            }
        }
        if (++sinceCommit >= 200)
        {
            index.endBatch();     // commits, and lets the browser show what's in so far
            index.beginBatch();
            sinceCommit = 0;
        }
        if (progress) progress (i + 1, files.size());
    }
    index.endBatch();
    if (! r.stopped) index.sweep (placePath, seen);
    return r;
}

LibraryScanner::LibraryScanner (LibraryIndex& i) : juce::Thread ("Campus library scanner"), index (i)
{
    formats.registerBasicFormats();
    startThread (juce::Thread::Priority::background);
}

LibraryScanner::~LibraryScanner()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (10000);
}

void LibraryScanner::rescanAll()
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& p : index.places()) queue.addIfNotAlreadyThere (p.path);
    }
    busy.store (true);
    wake.signal();
}

void LibraryScanner::scan (const juce::File& place)
{
    {
        const juce::ScopedLock sl (lock);
        queue.removeString (place.getFullPathName());
        queue.insert (0, place.getFullPathName());
    }
    busy.store (true);
    wake.signal();
}

juce::String LibraryScanner::status() const
{
    if (! busy.load()) return {};
    juce::String name;
    {
        const juce::ScopedLock sl (const_cast<juce::CriticalSection&> (lock));
        name = current;
    }
    if (name.isEmpty()) return "Scanning...";
    return "Scanning " + juce::File (name).getFileName() + ": " + juce::String (done.load()) + " of " + juce::String (total.load());
}

void LibraryScanner::run()
{
    while (! threadShouldExit())
    {
        juce::String next;
        {
            const juce::ScopedLock sl (lock);
            if (! queue.isEmpty()) { next = queue[0]; queue.remove (0); }
            current = next;
        }
        if (next.isEmpty())
        {
            if (busy.exchange (false) && onProgress) onProgress();
            wake.wait (-1);
            continue;
        }
        busy.store (true);
        done.store (0);
        total.store (0);
        auto last = juce::Time::getMillisecondCounter();
        scanPlace (index, juce::File (next), formats, [this] { return threadShouldExit(); },
                   [this, &last] (int d, int t)
                   {
                       done.store (d);
                       total.store (t);
                       const auto now = juce::Time::getMillisecondCounter();
                       if (now - last > 250) { last = now; if (onProgress) onProgress(); }
                   });
        if (onProgress) onProgress();
    }
}
} // namespace campus::library
