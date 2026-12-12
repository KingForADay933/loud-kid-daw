// LKA Campus: the app's VST3 hosting service. AGPLv3.
#include "PluginHost.h"
#include "CrashMarker.h"
#include "Vst3Insert.h"

namespace campus::plugins
{
PluginHost::PluginHost() : catalog (PluginCatalog::defaultCacheFile())
{
    current = this;
    catalog.load();
    lastCrash = CrashMarker::get().open (settingsFolder());
    catalog.onChanged = [this] { changed(); };
}

PluginHost::~PluginHost()
{
    scanner.reset();
    catalog.save();
    CrashMarker::get().close();
    if (current == this) current = nullptr;
}

juce::File PluginHost::settingsFolder() { return PluginCatalog::defaultCacheFile().getParentDirectory(); }

juce::File PluginHost::helperExe()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
   #if JUCE_WINDOWS
    return dir.getChildFile ("CampusScan.exe");
   #else
    return dir.getChildFile ("CampusScan");
   #endif
}

engine::ProcessorFactory PluginHost::factory (engine::ProcessorFactory builtins)
{
    return withVst3 (std::move (builtins), catalog, format);
}

int PluginHost::startScan()
{
    if (isScanning()) return progress.total - progress.done;
    const auto onDisk = PluginScanner::listFiles (catalog.searchPath());
    catalog.forgetMissing (onDisk);
    const auto todo = catalog.filesToScan (onDisk);
    std::vector<FileStamp> stamps;
    for (auto& s : onDisk)
        if (todo.contains (s.file)) stamps.push_back (s);
    if (stamps.empty())
    {
        catalog.setScannedOnce();
        catalog.save();
        changed();
        return 0;
    }
    scanner = std::make_unique<PluginScanner> (helperScanner (helperExe()), stamps);
    progress = { 0, (int) stamps.size(), {} };
    scanner->onProgress = [this] (int done, int total, const juce::String& f) { progress = { done, total, f }; changed(); };
    scanner->onFileScanned = [this] (const FileStamp& s, const ScanOutcome& o) { catalog.applyScan (s, o); };
    scanner->onFinished = [this] (bool skipped)
    {
        progress = { progress.total, progress.total, {} };
        if (! skipped) catalog.setScannedOnce();   // a skipped first scan carries on next launch
        catalog.save();
        juce::MessageManager::callAsync ([this] { scanner.reset(); changed(); });
    };
    scanner->start();
    changed();
    return (int) stamps.size();
}

void PluginHost::block (const juce::String& pluginName)
{
    for (auto& p : catalog.getPlugins())
        if (p.desc.name == pluginName)
        {
            ScanOutcome o;
            o.status = ScanOutcome::Status::crashed;
            o.detail = "crashed Campus twice";
            catalog.applyScan (FileStamp::of (juce::File (p.desc.fileOrIdentifier)), o);
            break;
        }
    catalog.save();
}

void PluginHost::changed()
{
    if (onChanged) onChanged();
}
} // namespace campus::plugins
