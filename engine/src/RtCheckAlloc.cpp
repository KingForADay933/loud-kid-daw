// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
//
// Replaces the plain global allocation functions so audio-thread use is counted (Spec 3:
// "a debug build traps allocations taken on the audio thread"). Only test and check builds
// compile this file. The functions forward to malloc/free like the defaults, so library code
// that uses the defaults stays safe. Aligned variants are left alone.
#include "RtCheck.h"
#include <cstdlib>
#include <new>

using campus::engine::rt::noteAllocation;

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
