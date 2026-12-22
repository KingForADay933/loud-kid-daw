// LKA Campus: the VST3 plug-ins this PC has, and how they are found (Spec 11, "Finding plug-ins"). AGPLv3.
//
// PluginCatalog is the scan cache, plugins.json in %APPDATA%\Loud Kid Audio\Campus. It is kept per
// PC, never in a song, so a song never depends on one machine's scan. Songs name a plug-in by
// its class id (classIdOf); the catalog turns that back into a description JUCE can load.
//
// Scanning happens in CampusScan.exe, one plug-in file at a time (helperScanner), so a plug-in
// that crashes while being scanned takes down the helper, not Campus. A file that crashes the
// helper goes on the blocked list, with "Try again". A file that takes longer than 30 seconds is
// put aside, and tried once more with a 5-minute limit after all the others: big shells (Waves)
// can be that slow the first time. Only then is it blocked as "timed out".
//
// Message thread only, except PluginScanner's own thread, which never touches the catalog.
#pragma once
#include "Editor.h"
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

namespace campus::plugins
{
/** How a song names a VST3: JUCE's 32-bit hash of the plug-in's VST3 class id, as 8 hex digits.
    The same on every PC and every version of the plug-in. */
juce::String classIdOf (const juce::PluginDescription&);
/** The class id plus readable hints (name, vendor, version) the song keeps for "missing". */
PluginRef refOf (const juce::PluginDescription&);
/** An installed VST3 copy of VStrip, Assembly, Honor Roll or Talent Show. Campus shows the
    built-in instead (Spec 11, owner default). */
bool isLkaProductCopy (const juce::PluginDescription&);

struct KnownPlugin
{
    juce::PluginDescription desc;
};

struct FileStamp
{
    juce::String file;
    juce::int64 modTime = 0, size = 0;
    bool operator== (const FileStamp& o) const { return file == o.file && modTime == o.modTime && size == o.size; }
    /** A plug-in file's time and size. A VST3 bundle (a folder) counts the newest file inside. */
    static FileStamp of (const juce::File&);
};

struct BlockedFile
{
    FileStamp stamp;
    juce::String reason;   // "crashed while scanning", "timed out"
    juce::String classId, name;   // set when only this plug-in in the file is blocked
};

/** What scanning one file found. */
struct ScanOutcome
{
    enum class Status { ok, crashed, timedOut, cancelled };   // cancelled: says nothing about the file
    Status status = Status::ok;
    std::vector<juce::PluginDescription> found;   // may be empty: a file with no usable plug-in
    juce::String detail;
};
/** Asked while a scan runs; true ends it early with Status::cancelled. May be empty. */
using ScanCancelled = std::function<bool()>;
using ScanFunction = std::function<ScanOutcome (const juce::String& file, const ScanCancelled&)>;

constexpr int scanTimeoutMs = 30000, slowScanTimeoutMs = 300000;

/** Scans a file in CampusScan (the helper next to Campus.exe), killing it after timeoutMs. */
ScanFunction helperScanner (const juce::File& helperExe, int timeoutMs = scanTimeoutMs, juce::StringArray extraArgs = {});
/** The helper's file of results. */
juce::Result writeScanResult (const juce::File&, const std::vector<juce::PluginDescription>&);
std::vector<juce::PluginDescription> readScanResult (const juce::File&);

class PluginCatalog
{
public:
    explicit PluginCatalog (juce::File cacheFile);

    /** %APPDATA%\Loud Kid Audio\Campus\plugins.json */
    static juce::File defaultCacheFile();
    /** The folders always scanned: C:\Program Files\Common Files\VST3 on Windows. */
    static juce::StringArray standardFolders();

    bool load();
    juce::Result save() const;
    juce::File getCacheFile() const { return cacheFile; }

    // ---- Folders (Preferences > Plug-ins) -------------------------------------------------
    juce::StringArray getExtraFolders() const { return extraFolders; }
    void setExtraFolders (const juce::StringArray& f) { extraFolders = f; }
    /** Standard folders, then the user's. */
    juce::FileSearchPath searchPath() const;

    // ---- What is known ----------------------------------------------------------------------
    const std::vector<KnownPlugin>& getPlugins() const { return plugins; }
    const std::vector<BlockedFile>& getBlocked() const { return blocked; }
    /** For the slot menus: built-in copies hidden, sorted by vendor then name. */
    std::vector<juce::PluginDescription> effects() const;
    std::vector<juce::PluginDescription> instruments() const;
    std::optional<juce::PluginDescription> find (const juce::String& classId) const;
    /** The last 10 plug-ins used, newest first (the menus' "Recent" group). */
    juce::StringArray getRecent() const { return recent; }
    void noteUsed (const juce::String& classId);
    bool hasScannedOnce() const { return firstScanDone; }
    void setScannedOnce() { firstScanDone = true; }

    // ---- Scanning bookkeeping ----------------------------------------------------------------
    /** Of the plug-in files found on disk, the ones to scan: new or changed since the last scan,
        and not blocked (a blocked file waits for "Try again", or for a new version). */
    juce::StringArray filesToScan (const std::vector<FileStamp>& onDisk) const;
    /** Forgets plug-ins whose files are gone. */
    void forgetMissing (const std::vector<FileStamp>& onDisk);
    void applyScan (const FileStamp&, const ScanOutcome&);
    /** Blocks the plug-ins with this name, leaving the rest of their files alone. */
    void blockPlugin (const juce::String& name, const juce::String& reason);
    /** "Try again": the file is scanned on the next scan. With a class id, only that plug-in comes back. */
    void unblock (const juce::String& file, const juce::String& classId = {});

    std::function<void()> onChanged;

private:
    bool isPluginBlocked (const juce::PluginDescription&) const;

    juce::File cacheFile;
    juce::StringArray extraFolders, recent;
    std::vector<FileStamp> scanned;
    std::vector<KnownPlugin> plugins;
    std::vector<BlockedFile> blocked;
    bool firstScanDone = false;
};

/** Scans plug-in files on a background thread (Spec 11: startup is never held up). Listing the
    folders is quick and happens first, on the caller's thread (listFiles, filesToScan); only the
    slow part, loading each plug-in in the helper, runs here. Results come back on the message
    thread, one file at a time; the caller applies them to the catalog. */
class PluginScanner : private juce::Thread
{
public:
    /** slowScan, if given, is the second try for files that time out, after all the others. */
    PluginScanner (ScanFunction scan, std::vector<FileStamp> files, ScanFunction slowScan = {});
    ~PluginScanner() override;

    /** The plug-in files under the folders. */
    static std::vector<FileStamp> listFiles (const juce::FileSearchPath&);

    void start() { startThread (juce::Thread::Priority::low); }
    /** The Skip button: stops after the file being scanned now. During a second try it stops that
        file at once and blocks it as "timed out". */
    void skip() { skipPressed = true; signalThreadShouldExit(); }
    bool isRunning() const { return isThreadRunning(); }
    int getTotal() const { return (int) files.size(); }

    std::function<void (const FileStamp&, const ScanOutcome&)> onFileScanned;    // message thread
    std::function<void (int done, int total, const juce::String& file, bool slow)> onProgress; // message thread; slow = second try
    std::function<void (bool skipped)> onFinished;                                 // message thread

private:
    void run() override;

    void report (const FileStamp&, const ScanOutcome&);
    void reportProgress (int done, const juce::String& file, bool slow);

    ScanFunction scan, slowScan;
    std::vector<FileStamp> files;
    std::atomic<bool> skipPressed { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
} // namespace campus::plugins
