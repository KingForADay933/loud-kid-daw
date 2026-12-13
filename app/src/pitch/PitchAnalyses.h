// LKA Campus: background pitch analysis of recordings, cached in the song's Cache/pitch (Spec 14). AGPLv3.
//
// Every take is analysed once, in the background, at low priority: a pitch curve, its notes, the
// pitch marks PSOLA plays from and the consonant bursts it must not double. The result is kept in
// memory and saved under the audio file's content hash, so a copied take or a reopened song is
// never analysed twice. Cache/ is rebuildable (Spec 2): deleting it only costs a re-analysis.
#pragma once
#include "PitchLogic.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>
#include <map>
#include <set>

namespace campus::pitch
{
/** One file's analysis for one voice range. Immutable once made. */
struct ClipAnalysis
{
    juce::String hash;
    VoiceRange range = VoiceRange::mid;
    tuner::PitchAnalysis curve;
    std::vector<tuner::DetectedNote> notes;
};

/** Cache file format: "Cache/pitch/<hash>-<range>.pitch", little-endian binary (a 3-minute take
    is about 3 MB; JSON would be several times that and slow to read). */
juce::Result writeAnalysis (const ClipAnalysis&, const juce::File&);
std::shared_ptr<ClipAnalysis> readAnalysis (const juce::File&);

/** Reads an audio file as mono (channels averaged). */
bool readMono (const juce::File&, std::vector<float>& out, double& sampleRate);

/** Analyses a whole file now, on the calling thread. progress may return false to stop. */
std::shared_ptr<ClipAnalysis> analyseFile (const juce::File& audio, const juce::String& hash, VoiceRange,
                                           const std::function<bool (double)>& progress = {});

class PitchAnalyses : private juce::Thread, private juce::AsyncUpdater
{
public:
    PitchAnalyses();
    ~PitchAnalyses() override;

    /** Where Cache/pitch is (the open song's folder). Clears what is held for another song. */
    void setSongFolder (const juce::File&);
    juce::File getSongFolder() const { const juce::ScopedLock sl (lock); return songFolder; }

    /** The analysis if it is ready; otherwise null, and (when `request`) it is queued. Message thread.
        urgent = the user is waiting (the pitch editor opened it): goes to the front of the queue. */
    std::shared_ptr<const ClipAnalysis> get (const juce::File& audio, const juce::String& hash, VoiceRange,
                                             bool request = true, bool urgent = false);
    /** 0..1 while queued or running, -1 when not queued, 1 when ready. */
    double progress (const juce::String& hash, VoiceRange) const;

    /** Queues every vocal take's clips that has no analysis yet (Spec 14 default 3: vocal takes are
        analysed as soon as their pass ends). Cheap to call after every change. */
    void queueVocalTakes (const Song&, const juce::File& songFolder);

    /** Called on the message thread after any analysis finishes. */
    std::function<void()> onAnalysed;

    /** Tests: waits until the queue is empty (or the timeout passes). */
    bool waitUntilIdle (int timeoutMs);

private:
    struct Job { juce::File audio; juce::String hash; VoiceRange range; };
    static juce::String keyOf (const juce::String& hash, VoiceRange r) { return hash + "-" + toString (r); }
    juce::File cacheFileFor (const juce::String& hash, VoiceRange) const;
    void run() override;
    void handleAsyncUpdate() override;

    mutable juce::CriticalSection lock;
    juce::File songFolder;
    std::map<juce::String, std::shared_ptr<const ClipAnalysis>> ready;
    std::deque<Job> queue;
    std::set<juce::String> failed;   // unreadable files: not tried again until the song reopens
    juce::String running;            // key of the job in progress
    std::atomic<double> runningProgress { 0.0 };
    std::atomic<bool> cancelRunning { false };
    juce::WaitableEvent wake;
};
} // namespace campus::pitch
