// LKA Campus: the app's VST3 hosting service (Spec 11): the scan cache, the VST3 format, the
// background scan and the crash marker, in one place the mixer and the windows can reach. AGPLv3.
//
// The application makes one at startup (PluginHost::instance() is null in screenshots and tests
// that do not), so every caller checks for null.
#pragma once
#include "PluginCatalog.h"
#include "Processor.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace campus::plugins
{
class PluginHost
{
public:
    PluginHost();
    ~PluginHost();

    static PluginHost* instance() { return current; }

    PluginCatalog& getCatalog() { return catalog; }
    juce::AudioPluginFormat& getFormat() { return format; }
    /** Campus's built-ins plus VST3s through the catalog. */
    engine::ProcessorFactory factory (engine::ProcessorFactory builtins);

    /** Lists the folders and scans what is new or changed in the background (Spec 11). Returns
        how many files will be scanned. */
    int startScan();
    void skipScan() { if (scanner != nullptr) scanner->skip(); }
    bool isScanning() const { return scanner != nullptr && scanner->isRunning(); }
    struct Progress { int done = 0, total = 0; juce::String file; };
    Progress getProgress() const { return progress; }
    /** Message thread: something about the catalog or the scan changed (windows refresh). */
    std::function<void()> onChanged;

    /** CampusScan, next to Campus.exe. */
    static juce::File helperExe();
    /** Where plugins.json and the crash marker live. */
    static juce::File settingsFolder();

    /** The plug-in the last run crashed in (empty if it quit normally), read at startup. */
    juce::String getLastCrash() const { return lastCrash; }
    void clearLastCrash() { lastCrash.clear(); }
    /** Puts a plug-in's files on the blocked list (a plug-in that crashed Campus twice). */
    void block (const juce::String& pluginName);

private:
    void changed();

    PluginCatalog catalog;
    juce::VST3PluginFormat format;
    std::unique_ptr<PluginScanner> scanner;
    Progress progress;
    juce::String lastCrash;
    static inline PluginHost* current = nullptr;
};
} // namespace campus::plugins
