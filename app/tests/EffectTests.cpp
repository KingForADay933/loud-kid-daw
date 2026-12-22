// LKA Campus: tests for Reverb and Delay as built-in effects (Spec 25). AGPLv3.
#include "BuiltinInserts.h"
#include "Editor.h"
#include "EffectEditor.h"
#include "MixerLogic.h"
#include "ModuleEffect.h"
#include "NewSong.h"
#include <cstdio>
#include <juce_audio_formats/juce_audio_formats.h>

using namespace campus;

const char* lkc::productSettingsName() { return "CampusEffectTests"; }

namespace
{
int checks = 0, failures = 0;
void expect (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok) { ++failures; std::printf ("  [FAIL] %s\n", what.toRawUTF8()); }
}
void section (const char* name) { std::printf ("%s\n", name); std::fflush (stdout); }

constexpr double rate = 48000.0;
constexpr int block = 256;

struct Rig
{
    explicit Rig (const char* type, juce::var params = {})
    {
        auto p = std::make_unique<ModuleEffect> (*findEffect (type));
        fx = p.get();
        fx->setPresetFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-effect-tests-none"));
        engine::InsertInfo info;
        info.type = type;
        info.params = params;
        auto& s = fx->getValueTreeState();
        insert = std::make_unique<PluginInsert> (std::move (p), s, info);
        insert->prepare (rate, block);
    }
    /** Runs a mono-in-both-channels signal through, playing from the song's start. */
    juce::AudioBuffer<float> run (const std::vector<float>& in, double bpm = 120.0, bool playing = true)
    {
        juce::AudioBuffer<float> out (2, (int) in.size());
        for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, in.data(), (int) in.size());
        for (int at = 0; at < out.getNumSamples(); at += block)
        {
            const int n = juce::jmin (block, out.getNumSamples() - at);
            float* ch[] { out.getWritePointer (0, at), out.getWritePointer (1, at) };
            engine::ProcessContext ctx;
            ctx.bpm = bpm;
            ctx.sampleRate = rate;
            ctx.playing = playing;
            ctx.position = at;
            insert->process (ch, 2, n, ctx);
        }
        return out;
    }
    float value (const char* name) const { return fx->getValueTreeState().getRawParameterValue (fx->id (name))->load(); }
    std::unique_ptr<PluginInsert> insert;
    ModuleEffect* fx = nullptr;
};

juce::var params (std::initializer_list<std::pair<const char*, double>> list)
{
    auto* o = new juce::DynamicObject();
    for (auto& [k, v] : list) o->setProperty (k, v);
    return juce::var (o);
}

std::vector<float> click (double seconds)
{
    std::vector<float> x ((size_t) (seconds * rate), 0.0f);
    for (int i = 0; i < 48; ++i) x[(size_t) i] = 0.5f * std::sin (0.13f * (float) i);
    return x;
}
std::vector<float> noise (double seconds)
{
    juce::Random r (7);
    std::vector<float> x ((size_t) (seconds * rate));
    for (auto& v : x) v = 0.2f * (r.nextFloat() * 2.0f - 1.0f);
    return x;
}

void wetOnly()
{
    section ("Wet only leaves just the effect, at full level");
    for (auto* type : { InsertType::reverb, InsertType::delay })
    {
        const juce::String t (type);
        const auto pre = juce::String (findEffect (type)->info.prefix);
        const auto in = noise (1.5);
        Rig wet (type, params ({ { (pre + "_wet_only").toRawUTF8(), 1.0 } }));
        const auto w = wet.run (in);
        // Mix at 100 % without Wet only is the voice plus the same effect.
        Rig full (type, params ({ { (pre + "_mix").toRawUTF8(), 100.0 } }));
        const auto f = full.run (in);
        float worst = 0.0f, loud = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 4800; i < w.getNumSamples(); ++i)
            {
                worst = juce::jmax (worst, std::abs (f.getSample (c, i) - in[(size_t) i] - w.getSample (c, i)));
                loud = juce::jmax (loud, std::abs (w.getSample (c, i)));
            }
        expect (loud > 0.01f, t + ": the effect is heard");
        expect (worst < 1.0e-4f, t + ": wet only + voice = the full mix, off by " + juce::String (worst));
        // Mix does nothing while Wet only is on (the sends set the level).
        Rig low (type, params ({ { (pre + "_wet_only").toRawUTF8(), 1.0 }, { (pre + "_mix").toRawUTF8(), 5.0 } }));
        const auto l = low.run (in);
        expect (std::abs (l.getRMSLevel (0, 24000, 24000) - w.getRMSLevel (0, 24000, 24000)) < 1.0e-5f, t + ": Mix is ignored");
        expect (wet.insert->latencySamples() == 0, t + ": no latency");
        // Silence in: nothing comes out until something goes in.
        Rig quiet (type, params ({ { (pre + "_wet_only").toRawUTF8(), 1.0 } }));
        expect (quiet.run (std::vector<float> (24000, 0.0f)).getMagnitude (0, 24000) < 1.0e-6f, t + ": silent on silence");
    }
}

void tempo()
{
    section ("Synced Delay follows the song's tempo");
    for (double bpm : { 90.0, 140.0 })
    {
        Rig d (InsertType::delay, params ({ { "dly_type", 1.0 }, { "dly_wet_only", 1.0 }, { "dly_throw", 0.0 }, { "dly_width", 0.0 } }));   // Width moves the left side ahead
        const auto out = d.run (click (1.5), bpm);
        int first = -1;
        for (int i = 0; i < out.getNumSamples() && first < 0; ++i)
            if (std::abs (out.getSample (0, i)) > 0.02f) first = i;
        const double wanted = 60.0 / bpm * rate;
        expect (first > 0 && std::abs (first - wanted) < 60.0, "a quarter note at " + juce::String (bpm) + " bpm: echo at " + juce::String (first) + ", wanted " + juce::String (wanted));
    }
}

void presets()
{
    section ("Presets, A/B and Compare");
    for (auto* type : { InsertType::reverb, InsertType::delay })
    {
        const juce::String t (type);
        Rig r (type);
        auto& fx = *r.fx;
        auto* mode = dynamic_cast<juce::AudioParameterChoice*> (fx.getValueTreeState().getParameter (fx.id ("type")));
        std::map<juce::String, int> perMode;
        for (auto p : fx.getPresets())
        {
            ++perMode[p.mode];
            fx.loadPreset (p);
            expect (mode->getCurrentChoiceName() == p.mode, t + " " + p.name + " is a " + p.mode + " preset");
            expect (fx.getPresetTitle() == p.name, t + " " + p.name + " shows its name, not " + fx.getPresetTitle());
        }
        expect (mode->choices.size() == 7, t + ": 7 modes");
        for (auto& m : mode->choices) expect (perMode[m] >= 2, t + " " + m + " has two presets or more");
    }

    const auto folder = juce::File::createTempFile ("presets");
    folder.deleteFile();
    Rig r (InsertType::reverb);
    auto& fx = *r.fx;
    fx.setPresetFolder (folder);
    fx.updatePresetTitle();
    expect (fx.getPresetTitle() == "Vocal Plate", "Reverb opens on Vocal Plate, got " + fx.getPresetTitle());

    auto set = [&] (const char* name, float v) { auto* p = fx.getValueTreeState().getParameter (fx.id (name)); p->setValueNotifyingHost (p->convertTo0to1 (v)); fx.updatePresetTitle(); };
    set ("decay", 4.0f);
    expect (fx.getPresetTitle() == "Vocal Plate (edited)", "a moved knob shows (edited)");
    fx.setComparing (true);
    expect (std::abs (r.value ("decay") - 4.0f) > 0.5f && fx.isComparing(), "Compare plays the preset");
    fx.setComparing (false);
    expect (std::abs (r.value ("decay") - 4.0f) < 0.02f, "and gives the edit back");
    fx.setSlot (1);
    expect (std::abs (r.value ("decay") - 4.0f) < 0.02f, "B starts as a copy of A");
    set ("decay", 1.0f);
    fx.setSlot (0);
    expect (std::abs (r.value ("decay") - 4.0f) < 0.02f, "A is back");
    fx.setSlot (1);
    expect (std::abs (r.value ("decay") - 1.0f) < 0.02f, "B is back");

    set ("wet_only", 1.0f);
    expect (fx.savePreset ("My Hall / 2").wasOk() && folder.getNumberOfChildFiles (juce::File::findFiles, "*.lkapreset") == 1, "saved as one file with a legal name");
    set ("decay", 7.0f);
    set ("wet_only", 0.0f);
    fx.loadPreset (ModuleEffect::Preset (fx.getPresets().back()));
    expect (std::abs (r.value ("decay") - 1.0f) < 0.02f, "loading it brings the sound back");
    expect (r.value ("wet_only") < 0.5f, "but never touches Wet only");
    expect (fx.savePreset ("  ").failed(), "an empty name is refused");
    // A preset from before a control existed, a wrong effect, and a broken file.
    folder.getChildFile ("Old.lkapreset").replaceWithText (R"({"format":"lka-preset","version":1,"effect":"lka.reverb","mode":"Hall","params":{"verb_type":1,"verb_decay":3,"verb_later":9,"verb_size":"x"}})");
    folder.getChildFile ("Echo.lkapreset").replaceWithText (R"({"format":"lka-preset","version":1,"effect":"lka.delay","params":{}})");
    folder.getChildFile ("Broken.lkapreset").replaceWithText ("{ nope");
    fx.refreshPresets();
    int mine = 0;
    for (auto p : fx.getPresets())
        if (p.file != juce::File())
        {
            ++mine;
            if (p.name == "Old") { fx.loadPreset (p); expect (std::abs (r.value ("decay") - 3.0f) < 0.02f && std::abs (r.value ("mix") - 20.0f) < 0.1f, "an old preset loads, the rest at defaults"); }
        }
    expect (mine == 2, "wrong and broken files are left out");
    folder.deleteRecursively();
}

/** Connects an effect to its insert in a song, as the mixer does. */
void connect (Rig& r, SongDocument& doc, const juce::String& trackId)
{
    r.insert->onUserChange = [&doc, trackId] (const juce::String& id, double v) { SongEditor (doc).setInsertParam (trackId, 0, id, v); };
    r.insert->onUserGesture = [&doc] (bool on) { if (on) doc.beginGesture ("Plug-in"); else doc.endGesture(); };
}

void songs()
{
    section ("New songs, FX buses and the vocal booth");
    auto doc = createNewSong();
    auto buses = doc->getSong().getFxBuses();
    expect (buses.size() == 2 && mixer::sendLabel (doc->getSong(), doc->getSong().getTracks().front().getStrip().getSends()[0]) == "A Reverb", "a new song has A Reverb and a second bus");
    const std::pair<const char*, const char*> wanted[] { { InsertType::reverb, "Vocal Plate" }, { InsertType::delay, "Quarter Throw" } };
    for (size_t i = 0; i < 2 && i < buses.size(); ++i)
    {
        const auto ins = buses[i].getStrip().getInsertInSlot (0);
        expect (ins.isValid() && ins.getType() == wanted[i].first, juce::String (wanted[i].first) + " is on its bus");
        Rig r (wanted[i].first, ins.getParams());
        r.fx->updatePresetTitle();
        expect (r.fx->getPresetTitle() == wanted[i].second, juce::String (wanted[i].second) + " is its sound, got " + r.fx->getPresetTitle());
        expect (r.value ("wet_only") > 0.5f, "wet only");
        expect (buses[i].getOutput() == doc->getSong().getMixBus().getId(), "into the mix bus");
    }
    for (auto& s : doc->getSong().getTracks().front().getStrip().getSends()) expect (s.getLevelDb() <= -100.0, "sends start at -inf");

    BoothOptions o;
    o.name = "Vocal 1";
    const auto vocal = SongEditor (*doc).addVocalBooth (o);
    auto sends = doc->getSong().findTrack (vocal).getStrip().getSends();
    expect (sends.size() == 2 && std::abs (sends[0].getLevelDb() + 18.0) < 0.01 && sends[1].getLevelDb() <= -100.0, "a new vocal sends -18 dB to A Reverb and nothing to B Delay");

    juce::StringArray order;
    for (auto& t : mixer::stripOrder (doc->getSong()).scrolling) order.add (t.getName());
    expect (order.joinIntoString (", ") == "Kit, Vocal 1, Reverb, Delay", "new tracks go before the effects: " + order.joinIntoString (", "));

    NewSongOptions bare;
    bare.withLkaChain = false;
    auto plain = createNewSong (bare);
    expect (plain->getSong().getFxBuses().empty(), "no FX buses without the LKA chain");
    const auto id = mixer::addFxBus (*plain);
    expect (plain->getSong().findTrack (id).getStrip().getInsertInSlot (0).getType() == InsertType::reverb, "+ FX bus brings Reverb");
    plain->getUndoManager().undo();
    expect (plain->getSong().getFxBuses().empty(), "one undo takes it away");

    // On a vocal's own strip the voice has to pass.
    const auto lead = SongEditor (*plain).addTrack (TrackType::audio, "Lead");
    SongEditor (*plain).setInsert (lead, 0, InsertType::reverb);
    Rig r (InsertType::reverb, plain->getSong().findTrack (lead).getStrip().getInsertInSlot (0).getParams());
    expect (r.value ("wet_only") < 0.5f, "not wet only on a track");

    // A preset is one undo step.
    connect (r, *plain, lead);
    auto decay = [&] { return plain->getSong().findTrack (lead).getStrip().getInsertInSlot (0).getParams()["verb_decay"]; };
    for (auto p : r.fx->getPresets()) if (p.name == "Long Plate") r.fx->loadPreset (p);
    expect (! decay().isVoid(), "loading a preset writes to the song");
    plain->getUndoManager().undo();
    expect (decay().isVoid() && plain->getSong().findTrack (lead).getStrip().getInsertInSlot (0).isValid(), "one undo takes the whole preset back");
    expect (r.insert->defaultValue ("verb_decay").has_value() && ! r.insert->defaultValue ("nope").has_value(), "undo can find a control's default");
}

void windowTests()
{
    section ("The window");
    for (auto* type : { InsertType::reverb, InsertType::delay })
    {
        const juce::String t (type);
        Rig r (type);
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.insert->getAudioProcessor().createEditorAndMakeActive());
        auto* shell = dynamic_cast<EffectEditor*> (ed.get());
        expect (shell != nullptr && ! r.fx->advancedView, t + " opens in Simple");
        if (shell == nullptr) continue;
        auto look = [&] (int wanted)
        {
            int knobs = 0, buttons = 0;
            for (auto* c : shell->getChildren())
            {
                if (! c->isVisible()) continue;
                expect (shell->getLocalBounds().contains (c->getBounds()) && ! c->getBounds().isEmpty(), t + ": everything fits in the window");
                for (auto* other : shell->getChildren())
                    if (other != c && other->isVisible()) expect (! other->getBounds().intersects (c->getBounds()), t + ": nothing overlaps");
                if (auto* p = dynamic_cast<lkc::ParamControl*> (c)) { ++knobs; juce::ignoreUnused (p); }
                if (auto* tip = dynamic_cast<juce::SettableTooltipClient*> (c); tip != nullptr && dynamic_cast<juce::Button*> (c) != nullptr) { ++buttons; expect (tip->getTooltip().isNotEmpty(), t + ": every button has a tip"); }
            }
            expect (knobs == wanted, t + ": " + juce::String (wanted) + " controls, got " + juce::String (knobs));
            expect (buttons >= 14, t + ": mode buttons show");
        };
        look (5);
        const int simple = shell->getHeight();
        shell->setAdvanced (true);
        look ((int) findEffect (type)->advanced.size());
        expect (shell->getHeight() > simple, t + ": Advanced is taller");
        bool bypassed = false;
        shell->isBypassed = [&] { return bypassed; };
        shell->setBypassed = [&] (bool b) { bypassed = b; };
        for (auto* c : shell->getChildren())
            if (auto* b = dynamic_cast<juce::ToggleButton*> (c); b != nullptr && b->getButtonText() == "On") b->onClick();
        expect (bypassed, t + ": the On switch bypasses the slot");
        // Every parameter the effect has can be reached in Advanced.
        for (auto* p : r.fx->getParameters())
            if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                const auto name = q->getParameterID().fromFirstOccurrenceOf ("_", false, false);
                if (name == "type" || name == "bypass" || name == "wet_only") continue;
                bool found = false;
                for (auto* n : findEffect (type)->advanced) found = found || name == n;
                expect (found, t + ": " + name + " is in Advanced");
            }
    }
}

void cost()
{
    section ("Processing cost");
    for (auto* type : { InsertType::reverb, InsertType::delay })
        for (int mode = 0; mode < 7; ++mode)
        {
            Rig r (type, params ({ { (juce::String (findEffect (type)->info.prefix) + "_type").toRawUTF8(), (double) mode } }));
            const auto in = noise (4.0);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto out = r.run (in);
            const double load = (juce::Time::getMillisecondCounterHiRes() - t0) / 40.0;
            std::printf ("  %s mode %d: %.2f %% of one core\n", type, mode, load);
            expect (load < 25.0, juce::String (type) + " mode " + juce::String (mode) + " is affordable");
            expect (std::isfinite (out.getRMSLevel (0, 0, out.getNumSamples())), "finite");
        }
}

/** --process in.wav out.wav lka.reverb|lka.delay "preset name" bpm mix: for listening clips. */
int processFile (const juce::StringArray& a)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (new juce::FileInputStream (juce::File (a[0])), true));
    if (reader == nullptr || findEffect (a[2]) == nullptr) { std::printf ("Can't read %s\n", a[0].toRawUTF8()); return 1; }
    juce::AudioBuffer<float> in (1, (int) reader->lengthInSamples);
    reader->read (&in, 0, in.getNumSamples(), 0, true, false);
    Rig r (a[2].toRawUTF8());
    bool found = false;
    for (auto p : r.fx->getPresets())
        if (p.name == a[3]) { found = true; p.values["mix"] = a[5].getFloatValue(); r.fx->loadPreset (p); }
    if (! found) { std::printf ("No preset called %s\n", a[3].toRawUTF8()); return 1; }
    const auto out = r.run ({ in.getReadPointer (0), in.getReadPointer (0) + in.getNumSamples() }, a[4].getDoubleValue());
    juce::File f (a[1]);
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr) return 1;
    return writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()) ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 8 && juce::String (argv[1]) == "--process")
        return processFile (juce::StringArray (argv + 2, 6));
    wetOnly();
    tempo();
    presets();
    songs();
    windowTests();
    cost();
    std::printf ("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
