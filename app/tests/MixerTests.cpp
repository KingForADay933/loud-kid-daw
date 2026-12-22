// LKA Campus mixer tests (Spec 10): fader scale, labels, strip order, routes offered by the
// routing view, cables, the routing-view commands and Duck (the sidechain compressor). AGPLv3.
#include "Ducker.h"
#include "MixerLogic.h"
#include "PluginWindowLogic.h"
#include "SlowPluginWatch.h"
#include "../src/ui/Keymap.h"
#include "NewSong.h"
#include <cmath>
#include <cstdio>

using namespace campus;
using namespace campus::mixer;

namespace
{
int* checksPtr = nullptr;
int* failuresPtr = nullptr;

void expect (bool ok, const juce::String& what)
{
    ++*checksPtr;
    if (! ok)
    {
        ++*failuresPtr;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

bool near (double a, double b, double tol = 1.0e-9) { return std::abs (a - b) < tol; }

bool hasTrack (const std::vector<Track>& v, const juce::String& id)
{
    for (auto& t : v) if (t.getId() == id) return true;
    return false;
}

void testScale()
{
    std::printf ("Mixer: fader scale and labels\n");
    expect (near (dbToFaderPos (0.0), 0.8), "0 dB sits at 0.8 of the travel");
    expect (near (dbToFaderPos (6.0), 1.0), "+6 dB at the top");
    expect (near (dbToFaderPos (-std::numeric_limits<double>::infinity()), 0.0), "-inf at the bottom");
    expect (std::isinf (faderPosToDb (0.0)), "bottom is -inf");
    expect (near (faderPosToDb (1.0), 6.0), "top is +6 dB");
    for (double db : { -48.0, -12.0, -6.5, -0.1, 0.0, 2.5, 6.0 })
        expect (near (faderPosToDb (dbToFaderPos (db)), db, 1.0e-9), "round trip " + juce::String (db));
    expect (faderPosToDb (1.5) <= 6.0, "never above +6 dB");
    expect (formatDb (-std::numeric_limits<double>::infinity()) == "-inf", "-inf text");
    expect (formatDb (0.02) == "0.0", "0.0 text");
    expect (formatDb (1.46) == "+1.5", "+1.5 text");
    expect (formatDb (-12.34) == "-12.3", "-12.3 text");
    expect (panText (0.0) == "C" && panText (-0.36) == "L18" && panText (1.0) == "R50", "pan text");
}

void testStripsAndRoutes()
{
    std::printf ("Mixer: strips, routes, cables\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    // A new song comes with A Reverb and B Delay (Spec 25; EffectTests). Start without them here.
    expect (doc->getSong().getFxBuses().size() == 2, "a new song has two FX buses");
    for (auto& b : doc->getSong().getFxBuses()) ed.deleteTrack (b.getId());
    auto kit = doc->getSong().getTracks().front().getId();
    auto vox = ed.addTrack (TrackType::vocal, "Vox");
    auto bass = ed.addTrack (TrackType::instrument, "808");

    auto order = stripOrder (doc->getSong());
    expect (order.pinned.size() == 2 && order.pinned[0].getBusKind() == BusKind::mix
            && order.pinned[1].getType() == TrackType::master, "mix bus then master are pinned");
    expect (order.scrolling.size() == 3 && order.scrolling[0].getId() == kit, "tracks scroll, in song order");

    // LKA chain by default (Spec 10).
    auto song = doc->getSong();
    expect (song.getMixBus().getStrip().getInsertInSlot (0).getType() == InsertType::assembly, "Assembly on the mix bus");
    expect (song.getMaster().getStrip().getInsertInSlot (0).getType() == InsertType::honorRoll, "Honor Roll on the master");
    expect (song.findTrack (vox).getStrip().getInsertInSlot (0).getType() == InsertType::vstrip, "VStrip on vocals");
    expect (isSoloSafe (song.getMixBus()) && isSoloSafe (song.getMaster()) && ! isSoloSafe (song.findTrack (vox)), "solo-safe strips");
    expect (! isDeletable (song.getMaster()) && ! isDeletable (song.getMixBus()), "mix bus and master stay");
    expect (outputLabel (song, song.findTrack (vox)) == "Mix bus", "vocal output label");
    expect (outputLabel (song, song.getMixBus()) == "Master", "mix bus output label");
    expect (outputLabel (song, song.getMaster()) == "Main outs 1-2", "master output label");

    // FX bus: a send knob on every strip at -inf (S1), lettered A.
    const auto verb = addFxBus (*doc);
    song = doc->getSong();
    expect (song.findTrack (verb).getName() == "Reverb" && song.findTrack (verb).getBusKind() == BusKind::fx, "first FX bus is Reverb");
    bool allHaveKnob = true;
    for (auto id : { kit, vox, bass })
    {
        auto sends = song.findTrack (id).getStrip().getSends();
        allHaveKnob = allHaveKnob && sends.size() == 1 && sends[0].getTarget() == verb && std::isinf (sends[0].getLevelDb());
        if (! sends.empty()) expect (sendLabel (song, sends[0]) == "A Reverb", "send label A Reverb");
    }
    expect (allHaveKnob, "every strip gets a -inf send to the FX bus");
    expect (song.getMixBus().getStrip().getSends().empty(), "the mix bus gets no send");
    const auto delay = addFxBus (*doc);
    expect (doc->getSong().findTrack (delay).getName() == "Delay" && fxLetter (doc->getSong(), delay) == "B", "second FX bus is B Delay");
    const auto bus = addPlainBus (*doc);
    expect (doc->getSong().findTrack (bus).getName() == "Bus 1", "plain bus name");

    // Arrows: buses the strip does not feed yet; never the master, never its own output.
    song = doc->getSong();
    auto arrows = arrowTargets (song, vox);
    expect (hasTrack (arrows, bus), "arrow on a plain bus");
    expect (! hasTrack (arrows, verb), "no arrow on an FX bus it already has a knob for");
    expect (! hasTrack (arrows, song.getMixBus().getId()), "no arrow on its own output");
    expect (! hasTrack (arrows, song.getMaster().getId()), "no arrow on the master");
    expect (! hasTrack (arrows, bass), "tracks take no sends");

    // Click an arrow: a send at 0 dB, one undo step.
    const auto sid = addSendAt0dB (*doc, vox, bus);
    expect (sid.isNotEmpty(), "arrow click makes a send");
    Send made;
    for (auto& s : doc->getSong().findTrack (vox).getStrip().getSends()) if (s.getId() == sid) made = s;
    expect (made.isValid() && near (made.getLevelDb(), 0.0), "the send starts at 0 dB");
    doc->getUndoManager().undo();
    expect (doc->getSong().findTrack (vox).getStrip().getSends().size() == 2, "one undo removes it");
    doc->getUndoManager().redo();

    // Loops are refused and not offered: the bus now feeds back into vox? No: vox -> bus. bus -> vox is a loop.
    expect (! hasTrack (arrowTargets (doc->getSong(), bus), vox), "no arrow back to the source");
    expect (! hasTrack (outputTargets (doc->getSong(), bus), vox), "no output back to the source");
    expect (! hasTrack (outputTargets (doc->getSong(), verb), bus), "Reverb cannot output to Bus 1 (Bus 1 has a Reverb knob: loop)");
    const auto bus2 = addPlainBus (*doc);
    expect (SongEditor (*doc).setOutput (bus2, bus).wasOk(), "Bus 2 can output to Bus 1");
    expect (! hasTrack (outputTargets (doc->getSong(), bus), bus2), "Bus 1 cannot output into Bus 2 (loop)");
    expect (addSendAt0dB (*doc, bus, bus2).isEmpty(), "a looping send is refused");

    // Sidechain: any strip, adds Duck when the target has no sidechain plug-in.
    expect (hasTrack (sidechainTargets (doc->getSong(), kit), bass), "a track is a sidechain target");
    const auto sc = sidechainTo (*doc, kit, bass);
    song = doc->getSong();
    expect (sc.isNotEmpty(), "sidechain to a track (not a bus) works");
    expect (sidechainInserts (song.findTrack (bass)).size() == 1
            && song.findTrack (bass).getStrip().getInsertInSlot (0).getType() == InsertType::duck, "Duck lands in the 808's first free slot");
    doc->getUndoManager().undo();
    song = doc->getSong();
    expect (sidechainInserts (song.findTrack (bass)).empty(), "one undo removes the send and Duck");
    doc->getUndoManager().redo();
    expect (SongEditor (*doc).addSend (bass, kit, true).isEmpty(), "sidechain back to the source is a loop");
    expect (SongEditor (*doc).addSend (kit, bass, false).isEmpty(), "a normal send to a track is refused");

    // Remove sidechain: the way back. An untouched Duck goes with it, in one undo step.
    auto duckOnBass = [&] { return ! sidechainInserts (doc->getSong().findTrack (bass)).empty(); };
    expect (isSidechained (doc->getSong(), kit, bass) && ! isSidechained (doc->getSong(), bass, kit), "isSidechained follows the direction");
    expect (removeSidechain (*doc, vox, bass) == SidechainRemoval::none && duckOnBass(), "no such sidechain: nothing changes");
    expect (removeSidechain (*doc, kit, bass) == SidechainRemoval::duckRemoved, "the untouched Duck is removed too");
    expect (! isSidechained (doc->getSong(), kit, bass) && ! duckOnBass(), "the send and Duck are gone");
    expect (hasTrack (sidechainTargets (doc->getSong(), kit), bass), "the strip can be sidechained again");
    doc->getUndoManager().undo();
    expect (isSidechained (doc->getSong(), kit, bass) && duckOnBass(), "one undo brings both back");

    // A second source still feeds Duck, so it stays; then settings of its own keep it.
    expect (sidechainTo (*doc, vox, bass).isNotEmpty() && sidechainInserts (doc->getSong().findTrack (bass)).size() == 1, "a second source shares Duck");
    expect (removeSidechain (*doc, vox, bass) == SidechainRemoval::removed && duckOnBass(), "Duck stays while the kit feeds it");
    SongEditor (*doc).setInsertParam (bass, 0, "ratio", 4.0);
    expect (removeSidechain (*doc, kit, bass) == SidechainRemoval::duckRemoved, "a Duck put back to its defaults counts as untouched");
    doc->getUndoManager().undo();
    SongEditor (*doc).setInsertParam (bass, 0, "ratio", 8.0);
    expect (removeSidechain (*doc, kit, bass) == SidechainRemoval::duckKept && duckOnBass(), "a Duck with changed settings stays");
    expect (sidechainTo (*doc, kit, bass).isNotEmpty() && sidechainInserts (doc->getSong().findTrack (bass)).size() == 1, "sidechaining again reuses it");

    // Removing a sidechain into a bus leaves a normal send to that bus alone.
    const auto busSc = sidechainTo (*doc, kit, bus);
    const auto busSend = addSendAt0dB (*doc, kit, bus);
    expect (busSc.isNotEmpty() && busSend.isNotEmpty(), "a bus takes both a send and a sidechain");
    expect (removeSidechain (*doc, kit, bus) == SidechainRemoval::duckRemoved, "the bus's sidechain is removed");
    bool sendLeft = false;
    for (auto& s : doc->getSong().findTrack (kit).getStrip().getSends()) sendLeft = sendLeft || s.getId() == busSend;
    expect (sendLeft, "its normal send stays");
    SongEditor (*doc).removeSend (kit, busSend);

    // The routing point's menu, and "Route to this channel only" (a vocal off the mix bus, onto a bus).
    {
        auto actions = [&] (const juce::String& sel, const juce::String& other)
        {
            juce::String s;
            for (auto& o : routeOptions (doc->getSong(), sel, other))
                s << (o.from == sel ? "" : "<") << (int) o.action << (o.ticked ? "* " : " ");
            return s.trimEnd();
        };
        auto numSends = [&] (const juce::String& id) { return doc->getSong().findTrack (id).getStrip().getSends().size(); };
        const auto mixId = doc->getSong().getMixBus().getId();
        const auto lead = SongEditor (*doc).addTrack (TrackType::vocal, "Lead");
        const auto voxBus = SongEditor (*doc).addTrack (TrackType::bus, "Vox bus", BusKind::plain);
        expect (actions (lead, voxBus) == "0 1 4", "a bus not fed yet: only, send, sidechain (" + actions (lead, voxBus) + ")");
        expect (actions (lead, mixId) == "0* 2 4", "the mix bus it feeds: ticked, remove, sidechain (" + actions (lead, mixId) + ")");
        expect (actions (mixId, lead) == "<2", "from the mix bus's side: remove the vocal (" + actions (mixId, lead) + ")");
        expect (actions (lead, bass) == "4", "a track: sidechain only");
        const auto knobs = numSends (lead);
        addSendAt0dB (*doc, lead, voxBus);
        expect (actions (lead, voxBus) == "0 3 4", "a bus it sends to: only, remove the send, sidechain");
        expect (routeOnlyTo (*doc, lead, voxBus).wasOk(), "route to the vox bus only");
        expect (doc->getSong().findTrack (lead).getOutput() == voxBus && numSends (lead) == knobs, "it is the output, the extra send is gone, FX knobs stay");
        expect (actions (lead, voxBus) == "0* 2 4", "and now ticked");
        doc->getUndoManager().undo();
        expect (doc->getSong().findTrack (lead).getOutput() == mixId && numSends (lead) == knobs + 1, "one undo puts it all back");
        expect (routeOnlyTo (*doc, voxBus, lead).failed(), "a track can't be an output");
        expect (SongEditor (*doc).setOutput (lead, {}).wasOk() && outputLabel (doc->getSong(), doc->getSong().findTrack (lead)) == "None", "no output reads None");
        expect (hasTrack (arrowTargets (doc->getSong(), lead), mixId), "and the mix bus gets its arrow back");
        addSendAt0dB (*doc, lead, verb);
        expect (numSends (lead) == knobs + 1, "sending to an FX bus turns its knob up, no second send");
        SongEditor (*doc).deleteTrack (lead);
        SongEditor (*doc).deleteTrack (voxBus);
    }

    // Cables for the kit: output, FX send, sidechain (outgoing); none incoming.
    auto cables = cablesFor (doc->getSong(), kit);
    int outs = 0, sends = 0, sides = 0, incoming = 0;
    for (auto& c : cables)
    {
        incoming += c.incoming ? 1 : 0;
        outs += c.kind == Cable::Kind::output ? 1 : 0;
        sends += c.kind == Cable::Kind::send ? 1 : 0;
        sides += c.kind == Cable::Kind::sidechain ? 1 : 0;
    }
    expect (outs == 1 && sends == 2 && sides == 1 && incoming == 0, "kit cables: 1 output, 2 FX sends, 1 sidechain");
    int into = 0;
    for (auto& c : cablesFor (doc->getSong(), doc->getSong().getMixBus().getId())) into += c.incoming ? 1 : 0;
    expect (into >= 3, "the mix bus shows every strip feeding it");

    // locateInsert finds the Duck by id.
    auto duckId = doc->getSong().findTrack (bass).getStrip().getInsertInSlot (0).getId();
    auto [trackId, slot] = locateInsert (doc->getSong(), duckId);
    expect (trackId == bass && slot == 0, "locate an insert by id");
}

void testDucker()
{
    std::printf ("Mixer: Duck (sidechain compressor)\n");
    const int n = 4800;
    std::vector<float> l ((size_t) n, 0.5f), r ((size_t) n, 0.5f), sl ((size_t) n, 0.0f), sr ((size_t) n, 0.0f);
    float* ch[2] { l.data(), r.data() };
    const float* side[2] { sl.data(), sr.data() };

    Ducker quiet;
    quiet.prepare (48000.0, n);
    engine::ProcessContext none;
    quiet.process (ch, 2, n, none);
    expect (near (l.back(), 0.5, 1.0e-4), "no sidechain: passes through");

    juce::DynamicObject::Ptr params = new juce::DynamicObject();
    params->setProperty ("threshold", -30.0);
    params->setProperty ("depth", -12.0);
    Ducker duck (juce::var (params.get()));
    expect (near (duck.getParameter ("threshold"), -30.0) && near (duck.getParameter ("depth"), -12.0), "saved params load");
    duck.prepare (48000.0, n);
    std::fill (sl.begin(), sl.end(), 1.0f);
    std::fill (sr.begin(), sr.end(), 1.0f);
    std::fill (l.begin(), l.end(), 0.5f);
    std::fill (r.begin(), r.end(), 0.5f);
    engine::ProcessContext ctx;
    ctx.sidechain = side;
    duck.process (ch, 2, n, ctx);
    const double outDb = juce::Decibels::gainToDecibels (l.back() / 0.5);
    expect (outDb < -11.0 && outDb > -12.5, "a loud sidechain ducks to the depth limit (" + juce::String (outDb, 2) + " dB)");
    expect (duck.takeReductionDb() <= -11.9f, "gain reduction is reported");
    duck.setParameter ("ratio", 1000.0);
    expect (near (duck.getParameter ("ratio"), 20.0), "params are clamped to their range");
    expect (duck.hasSidechainInput(), "Duck reads a sidechain");
}

void testPluginWindows()
{
    std::printf ("Mixer: plug-in window click-away, pin and keys\n");
    using namespace campus::pluginwindow;
    using K = juce::KeyPress;
    const juce::ModifierKeys none, ctrl (juce::ModifierKeys::ctrlModifier), shift (juce::ModifierKeys::shiftModifier),
        ctrlAlt (juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::altModifier);

    expect (keyTargetFromString ("") == KeyTarget::campus, "keys go to Campus by default");
    expect (keyTargetFromString ("plugin") == KeyTarget::plugin, "the Plug-in setting reads back");
    expect (keyTargetFromString (toString (KeyTarget::campus)) == KeyTarget::campus, "the Campus setting round-trips");
    expect (keyButtonText (KeyTarget::plugin) == "Keys: Plug-in", "button text names the target");
    expect (campusTakesKey (KeyTarget::campus, true), "Campus mode: a Campus shortcut goes to Campus");
    expect (! campusTakesKey (KeyTarget::campus, false), "Campus mode: an unused key still reaches the plug-in");
    expect (! campusTakesKey (KeyTarget::plugin, true), "Plug-in mode: the plug-in gets every key");

    // click-away
    expect (closesOnClickAway (false, false), "a click on Campus closes an unpinned window");
    expect (! closesOnClickAway (true, false), "a pinned window stays open");
    expect (! closesOnClickAway (false, true), "a window opened by this press stays open");
    ClickAway ca;
    ca.beginPress();
    ca.closedByPress ("ins1");
    expect (ca.swallowReopen ("ins1"), "the slot's own click does not reopen the window it closed");
    expect (! ca.swallowReopen ("ins1"), "only once");
    ca.closedByPress ("ins2");
    ca.endPress();
    expect (! ca.swallowReopen ("ins2"), "a later click (menu > Open) opens it again");

    // the window of a plug-in just put in a slot
    expect (afterLoad (true, true, false, 40) == AfterLoad::wait, "a plug-in that is still loading: wait for it");
    expect (afterLoad (true, true, true, 40) == AfterLoad::open, "loaded: its window opens");
    expect (afterLoad (true, true, false, 0) == AfterLoad::open, "it never loaded: stop waiting and say so");
    expect (afterLoad (true, false, false, 40) == AfterLoad::open, "not on this PC: say so at once");
    expect (afterLoad (false, false, true, 40) == AfterLoad::forget, "undone or replaced meanwhile: no window");

    // Windows keys -> the JUCE key press the main window would have seen
    auto k = [] (int v, juce::ModifierKeys m, juce::juce_wchar c = 0) { return keyFromVirtualKey (v, m, c, false); };
    expect (k (vk::space, none) == K (K::spaceKey), "Space");
    expect (commandForKey (*k (vk::space, none)) == Command::playStop, "Space in a plug-in window plays");
    expect (commandForKey (*k ('S', ctrl)) == Command::saveSong, "Ctrl+S saves");
    expect (commandForKey (*k ('Z', ctrl)) == Command::undo, "Ctrl+Z undoes");
    expect (commandForKey (*k (vk::f1 + 8, none)) == Command::toggleMixer, "F9 = mixer");
    expect (commandForKey (*k (vk::numpad0 + 7, none)) == Command::toggleMetronome, "numpad 7 = metronome");
    expect (commandForKey (*k ('2', shift)) == Command::zoom2, "Shift+2 zooms");
    expect (commandForKey (*k (0xBC, none, ',')) == Command::nudgeLeft, "comma (OEM key) nudges");
    expect (commandForKey (juce::KeyPress (']', ctrlAlt, 0)) == Command::waveTaller, "Ctrl+Alt+] = waveform taller");
    expect (commandForKey (juce::KeyPress ('[', ctrlAlt, 0)) == Command::waveShorter, "Ctrl+Alt+[ = waveform shorter");
    expect (commandForKey (*k (vk::del, none)) == Command::deleteSelection, "Delete");
    expect (k ('B', none)->getKeyCode() == 'B', "letters keep their key code (tools)");
    expect (! k (vk::shift, shift).has_value() && ! k (vk::control, ctrl).has_value() && ! k (0xA2, ctrl).has_value(),
            "a modifier alone is not a key press");
    expect (! k (0xFF, none).has_value(), "an unknown key gives nothing");
}

void testSlowPluginHint()
{
    std::printf ("Mixer: slow plug-in hint (Spec 11)\n");
    using W = SlowPluginWatch;
    const std::vector<W::Sample> two { { "FatComp", 9.0 }, { "TinyEq", 0.4 } };
    {
        W w;
        expect (! w.update (0.0, 0, two).has_value(), "no late blocks, no hint");
        expect (! w.update (0.25, 5, two).has_value(), "5 late blocks: not yet");
        expect (! w.update (0.5, 5, two).has_value(), "10 late blocks: still not (more than 10 needed)");
        auto h = w.update (0.75, 1, two);
        expect (h.has_value() && h->startsWith ("FatComp ") && h->contains ("11 times"), "the 11th names the slowest plug-in: " + h.value_or ("none"));
        expect (! w.update (1.0, 20, two).has_value(), "one hint, then quiet");
        auto again = w.update (31.0, 11, two);
        expect (again.has_value() && again->startsWith ("FatComp"), "after 30 s it can be named again");
    }
    {
        W w;
        expect (! w.update (0.0, 6, two).has_value() && ! w.update (2.5, 6, two).has_value(),
                "late blocks more than 2 seconds apart don't add up");
    }
    {
        W w;
        w.update (0.0, 6, two);
        const std::vector<W::Sample> swapped { { "FatComp", 0.5 }, { "TinyEq", 7.0 } };
        expect (! w.update (0.5, 6, swapped).has_value(), "late blocks split between plug-ins: neither has more than 10");
    }
    {
        W w;
        expect (! w.update (0.0, 50, {}).has_value(), "no VST3s: nothing to name");
        expect (! w.update (0.1, 50, { { "Idle", 0.0 } }).has_value(), "a plug-in that didn't run isn't blamed");
    }
}
} // namespace

void testMixer (int& checks, int& failures)
{
    checksPtr = &checks;
    failuresPtr = &failures;
    testScale();
    testStripsAndRoutes();
    testDucker();
    testPluginWindows();
    testSlowPluginHint();
}
