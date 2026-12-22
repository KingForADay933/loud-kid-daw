// A VST3 shell for Campus's plug-in tests (Spec 11): one file holding 300 plug-ins, like Waves'
// WaveShell, where starting any one of them takes a quarter of a second. Listing it by starting
// every plug-in takes over a minute. Never shipped. AGPLv3.
#define INIT_CLASS_IID   // this file defines the interface ids it uses
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/base/ustring.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace Steinberg;

namespace
{
constexpr int32 numPlugins = 300;

class ShellFactory final : public IPluginFactory3
{
public:
    tresult PLUGIN_API queryInterface (const TUID id, void** obj) override
    {
        for (auto& known : { FUnknown_iid, IPluginFactory_iid, IPluginFactory2_iid, IPluginFactory3_iid })
            if (FUnknownPrivate::iidEqual (id, known)) { *obj = static_cast<IPluginFactory3*> (this); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }    // a static object
    uint32 PLUGIN_API release() override { return 1; }

    tresult PLUGIN_API getFactoryInfo (PFactoryInfo* info) override
    {
        *info = PFactoryInfo ("Campus Shell", "", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    // The last class is a controller, which must not be listed.
    int32 PLUGIN_API countClasses() override { return numPlugins + 1; }

    tresult PLUGIN_API getClassInfo (int32 i, PClassInfo* info) override
    {
        PClassInfo2 two;
        const auto r = getClassInfo2 (i, &two);
        *info = PClassInfo (two.cid, two.cardinality, two.category, two.name);
        return r;
    }
    tresult PLUGIN_API getClassInfo2 (int32 i, PClassInfo2* info) override
    {
        if (i < 0 || i >= countClasses()) return kInvalidArgument;
        TUID id;
        name (i);
        makeId (i, id);
        *info = PClassInfo2 (id, PClassInfo::kManyInstances, i < numPlugins ? "Audio Module Class" : "Component Controller Class",
                             text, 0, i == 0 ? "Instrument|Synth" : "Fx|EQ", "", "1.2.3", "VST 3.7");
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfoUnicode (int32 i, PClassInfoW* info) override
    {
        PClassInfo2 two;
        const auto r = getClassInfo2 (i, &two);
        if (r == kResultOk) info->fromAscii (two);
        return r;
    }
    tresult PLUGIN_API createInstance (FIDString, FIDString, void** obj) override
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (250));
        *obj = nullptr;
        return kNoInterface;
    }
    tresult PLUGIN_API setHostContext (FUnknown*) override { return kResultOk; }

private:
    void name (int32 i) { std::snprintf (text, sizeof (text), "Shell Plug-in %03d", (int) i); }
    static void makeId (int32 i, TUID id)
    {
        std::memset (id, 0x5a, sizeof (TUID));
        id[14] = (char) (i >> 8);
        id[15] = (char) (i & 0xff);
    }
    char text[64] {};
};
} // namespace

extern "C" SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory()
{
    static ShellFactory factory;
    return &factory;
}
