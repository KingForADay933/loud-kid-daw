// LKA Campus: which plug-in was running when Campus crashed (Spec 11, "When a plug-in misbehaves"). AGPLv3.
//
// Just before a VST3 processes a block, the audio thread writes that plug-in's number into a
// small memory-mapped file, and clears it afterwards: one store each, cheap enough for the audio
// thread. The names behind the numbers are written to a text file next to it (message thread).
// A second number marks the plug-in being loaded, on the message thread, since some crash there.
// A normal quit deletes both. If Campus dies inside a plug-in, the number survives in the file,
// and the next launch reads it back to offer opening the song with that plug-in bypassed.
#pragma once
#include <juce_core/juce_core.h>

namespace campus::plugins
{
class CrashMarker
{
public:
    /** The marker for this run. Call open() once at startup; until then enter() does nothing. */
    static CrashMarker& get();

    /** Reads what the last run left (the plug-in name it died in, or empty), then starts a
        fresh marker for this run. */
    juce::String open (const juce::File& folder);
    /** Normal quit: nothing crashed. */
    void close();

    /** Message thread: a number for this plug-in name (the same name keeps its number). */
    int registerName (const juce::String& name);

    /** Audio thread. */
    void enter (int number) noexcept { if (slot != nullptr) slot->store (number, std::memory_order_relaxed); }
    void leave() noexcept           { if (slot != nullptr) slot->store (0, std::memory_order_relaxed); }

    /** Message thread: marks a plug-in as being loaded, for as long as this lives. */
    class Loading
    {
    public:
        explicit Loading (const juce::String& name) : before (get().setLoading (get().registerName (name))) {}
        ~Loading() { get().setLoading (before); }
        Loading (const Loading&) = delete;
        Loading& operator= (const Loading&) = delete;
    private:
        int before;
    };
    /** True if the plug-in open() returned died while being loaded, not while playing. */
    bool diedLoading() const { return lastDiedLoading; }

    /** How many times each plug-in has crashed Campus (a second time offers the blocked list). */
    int crashCount (const juce::String& name) const;

private:
    int setLoading (int number) noexcept { return slot != nullptr ? slot[1].exchange (number, std::memory_order_relaxed) : 0; }

    bool lastDiedLoading = false;
    juce::File markerFile, namesFile, countsFile;
    std::unique_ptr<juce::MemoryMappedFile> mapped;
    std::atomic<int32_t>* slot = nullptr;
    juce::StringArray names;
    juce::CriticalSection lock;
};
} // namespace campus::plugins
