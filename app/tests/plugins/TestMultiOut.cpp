// VST3 instruments with many stereo outputs for Campus's plug-in tests (Spec 11): 9 outputs, like
// Omnisphere, and 40, like a big sampler. As Omnisphere 2.8.5 does, they write to every output on
// every block, switched on or not, so a host that gives an output no memory crashes here too.
// Written on the bare VST3 interfaces, because JUCE's own wrapper hides the problem. Never
// shipped. AGPLv3.
//
// Output 1 is a steady 0.25 and every other output 0.9, so a leak into output 1 shows.
#define INIT_CLASS_IID   // this file defines the interface ids it uses
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <atomic>
#include <cstring>

using namespace Steinberg;

namespace
{
constexpr int32 busCounts[] { 9, 40 };
constexpr const char* names[] { "Campus Test 9 Outs", "Campus Test 40 Outs" };
constexpr int32 numPlugins = 2;

class MultiOut final : public Vst::IComponent, public Vst::IAudioProcessor, public Vst::IEditController
{
public:
    explicit MultiOut (int32 buses) : numBuses (buses) {}
    virtual ~MultiOut() = default;

    tresult PLUGIN_API queryInterface (const TUID id, void** obj) override
    {
        auto is = [&] (const TUID known) { return FUnknownPrivate::iidEqual (id, known); };
        if (is (FUnknown_iid) || is (IPluginBase_iid) || is (Vst::IComponent_iid)) *obj = static_cast<Vst::IComponent*> (this);
        else if (is (Vst::IAudioProcessor_iid)) *obj = static_cast<Vst::IAudioProcessor*> (this);
        else if (is (Vst::IEditController_iid)) *obj = static_cast<Vst::IEditController*> (this);
        else { *obj = nullptr; return kNoInterface; }
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { const auto left = --refs; if (left == 0) delete this; return left; }

    // IPluginBase, IComponent
    tresult PLUGIN_API initialize (FUnknown*) override { return kResultOk; }
    tresult PLUGIN_API terminate() override { return kResultOk; }
    tresult PLUGIN_API getControllerClassId (TUID) override { return kNotImplemented; }   // this object is the controller
    tresult PLUGIN_API setIoMode (Vst::IoMode) override { return kNotImplemented; }
    int32 PLUGIN_API getBusCount (Vst::MediaType type, Vst::BusDirection dir) override
    {
        if (type == Vst::kAudio) return dir == Vst::kOutput ? numBuses : 0;
        return dir == Vst::kInput ? 1 : 0;
    }
    tresult PLUGIN_API getBusInfo (Vst::MediaType type, Vst::BusDirection dir, int32 i, Vst::BusInfo& info) override
    {
        if (i < 0 || i >= getBusCount (type, dir)) return kInvalidArgument;
        info.mediaType = type;
        info.direction = dir;
        info.channelCount = type == Vst::kAudio ? 2 : 16;
        info.busType = i == 0 ? Vst::kMain : Vst::kAux;
        info.flags = i == 0 ? (uint32) Vst::BusInfo::kDefaultActive : 0;
        std::memset (info.name, 0, sizeof (info.name));
        info.name[0] = 'B';
        return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo (Vst::RoutingInfo&, Vst::RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus (Vst::MediaType type, Vst::BusDirection dir, int32 i, TBool) override
    {
        return i >= 0 && i < getBusCount (type, dir) ? kResultOk : kInvalidArgument;
    }
    tresult PLUGIN_API setActive (TBool) override { return kResultOk; }
    tresult PLUGIN_API setState (IBStream*) override { return kResultOk; }   // the component's and the controller's
    tresult PLUGIN_API getState (IBStream*) override { return kResultOk; }

    // IAudioProcessor
    tresult PLUGIN_API setBusArrangements (Vst::SpeakerArrangement*, int32 numIns, Vst::SpeakerArrangement* outs, int32 numOuts) override
    {
        if (numIns != 0 || numOuts != numBuses) return kResultFalse;
        for (int32 i = 0; i < numOuts; ++i)
            if (outs[i] != Vst::SpeakerArr::kStereo) return kResultFalse;
        return kResultTrue;
    }
    tresult PLUGIN_API getBusArrangement (Vst::BusDirection dir, int32 i, Vst::SpeakerArrangement& arr) override
    {
        if (dir != Vst::kOutput || i < 0 || i >= numBuses) return kInvalidArgument;
        arr = Vst::SpeakerArr::kStereo;
        return kResultTrue;
    }
    tresult PLUGIN_API canProcessSampleSize (int32 size) override { return size == Vst::kSample32 ? kResultTrue : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return 0; }
    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup&) override { return kResultOk; }
    tresult PLUGIN_API setProcessing (TBool) override { return kResultOk; }
    tresult PLUGIN_API process (Vst::ProcessData& data) override
    {
        for (int32 b = 0; b < data.numOutputs; ++b)
            for (int32 c = 0; c < data.outputs[b].numChannels; ++c)
                for (int32 i = 0; i < data.numSamples; ++i)
                    data.outputs[b].channelBuffers32[c][i] = b == 0 ? 0.25f : 0.9f;   // no null check, on purpose
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override { return 0; }

    // IEditController: no parameters, no window
    tresult PLUGIN_API setComponentState (IBStream*) override { return kResultOk; }
    int32 PLUGIN_API getParameterCount() override { return 0; }
    tresult PLUGIN_API getParameterInfo (int32, Vst::ParameterInfo&) override { return kInvalidArgument; }
    tresult PLUGIN_API getParamStringByValue (Vst::ParamID, Vst::ParamValue, Vst::String128) override { return kInvalidArgument; }
    tresult PLUGIN_API getParamValueByString (Vst::ParamID, Vst::TChar*, Vst::ParamValue&) override { return kInvalidArgument; }
    Vst::ParamValue PLUGIN_API normalizedParamToPlain (Vst::ParamID, Vst::ParamValue v) override { return v; }
    Vst::ParamValue PLUGIN_API plainParamToNormalized (Vst::ParamID, Vst::ParamValue v) override { return v; }
    Vst::ParamValue PLUGIN_API getParamNormalized (Vst::ParamID) override { return 0.0; }
    tresult PLUGIN_API setParamNormalized (Vst::ParamID, Vst::ParamValue) override { return kInvalidArgument; }
    tresult PLUGIN_API setComponentHandler (Vst::IComponentHandler*) override { return kResultOk; }
    IPlugView* PLUGIN_API createView (FIDString) override { return nullptr; }

private:
    const int32 numBuses;
    std::atomic<uint32> refs { 1 };
};

class Factory final : public IPluginFactory2
{
public:
    tresult PLUGIN_API queryInterface (const TUID id, void** obj) override
    {
        for (auto& known : { FUnknown_iid, IPluginFactory_iid, IPluginFactory2_iid })
            if (FUnknownPrivate::iidEqual (id, known)) { *obj = static_cast<IPluginFactory2*> (this); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }    // a static object
    uint32 PLUGIN_API release() override { return 1; }

    tresult PLUGIN_API getFactoryInfo (PFactoryInfo* info) override
    {
        *info = PFactoryInfo ("Campus Tests", "", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return numPlugins; }
    tresult PLUGIN_API getClassInfo (int32 i, PClassInfo* info) override
    {
        PClassInfo2 two;
        const auto r = getClassInfo2 (i, &two);
        if (r == kResultOk) *info = PClassInfo (two.cid, two.cardinality, two.category, two.name);
        return r;
    }
    tresult PLUGIN_API getClassInfo2 (int32 i, PClassInfo2* info) override
    {
        if (i < 0 || i >= numPlugins) return kInvalidArgument;
        TUID id;
        makeId (i, id);
        *info = PClassInfo2 (id, PClassInfo::kManyInstances, "Audio Module Class", names[i], 0, "Instrument|Synth", "", "1.0.0", "VST 3.7");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance (FIDString cid, FIDString iid, void** obj) override
    {
        *obj = nullptr;
        for (int32 i = 0; i < numPlugins; ++i)
        {
            TUID id;
            makeId (i, id);
            if (std::memcmp (cid, id, sizeof (TUID)) != 0) continue;
            auto* made = new MultiOut (busCounts[i]);
            const auto r = made->queryInterface (iid, obj);
            made->release();
            return r;
        }
        return kNoInterface;
    }

private:
    static void makeId (int32 i, TUID id)
    {
        std::memset (id, 0x4d, sizeof (TUID));
        id[15] = (char) i;
    }
};
} // namespace

extern "C" SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory()
{
    static Factory factory;
    return &factory;
}

#if defined (__linux__)
extern "C" SMTG_EXPORT_SYMBOL bool ModuleEntry (void*) { return true; }
extern "C" SMTG_EXPORT_SYMBOL bool ModuleExit() { return true; }
#endif
