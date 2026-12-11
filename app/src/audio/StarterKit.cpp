// LKA Campus: the starter kit. AGPLv3.
#include "StarterKit.h"
#include "Model.h"
#include "Schema.h"

namespace campus::kit
{
const std::vector<PadSound>& defaultPads()
{
    static const std::vector<PadSound> pads {
        { "A1", "kick-1-trap-punch.wav" },
        { "A2", "snare-1-boombap-fat.wav" },
        { "A3", "clap-1-trap-stack.wav" },
        { "A4", "hat-1-trap-tight.wav" },
        { "A5", "ohat-1-boombap.wav" },
        { "A6", "perc-1-boombap-rim.wav" },
        { "A7", "808-1-short.wav",       true, 36, 2, false },   // C2, mono with slide
        { "A8", "keys-1-boombap-ep.wav", true, 60, 3, true },    // C4, chords
    };
    return pads;
}

juce::File folder()
{
    auto looksRight = [] (const juce::File& f) { return f.getChildFile (defaultPads().front().file).existsAsFile(); };

    const auto env = juce::SystemStats::getEnvironmentVariable ("CAMPUS_STARTER_KIT", {});
    if (env.isNotEmpty() && looksRight (juce::File (env)))
        return juce::File (env);

    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (auto dir = exe.getParentDirectory(); dir.exists() && ! dir.isRoot(); dir = dir.getParentDirectory())
    {
        if (looksRight (dir.getChildFile ("StarterKit"))) return dir.getChildFile ("StarterKit");
        if (dir.getFileName() == "Contents") continue;   // macOS bundles: Campus.app/Contents/MacOS
        break;
    }
#ifdef CAMPUS_STARTER_KIT_SOURCE
    if (looksRight (juce::File (CAMPUS_STARTER_KIT_SOURCE)))
        return juce::File (CAMPUS_STARTER_KIT_SOURCE);
#endif
    return {};
}

juce::File resolve (const juce::String& fileRef)
{
    if (fileRef.startsWith ("starter:"))
    {
        const auto dir = folder();
        return dir == juce::File() ? juce::File() : dir.getChildFile (fileRef.fromFirstOccurrenceOf ("starter:", false, false));
    }
    return juce::File::isAbsolutePath (fileRef) ? juce::File (fileRef) : juce::File();
}

void fillEmptyKits (SongDocument& doc)
{
    const bool wasDirty = doc.isDirty();
    bool changed = false;
    for (auto& t : doc.getSong().getTracks())
    {
        if (t.getType() != TrackType::instrument) continue;
        auto inst = t.getInstrument();
        if (! inst.isValid() || inst.getType() != InsertType::talentShow) continue;
        const auto extra = inst.getExtra();
        if (extra.getProperty ("pads", {}).getDynamicObject() != nullptr) continue;

        auto* pads = new juce::DynamicObject();
        for (auto& p : defaultPads())
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("file", juce::String ("starter:") + p.file);
            o->setProperty ("gainDb", padGainDb);
            if (p.chromatic)
            {
                o->setProperty ("chromatic", true);
                o->setProperty ("root", p.root);
                o->setProperty ("midiChannel", p.midiChannel);
                o->setProperty ("voices", p.poly ? "poly" : "mono");
            }
            pads->setProperty (p.pad, juce::var (o));
        }
        auto* e = new juce::DynamicObject();
        if (auto* old = extra.getDynamicObject())
            for (auto& prop : old->getProperties())
                e->setProperty (prop.name, prop.value);
        e->setProperty ("kit", "starter");
        e->setProperty ("pads", juce::var (pads));
        inst.state.setProperty (P::extra, juce::var (e), nullptr);
        changed = true;
    }
    if (changed && ! wasDirty)
        doc.markSaved();
}
} // namespace campus::kit
