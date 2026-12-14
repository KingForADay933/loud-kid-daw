// LKA Campus engine: the capture buffer (Spec 19). AGPLv3.
#pragma once
#include "Lockfree.h"
#include <deque>

namespace campus::engine
{
/** Spec 19's capture buffer: the last few minutes of every armed input, on disk.

        audio thread: raw input (before any insert) -> ring, plus a note each time the
                      transport starts, stops or jumps
        take writer thread: ring -> one rolling file per input channel in Cache/Capture/
        message thread: Capture copies a stretch of it into a normal WAV

    Frames are counted from the moment the buffer was prepared ("capture frames"), so a frame
    number names the same sample in the rolling files, the segment list and every extract. The
    rolling files are raw 32-bit float, one per input channel, written round and round; they are
    never part of the song and are deleted when the song closes. */
class CaptureBuffer
{
public:
    static constexpr int maxChannels = 16;

    CaptureBuffer() { keptFrom.fill (-1); }
    ~CaptureBuffer();

    /** A stretch of the input with one transport state: playing from `timeline` on (the transport
        position of frame `frame`), or stopped. */
    struct Segment
    {
        juce::int64 frame = 0;
        juce::int64 timeline = 0;
        bool playing = false;
    };

    // ---- Message thread -----------------------------------------------------------------------
    /** Device stopped (EngineCore::prepare): sizes the ring and forgets everything kept. */
    void prepare (double sampleRate, int numInputs);
    /** Where the rolling files go and how long they are. An empty folder (or 0 minutes) turns the
        buffer off and deletes the files. Changing either forgets what was kept. */
    void setStorage (const juce::File& folder, double minutes);
    /** Which input channels are kept (bit 0 = In 1): the inputs of the armed tracks. A channel
        that turns on starts empty; one that turns off is forgotten. */
    void setChannels (juce::uint32 mask) noexcept { channelMask.store (mask); }
    juce::uint32 getChannels() const noexcept { return channelMask.load(); }
    bool isOn() const noexcept { return channelMask.load() != 0 && capacityFrames() > 0; }
    juce::int64 capacityFrames() const noexcept { return capacity.load(); }
    double getSampleRate() const noexcept { return rate; }

    /** Writes everything the audio thread has handed over so far (before an extract). */
    void flush() { service(); }
    /** Frames safely on disk: capture frames [0, end()) have been written. */
    juce::int64 end() const noexcept { return diskEnd.load(); }
    /** The first frame still kept for every channel in `mask` (later of: the buffer's length
        back from end(), and when each channel was armed). end() if none is. */
    juce::int64 firstKept (juce::uint32 mask) const;
    /** The transport's starts, stops and jumps still inside the buffer, oldest first. */
    std::vector<Segment> segments() const;

    /** Copies capture frames [from, to) of input channels first .. first + numChannels - 1 into a
        new 32-bit float WAV. Fails if any of it is no longer (or not yet) kept. */
    juce::Result extract (int firstChannel, int numChannels, juce::int64 from, juce::int64 to, const juce::File& wav);

    /** The last continuous stretch of sound on the channels in `mask` (Spec 19, capture while
        stopped): ends at the last sample above `threshold` (plus `tail`), and starts after the
        last stretch of `gapFrames` of silence before it, at most capacityFrames() back. Returns
        false when there was no sound. */
    bool lastPhrase (juce::uint32 mask, float threshold, juce::int64 gapFrames, juce::int64 tail,
                     juce::int64& from, juce::int64& to);

    // ---- Take writer thread --------------------------------------------------------------------
    void service();

    // ---- Audio thread --------------------------------------------------------------------------
    /** Every block: the raw input, and where the transport was (playing = the position moves). */
    void push (const float* const* inputs, int numInputs, int n, juce::int64 timeline, bool playing) noexcept;

private:
    void closeFiles();
    void forgetAll();
    juce::File fileFor (int channel) const { return folder.getChildFile ("In " + juce::String (channel + 1) + ".f32"); }
    /** Reads capture frames [from, from + n) of one channel into dst. Lock held. */
    bool readFrames (int channel, juce::int64 from, int n, float* dst);

    double rate = 48000.0;
    int inputs = 0;

    // Audio thread only
    juce::int64 audioFrame = 0, nextTimeline = -1;
    bool lastPlaying = false, anySegment = false;

    // Shared
    AudioRing ring;
    SpscQueue<Segment> segmentQueue { 1024 };
    std::atomic<juce::uint32> channelMask { 0 };
    std::atomic<juce::int64> dropped { 0 }, diskEnd { 0 }, capacity { 0 };

    // Writer side (lock held)
    juce::CriticalSection lock;
    juce::File folder;
    std::array<std::unique_ptr<juce::FileOutputStream>, maxChannels> files;
    std::array<juce::int64, maxChannels> keptFrom {};   // -1 = not kept
    juce::int64 droppedSeen = 0;
    juce::AudioBuffer<float> drain;
    std::deque<Segment> segmentList;
};
} // namespace campus::engine
