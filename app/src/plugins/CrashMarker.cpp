// LKA Campus: the plug-in crash marker. AGPLv3.
#include "CrashMarker.h"

namespace campus::plugins
{
CrashMarker& CrashMarker::get()
{
    static CrashMarker marker;
    return marker;
}

juce::String CrashMarker::open (const juce::File& folder)
{
    const juce::ScopedLock sl (lock);
    folder.createDirectory();
    markerFile = folder.getChildFile ("plugin-running.bin");
    namesFile = folder.getChildFile ("plugin-running.txt");
    countsFile = folder.getChildFile ("plugin-crashes.json");

    juce::String crashedIn;
    lastDiedLoading = false;
    if (markerFile.existsAsFile())
    {
        juce::MemoryBlock bytes;
        markerFile.loadFileAsData (bytes);
        int32_t numbers[2] {};   // playing, loading
        if (bytes.getSize() >= sizeof (numbers))
            std::memcpy (numbers, bytes.getData(), sizeof (numbers));
        lastDiedLoading = numbers[1] > 0;
        const auto number = lastDiedLoading ? numbers[1] : numbers[0];
        juce::StringArray lastNames;
        lastNames.addLines (namesFile.loadFileAsString());
        if (number > 0 && number <= lastNames.size())
            crashedIn = lastNames[number - 1];
    }
    if (crashedIn.isNotEmpty())
    {
        auto counts = juce::JSON::parse (countsFile);
        if (! counts.isObject()) counts = juce::var (new juce::DynamicObject());
        counts.getDynamicObject()->setProperty (crashedIn, (int) counts[juce::Identifier (crashedIn)] + 1);
        countsFile.replaceWithText (juce::JSON::toString (counts));
    }

    // A fresh marker for this run: 4 KB of zeros, mapped for writing.
    slot = nullptr;
    mapped.reset();
    names.clear();
    namesFile.replaceWithText ({});
    juce::MemoryBlock zeros (4096, true);
    markerFile.replaceWithData (zeros.getData(), zeros.getSize());
    mapped = std::make_unique<juce::MemoryMappedFile> (markerFile, juce::MemoryMappedFile::readWrite);
    if (mapped->getData() != nullptr && mapped->getSize() >= 2 * sizeof (int32_t))
        slot = reinterpret_cast<std::atomic<int32_t>*> (mapped->getData());
    return crashedIn;
}

void CrashMarker::close()
{
    const juce::ScopedLock sl (lock);
    slot = nullptr;
    mapped.reset();
    markerFile.deleteFile();
    namesFile.deleteFile();
}

int CrashMarker::registerName (const juce::String& name)
{
    const juce::ScopedLock sl (lock);
    if (const int i = names.indexOf (name); i >= 0) return i + 1;
    names.add (name);
    if (namesFile != juce::File())
        namesFile.replaceWithText (names.joinIntoString ("\n"));
    return names.size();
}

int CrashMarker::crashCount (const juce::String& name) const
{
    if (countsFile == juce::File()) return 0;
    return (int) juce::JSON::parse (countsFile)[juce::Identifier (name)];
}
} // namespace campus::plugins
