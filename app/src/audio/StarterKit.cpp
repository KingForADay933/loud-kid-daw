// LKA Campus: the starter kit. AGPLv3.
#include "StarterKit.h"
#include "Model.h"
#include "Schema.h"
#include <algorithm>
#include <set>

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

namespace
{
juce::CriticalSection songFolderLock;
juce::File& songFolderRef() { static juce::File f; return f; }
}

void setSongFolder (const juce::File& f)
{
    const juce::ScopedLock sl (songFolderLock);
    songFolderRef() = f;
}

juce::File resolve (const juce::String& fileRef)
{
    if (fileRef.startsWith ("song:"))
    {
        const juce::ScopedLock sl (songFolderLock);
        const auto dir = songFolderRef();
        return dir == juce::File() ? juce::File() : dir.getChildFile (fileRef.fromFirstOccurrenceOf ("song:", false, false));
    }
    if (fileRef.startsWith ("starter:"))
    {
        const auto dir = folder();
        return dir == juce::File() ? juce::File() : dir.getChildFile (fileRef.fromFirstOccurrenceOf ("starter:", false, false));
    }
    return juce::File::isAbsolutePath (fileRef) ? juce::File (fileRef) : juce::File();
}

std::vector<KitSound> sounds()
{
    struct Group { const char* prefix; const char* name; bool chromatic; int root; };
    static const Group groups[] {
        { "kick", "Kicks", false, 60 }, { "snare", "Snares", false, 60 }, { "clap", "Claps", false, 60 },
        { "hat", "Hats", false, 60 }, { "ohat", "Open hats", false, 60 }, { "perc", "Percussion", false, 60 },
        { "808", "808s", true, 36 }, { "keys", "Keys", true, 60 },
    };
    std::vector<KitSound> out;
    const auto dir = folder();
    if (dir == juce::File()) return out;
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*.wav");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() < b.getFileName(); });
    for (auto& g : groups)
        for (auto& f : files)
        {
            const auto name = f.getFileNameWithoutExtension();
            if (! name.startsWith (juce::String (g.prefix) + "-")) continue;
            auto label = name.replaceCharacter ('-', ' ');
            label = label.substring (0, 1).toUpperCase() + label.substring (1);
            out.push_back ({ f.getFileName(), g.name, label, g.chromatic, g.root });
        }
    return out;
}

namespace
{
int freeChannel (const juce::var& existingPads)
{
    std::set<int> used;
    if (auto* pads = existingPads.getDynamicObject())
        for (auto& p : pads->getProperties())
            used.insert ((int) p.value.getProperty ("midiChannel", 0));
    int ch = 2;
    while (ch < 16 && used.count (ch) > 0) ++ch;
    return ch;
}
} // namespace

juce::var padEntryFor (const juce::String& file, const juce::var& existingPads)
{
    const auto bare = file.fromLastOccurrenceOf (":", false, false).fromLastOccurrenceOf ("/", false, false);
    const bool is808 = bare.startsWith ("808"), isKeys = bare.startsWith ("keys");
    PadHints h;
    h.chromatic = is808 || isKeys;
    h.root = is808 ? 36 : 60;
    h.poly = isKeys;
    const auto ref = file.startsWith ("starter:") || file.startsWith ("song:") || juce::File::isAbsolutePath (file) ? file : "starter:" + file;
    return padEntryFor (ref, existingPads, h);
}

juce::var padEntryFor (const juce::String& fileRef, const juce::var& existingPads, const PadHints& h)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("file", fileRef);
    o->setProperty ("gainDb", padGainDb);
    if (h.source.isNotEmpty()) o->setProperty ("source", h.source);
    if (h.chromatic)
    {
        o->setProperty ("chromatic", true);
        o->setProperty ("root", juce::jlimit (0, 127, h.root));
        o->setProperty ("midiChannel", freeChannel (existingPads));
        o->setProperty ("voices", h.poly ? "poly" : "mono");
    }
    return juce::var (o);
}

juce::String nextFreePad (const Track& track)
{
    std::set<juce::String> used;
    for (auto& r : track.getRows()) used.insert (r.getTarget());
    if (auto* pads = track.getInstrument().getExtra().getProperty ("pads", {}).getDynamicObject())
        for (auto& p : pads->getProperties()) used.insert (p.name.toString());
    for (char bank = 'A'; bank <= 'D'; ++bank)
        for (int n = 1; n <= 16; ++n)
        {
            const auto pad = juce::String::charToString (bank) + juce::String (n);
            if (used.count (pad) == 0) return pad;
        }
    return {};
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
