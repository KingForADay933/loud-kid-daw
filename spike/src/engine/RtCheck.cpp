// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "RtCheck.h"
#include <atomic>
#include <cstdlib>
#include <new>

namespace
{
    thread_local bool tlOnAudioThread = false;
    std::atomic<uint64_t> gAudioThreadAllocations { 0 };

    inline void noteAllocation() noexcept
    {
        if (tlOnAudioThread)
            gAudioThreadAllocations.fetch_add (1, std::memory_order_relaxed);
    }
}

namespace campus::rt
{
    void enterAudioThread() noexcept   { tlOnAudioThread = true; }
    void leaveAudioThread() noexcept   { tlOnAudioThread = false; }
    bool onAudioThread() noexcept      { return tlOnAudioThread; }
    uint64_t allocationsOnAudioThread() noexcept { return gAudioThreadAllocations.load(); }
    void resetCounters() noexcept      { gAudioThreadAllocations.store (0); }
}

// Replace the plain global allocation functions so audio-thread use is counted.
// They forward to malloc/free, the same as the default ones, so mixing with
// library code that uses the defaults stays safe. Aligned variants are left alone.
void* operator new (std::size_t size)
{
    noteAllocation();
    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void* operator new[] (std::size_t size)
{
    noteAllocation();
    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    noteAllocation();
    return std::malloc (size == 0 ? 1 : size);
}

void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    noteAllocation();
    return std::malloc (size == 0 ? 1 : size);
}

void operator delete (void* p) noexcept                          { if (p != nullptr) { noteAllocation(); std::free (p); } }
void operator delete[] (void* p) noexcept                        { if (p != nullptr) { noteAllocation(); std::free (p); } }
void operator delete (void* p, std::size_t) noexcept             { if (p != nullptr) { noteAllocation(); std::free (p); } }
void operator delete[] (void* p, std::size_t) noexcept           { if (p != nullptr) { noteAllocation(); std::free (p); } }
void operator delete (void* p, const std::nothrow_t&) noexcept   { if (p != nullptr) { noteAllocation(); std::free (p); } }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { if (p != nullptr) { noteAllocation(); std::free (p); } }
