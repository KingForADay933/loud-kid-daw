// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <cstdint>

// Audio-thread rule checks (Spec 3, "Audio thread rules").
// Every heap allocation or free made while the audio callback is running is counted.
// The spike reports the count; any value above zero is a rule break.
namespace campus::rt
{
    void enterAudioThread() noexcept;
    void leaveAudioThread() noexcept;
    bool onAudioThread() noexcept;

    uint64_t allocationsOnAudioThread() noexcept;
    void resetCounters() noexcept;

    /** RAII marker for the span of the device callback. */
    struct AudioThreadScope
    {
        AudioThreadScope() noexcept  { enterAudioThread(); }
        ~AudioThreadScope() noexcept { leaveAudioThread(); }
    };
}
