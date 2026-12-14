// LKA Campus sound browser: scanning places into the index (Spec 20, "Scanning"). AGPLv3.
//
// On "Add folder" and at each launch, on a background worker at low priority (Spec 3). Only new
// or changed files (by size and modified time) are measured; a file whose time changed but whose
// content hash didn't is only touched. Formats: WAV, AIFF, FLAC, MP3, OGG (what JUCE reads).
#pragma once
#include "LibraryIndex.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace campus::library
{
/** File extensions the browser indexes, "*.wav;*.aif;..." */
juce::String scanPattern();
/** 64-bit FNV-1a of the file's bytes, as 16 hex digits; empty if unreadable. */
juce::String contentHash (const juce::File&);

struct ScanReport
{
    int files = 0;        // audio files found
    int measured = 0;     // new or changed, measured now
    int unchanged = 0;
    int failed = 0;       // couldn't be read
    bool stopped = false;
};

/** Scans one place now, on the calling thread (the worker, and tests). `shouldStop` is polled
    between files; `progress` gets (done, total). */
ScanReport scanPlace (LibraryIndex&, const juce::File& place, juce::AudioFormatManager&,
                      const std::function<bool()>& shouldStop = {},
                      const std::function<void (int, int)>& progress = {});

class LibraryScanner : private juce::Thread
{
public:
    explicit LibraryScanner (LibraryIndex&);
    ~LibraryScanner() override;

    /** Scans every place (launch). */
    void rescanAll();
    /** Scans one place first (after "Add folder"). */
    void scan (const juce::File& place);
    bool isBusy() const noexcept { return busy.load(); }
    /** "Scanning Drum kits 2025: 120 of 900", or empty when idle. */
    juce::String status() const;
    /** Called on the worker thread now and then while scanning, and once when it finishes. */
    std::function<void()> onProgress;

private:
    void run() override;

    LibraryIndex& index;
    juce::AudioFormatManager formats;
    juce::CriticalSection lock;
    juce::StringArray queue;
    juce::String current;
    std::atomic<int> done { 0 }, total { 0 };
    std::atomic<bool> busy { false };
    juce::WaitableEvent wake;
};
} // namespace campus::library
