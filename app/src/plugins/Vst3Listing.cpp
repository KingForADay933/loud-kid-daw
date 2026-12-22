// LKA Campus: lists what is inside a VST3 file. AGPLv3.
//
// Uses JUCE's internal VST3 header, the way JUCE's own second VST3 module does, so the ids are
// exactly the ones JUCE looks for when it later loads the plug-in (and the ones songs store).
// JUCE compiles the VST3 SDK sources in its own module; this file needs only the declarations.
#define JUCE_CORE_INCLUDE_NATIVE_HEADERS 1
#define JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY 1
#include "Vst3Listing.h"
#include <set>
#include <juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h>

namespace juce
{
/** DescriptionLister::findDescriptionsSlow without creating any component. Channel counts stay 0,
    as they do for files that come with a moduleinfo.json. */
static std::vector<PluginDescription> campusListShell (IPluginFactory& factory, const File& file)
{
    std::vector<PluginDescription> result;
    std::set<String> names;
    PFactoryInfo factoryInfo {};
    factory.getFactoryInfo (&factoryInfo);
    const auto company = toString (factoryInfo.vendor).trim();
    VSTComSmartPtr<IPluginFactory2> pf2;
    VSTComSmartPtr<IPluginFactory3> pf3;
    pf2.loadFrom (&factory);
    pf3.loadFrom (&factory);

    const auto numClasses = factory.countClasses();
    for (Steinberg::int32 i = 0; i < numClasses; ++i)
    {
        PClassInfo info {};
        if (factory.getClassInfo (i, &info) != kResultOk || std::strcmp (info.category, kVstAudioEffectClass) != 0)
            continue;
        const String name (toString (info.name).trim());
        if (! names.insert (name.toLowerCase()).second)
            continue;   // JUCE keeps the first of a name too

        PClassInfo2 info2 {};
        PClassInfoW infoW {};
        const bool has2 = pf2 != nullptr && pf2->getClassInfo2 (i, &info2) == kResultOk;
        const bool hasW = pf3 != nullptr && pf3->getClassInfoUnicode (i, &infoW) == kResultOk;
        PluginDescription d;
        createPluginDescription (d, file, company, name, info, has2 ? &info2 : nullptr, hasW ? &infoW : nullptr, 0, 0);
        if (d.uniqueId != 0)
            result.push_back (d);
    }
    return result;
}

static int campusCountPlugins (IPluginFactory& factory)
{
    int n = 0;
    const auto numClasses = factory.countClasses();
    for (Steinberg::int32 i = 0; i < numClasses; ++i)
    {
        PClassInfo info {};
        if (factory.getClassInfo (i, &info) == kResultOk && std::strcmp (info.category, kVstAudioEffectClass) == 0)
            ++n;
    }
    return n;
}
} // namespace juce

namespace campus::plugins
{
std::vector<juce::PluginDescription> listVst3 (const juce::String& path)
{
    using namespace juce;
    VST3PluginFormatHeadless format;
    std::vector<PluginDescription> out;
    if (! format.fileMightContainThisPluginType (path))
        return out;
    if (auto fast = DescriptionLister::findDescriptionsFast (File (path)); ! fast.empty())
        return fast;

    for (const auto& file : getLibraryPaths (format, path))
    {
        const auto handle = RefCountedDllHandle::getHandle (file);
        if (handle == nullptr) continue;
        const auto factory = handle->getPluginFactory();
        if (factory == nullptr) continue;

        std::vector<PluginDescription> found;
        if (campusCountPlugins (*factory) > shellThreshold
            || File (file).getFileName().startsWithIgnoreCase ("WaveShell"))
        {
            found = campusListShell (*factory, File (file));
        }
        else
        {
            VSTComSmartPtr host { new VST3HostContextHeadless(), IncrementRef::no };
            found = DescriptionLister::findDescriptionsSlow (*host, *factory, File (file));
        }
        out.insert (out.end(), found.begin(), found.end());
    }
    return out;
}
} // namespace campus::plugins
