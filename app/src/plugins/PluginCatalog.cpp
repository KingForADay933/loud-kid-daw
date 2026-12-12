// LKA Campus: the VST3 scan cache and the scanner. AGPLv3.
#include "PluginCatalog.h"

namespace campus::plugins
{
juce::String classIdOf (const juce::PluginDescription& d)
{
    return juce::String::toHexString ((juce::uint32) d.uniqueId).paddedLeft ('0', 8).toUpperCase();
}

PluginRef refOf (const juce::PluginDescription& d)
{
    return { classIdOf (d), d.name, d.manufacturerName, d.version };
}

bool isLkaProductCopy (const juce::PluginDescription& d)
{
    if (! d.manufacturerName.containsIgnoreCase ("Loud Kid"))
        return false;
    for (auto* n : { "VStrip", "Assembly", "Honor Roll", "HonorRoll", "Talent Show", "TalentShow" })
        if (d.name.equalsIgnoreCase (n))
            return true;
    return false;
}

FileStamp FileStamp::of (const juce::File& f)
{
    FileStamp s;
    s.file = f.getFullPathName();
    if (f.isDirectory())
    {
        // A VST3 bundle: the binary inside is what changes when the plug-in is updated.
        for (const auto& entry : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
        {
            s.modTime = juce::jmax (s.modTime, entry.getModificationTime().toMilliseconds());
            s.size += entry.getFileSize();
        }
    }
    else
    {
        s.modTime = f.getLastModificationTime().toMilliseconds();
        s.size = f.getSize();
    }
    return s;
}

// ---- Scanning one file ------------------------------------------------------------------------

namespace
{
juce::var descToVar (const juce::PluginDescription& d)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("name", d.name);
    o->setProperty ("descriptiveName", d.descriptiveName);
    o->setProperty ("vendor", d.manufacturerName);
    o->setProperty ("version", d.version);
    o->setProperty ("category", d.category);
    o->setProperty ("file", d.fileOrIdentifier);
    o->setProperty ("classId", classIdOf (d));
    o->setProperty ("uniqueId", d.uniqueId);
    o->setProperty ("deprecatedUid", d.deprecatedUid);
    o->setProperty ("instrument", d.isInstrument);
    o->setProperty ("inputs", d.numInputChannels);
    o->setProperty ("outputs", d.numOutputChannels);
    o->setProperty ("sharedContainer", d.hasSharedContainer);
    return juce::var (o);
}

juce::PluginDescription descFromVar (const juce::var& v)
{
    juce::PluginDescription d;
    d.pluginFormatName = "VST3";
    d.name = v["name"].toString();
    d.descriptiveName = v["descriptiveName"].toString();
    d.manufacturerName = v["vendor"].toString();
    d.version = v["version"].toString();
    d.category = v["category"].toString();
    d.fileOrIdentifier = v["file"].toString();
    d.uniqueId = (int) v["uniqueId"];
    d.deprecatedUid = (int) v["deprecatedUid"];
    d.isInstrument = (bool) v["instrument"];
    d.numInputChannels = (int) v["inputs"];
    d.numOutputChannels = (int) v["outputs"];
    d.hasSharedContainer = (bool) v["sharedContainer"];
    return d;
}

juce::var stampToVar (const FileStamp& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("file", s.file);
    o->setProperty ("modTime", s.modTime);
    o->setProperty ("size", s.size);
    return juce::var (o);
}

FileStamp stampFromVar (const juce::var& v)
{
    return { v["file"].toString(), (juce::int64) v["modTime"], (juce::int64) v["size"] };
}

juce::var stringsToVar (const juce::StringArray& a)
{
    juce::Array<juce::var> out;
    for (auto& s : a) out.add (s);
    return out;
}

juce::StringArray stringsFromVar (const juce::var& v)
{
    juce::StringArray out;
    if (auto* arr = v.getArray())
        for (auto& s : *arr) out.add (s.toString());
    return out;
}
} // namespace

juce::Result writeScanResult (const juce::File& f, const std::vector<juce::PluginDescription>& found)
{
    juce::Array<juce::var> list;
    for (auto& d : found) list.add (descToVar (d));
    auto* o = new juce::DynamicObject();
    o->setProperty ("plugins", list);
    return f.replaceWithText (juce::JSON::toString (juce::var (o))) ? juce::Result::ok()
                                                                     : juce::Result::fail ("Could not write " + f.getFullPathName());
}

std::vector<juce::PluginDescription> readScanResult (const juce::File& f)
{
    std::vector<juce::PluginDescription> out;
    const auto v = juce::JSON::parse (f);
    if (auto* arr = v["plugins"].getArray())
        for (auto& p : *arr) out.push_back (descFromVar (p));
    return out;
}

ScanOutcome scanHere (const juce::String& file)
{
    ScanOutcome out;
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, file);
    for (auto* d : found)
        out.found.push_back (*d);
    return out;
}

ScanFunction helperScanner (const juce::File& helperExe, int timeoutMs, juce::StringArray extraArgs)
{
    return [helperExe, timeoutMs, extraArgs] (const juce::String& file) -> ScanOutcome
    {
        ScanOutcome out;
        const auto result = juce::File::createTempFile (".campusscan.json");
        juce::StringArray args { helperExe.getFullPathName(), "--scan", file, "--out", result.getFullPathName() };
        args.addArray (extraArgs);
        juce::ChildProcess child;
        if (! child.start (args, 0))
        {
            out.status = ScanOutcome::Status::crashed;
            out.detail = "could not start CampusScan";
            return out;
        }
        if (! child.waitForProcessToFinish (timeoutMs))
        {
            child.kill();
            out.status = ScanOutcome::Status::timedOut;
            out.detail = "timed out";
        }
        else if (const auto code = child.getExitCode(); code != 0 || ! result.existsAsFile())
        {
            out.status = ScanOutcome::Status::crashed;
            out.detail = "crashed while scanning (exit code " + juce::String ((int) code) + ")";
        }
        else
        {
            out.found = readScanResult (result);
        }
        result.deleteFile();
        return out;
    };
}

// ---- The catalog ------------------------------------------------------------------------------

PluginCatalog::PluginCatalog (juce::File f) : cacheFile (std::move (f)) {}

juce::File PluginCatalog::defaultCacheFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Loud Kid Audio").getChildFile ("Campus").getChildFile ("plugins.json");
}

juce::StringArray PluginCatalog::standardFolders()
{
   #if JUCE_WINDOWS
    return { juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                 .getChildFile ("Common Files").getChildFile ("VST3").getFullPathName() };
   #elif JUCE_MAC
    return { "~/Library/Audio/Plug-Ins/VST3", "/Library/Audio/Plug-Ins/VST3" };
   #else
    return { "~/.vst3", "/usr/lib/vst3", "/usr/local/lib/vst3" };
   #endif
}

juce::FileSearchPath PluginCatalog::searchPath() const
{
    juce::FileSearchPath p;
    for (auto& f : standardFolders()) p.add (juce::File (f));
    for (auto& f : extraFolders) p.addIfNotAlreadyThere (juce::File (f));
    return p;
}

bool PluginCatalog::load()
{
    if (! cacheFile.existsAsFile()) return false;
    const auto v = juce::JSON::parse (cacheFile);
    if (! v.isObject()) return false;
    firstScanDone = (bool) v["firstScanDone"];
    extraFolders = stringsFromVar (v["folders"]);
    recent = stringsFromVar (v["recent"]);
    scanned.clear(); plugins.clear(); blocked.clear();
    if (auto* a = v["files"].getArray())
        for (auto& s : *a) scanned.push_back (stampFromVar (s));
    if (auto* a = v["plugins"].getArray())
        for (auto& p : *a) plugins.push_back ({ descFromVar (p) });
    if (auto* a = v["blocked"].getArray())
        for (auto& b : *a) blocked.push_back ({ stampFromVar (b), b["reason"].toString() });
    return true;
}

juce::Result PluginCatalog::save() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", 1);
    o->setProperty ("firstScanDone", firstScanDone);
    o->setProperty ("folders", stringsToVar (extraFolders));
    o->setProperty ("recent", stringsToVar (recent));
    juce::Array<juce::var> files, list, blockedList;
    for (auto& s : scanned) files.add (stampToVar (s));
    for (auto& p : plugins) list.add (descToVar (p.desc));
    for (auto& b : blocked)
    {
        auto v = stampToVar (b.stamp);
        v.getDynamicObject()->setProperty ("reason", b.reason);
        blockedList.add (v);
    }
    o->setProperty ("files", files);
    o->setProperty ("plugins", list);
    o->setProperty ("blocked", blockedList);
    cacheFile.getParentDirectory().createDirectory();
    return cacheFile.replaceWithText (juce::JSON::toString (juce::var (o))) ? juce::Result::ok()
                                                                            : juce::Result::fail ("Could not write " + cacheFile.getFullPathName());
}

namespace
{
std::vector<juce::PluginDescription> listOf (const std::vector<KnownPlugin>& all, bool instruments)
{
    std::vector<juce::PluginDescription> out;
    for (auto& p : all)
        if (p.desc.isInstrument == instruments && ! isLkaProductCopy (p.desc))
            out.push_back (p.desc);
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b)
    {
        const int v = a.manufacturerName.compareIgnoreCase (b.manufacturerName);
        return v != 0 ? v < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });
    return out;
}
} // namespace

std::vector<juce::PluginDescription> PluginCatalog::effects() const     { return listOf (plugins, false); }
std::vector<juce::PluginDescription> PluginCatalog::instruments() const { return listOf (plugins, true); }

std::optional<juce::PluginDescription> PluginCatalog::find (const juce::String& classId) const
{
    for (auto& p : plugins)
        if (classIdOf (p.desc).equalsIgnoreCase (classId))
            return p.desc;
    return std::nullopt;
}

void PluginCatalog::noteUsed (const juce::String& classId)
{
    recent.removeString (classId);
    recent.insert (0, classId);
    while (recent.size() > 10) recent.remove (10);
}

juce::StringArray PluginCatalog::filesToScan (const std::vector<FileStamp>& onDisk) const
{
    juce::StringArray out;
    for (auto& s : onDisk)
    {
        const bool known = std::find (scanned.begin(), scanned.end(), s) != scanned.end();
        const bool stillBlocked = std::any_of (blocked.begin(), blocked.end(), [&] (auto& b) { return b.stamp == s; });
        if (! known && ! stillBlocked)
            out.add (s.file);
    }
    return out;
}

void PluginCatalog::forgetMissing (const std::vector<FileStamp>& onDisk)
{
    auto present = [&] (const juce::String& file)
    {
        return std::any_of (onDisk.begin(), onDisk.end(), [&] (auto& s) { return s.file == file; });
    };
    std::erase_if (scanned, [&] (auto& s) { return ! present (s.file); });
    std::erase_if (blocked, [&] (auto& b) { return ! present (b.stamp.file); });
    std::erase_if (plugins, [&] (auto& p) { return ! present (p.desc.fileOrIdentifier); });
}

void PluginCatalog::applyScan (const FileStamp& stamp, const ScanOutcome& outcome)
{
    std::erase_if (scanned, [&] (auto& s) { return s.file == stamp.file; });
    std::erase_if (blocked, [&] (auto& b) { return b.stamp.file == stamp.file; });
    std::erase_if (plugins, [&] (auto& p) { return p.desc.fileOrIdentifier == stamp.file; });
    if (outcome.status != ScanOutcome::Status::ok)
    {
        blocked.push_back ({ stamp, outcome.detail.isNotEmpty() ? outcome.detail
                                    : outcome.status == ScanOutcome::Status::timedOut ? juce::String ("timed out")
                                                                                      : juce::String ("crashed while scanning") });
    }
    else
    {
        scanned.push_back (stamp);
        for (auto d : outcome.found)
        {
            d.fileOrIdentifier = stamp.file;   // the bundle, as listed, whatever the helper saw
            plugins.push_back ({ d });
        }
    }
    if (onChanged) onChanged();
}

void PluginCatalog::unblock (const juce::String& file)
{
    std::erase_if (blocked, [&] (auto& b) { return b.stamp.file == file; });
    if (onChanged) onChanged();
}

// ---- The background scanner -------------------------------------------------------------------

PluginScanner::PluginScanner (ScanFunction s, std::vector<FileStamp> f)
    : juce::Thread ("Campus plug-in scan"), scan (std::move (s)), files (std::move (f)) {}

PluginScanner::~PluginScanner()
{
    alive->store (false);
    stopThread (35000);   // waits for the helper's own 30-second limit at worst
}

std::vector<FileStamp> PluginScanner::listFiles (const juce::FileSearchPath& where)
{
    juce::VST3PluginFormatHeadless format;
    std::vector<FileStamp> out;
    for (auto& f : format.searchPathsForPlugins (where, true, false))
        out.push_back (FileStamp::of (juce::File (f)));
    return out;
}

void PluginScanner::run()
{
    const int total = (int) files.size();
    bool skipped = false;
    for (int i = 0; i < total; ++i)
    {
        if (threadShouldExit()) { skipped = true; break; }
        const auto stamp = files[(size_t) i];
        juce::MessageManager::callAsync ([a = alive, this, i, total, f = stamp.file]
        {
            if (a->load() && onProgress) onProgress (i, total, f);
        });
        auto outcome = scan (stamp.file);
        juce::MessageManager::callAsync ([a = alive, this, stamp, outcome]
        {
            if (a->load() && onFileScanned) onFileScanned (stamp, outcome);
        });
    }
    juce::MessageManager::callAsync ([a = alive, this, skipped]
    {
        if (a->load() && onFinished) onFinished (skipped);
    });
}
} // namespace campus::plugins
