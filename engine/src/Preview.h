// LKA Campus engine: the sound browser's preview bus (Spec 20). AGPLv3.
//
// A preview plays one sound, already decoded at the device's rate, straight to the first output
// pair after the master: it skips the master's inserts (Honor Roll), so a preview is never
// limited, and it is not in the master meters. The browser sets its level (-6 dB by default).
//
// Threads: play() and stop() are message-thread calls; they hand a Slot to the audio thread
// through one atomic pointer. The audio thread hands the slot it replaces back through a queue,
// and collect() (from Engine::service) frees it, so the audio thread never frees memory.
#pragma once
#include "Lockfree.h"
#include <memory>

namespace campus::engine
{
class PreviewPlayer
{
public:
    PreviewPlayer() = default;
    ~PreviewPlayer();

    /** Message thread. Plays `sound` (at the device's rate, 1 or 2 channels) at `gain`.
        startAt >= 0: waits until the transport position reaches that song sample (a loop starting
        on the next bar, Spec 20); if the transport is stopped it starts at once. */
    void play (std::shared_ptr<const juce::AudioBuffer<float>> sound, float gain, juce::int64 startAt = -1);
    /** Message thread: stops the preview (a short fade). */
    void stop();
    /** True from play() until the sound has played out or stop() was called. */
    bool isPlaying() const noexcept { return active.load(); }
    /** Message thread: frees slots the audio thread is done with. */
    void collect();

    /** Audio thread: adds the preview to outs[0] and outs[1] for `len` samples. `pos` is the
        transport position at the start of the block and `playing` whether it moves. */
    void mix (float* const* outs, int numOuts, int len, juce::int64 pos, bool playing) noexcept;

private:
    struct Slot
    {
        std::shared_ptr<const juce::AudioBuffer<float>> sound;   // null = stop
        float gain = 0.5f;
        juce::int64 startAt = -1;
    };
    std::atomic<Slot*> pending { nullptr };
    SpscQueue<Slot*> retired { 64 };
    std::atomic<bool> active { false };

    // Audio thread only
    Slot* current = nullptr;
    Slot* fading = nullptr;      // the slot being faded out after a stop or a new sound
    juce::int64 readPos = 0, fadePos = 0;
    int fadeLeft = 0;
    bool started = false;
    static constexpr int fadeSamples = 64;

    void retire (Slot*) noexcept;
};
} // namespace campus::engine
