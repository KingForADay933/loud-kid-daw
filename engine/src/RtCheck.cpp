// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
#include "RtCheck.h"
#include <atomic>

namespace
{
    thread_local bool tlOnAudioThread = false;
    std::atomic<uint64_t> gAudioThreadAllocations { 0 };
}

namespace campus::engine::rt
{
    void enterAudioThread() noexcept   { tlOnAudioThread = true; }
    void leaveAudioThread() noexcept   { tlOnAudioThread = false; }
    bool onAudioThread() noexcept      { return tlOnAudioThread; }
    void noteAllocation() noexcept
    {
        if (tlOnAudioThread)
            gAudioThreadAllocations.fetch_add (1, std::memory_order_relaxed);
    }
    uint64_t allocationsOnAudioThread() noexcept { return gAudioThreadAllocations.load(); }
    void resetCounters() noexcept      { gAudioThreadAllocations.store (0); }
}
