// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <cstdint>

// Audio-thread rule checks (Spec 3, "Audio thread rules").
// The engine marks the span of every device callback. A build that also compiles
// RtCheckAlloc.cpp (the tests do) counts every heap allocation or free made inside it;
// any count above zero is a rule break.
namespace campus::engine::rt
{
    void enterAudioThread() noexcept;
    void leaveAudioThread() noexcept;
    bool onAudioThread() noexcept;

    /** Called by the counting allocator in RtCheckAlloc.cpp. */
    void noteAllocation() noexcept;
    uint64_t allocationsOnAudioThread() noexcept;
    void resetCounters() noexcept;

    /** RAII marker for the span of the device callback. */
    struct AudioThreadScope
    {
        AudioThreadScope() noexcept  { enterAudioThread(); }
        ~AudioThreadScope() noexcept { leaveAudioThread(); }
    };
}
