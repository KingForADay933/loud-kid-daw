// LKA Campus plug-in hosting and export tests (Specs 11, 12). AGPLv3.
//
// Uses two tiny VST3s built with the tests (app/tests/plugins): scans them through the real
// CampusScan helper, loads them into the real engine, saves and reopens a song with their state,
// and renders songs through the real exporter.
#include "CrashMarker.h"
#include "Exporter.h"
#include "NewSong.h"
#include "PluginCatalog.h"
#include "Renderer.h"
#include "SongFolder.h"
#include "Vst3Insert.h"
#include <cstdio>
#include <set>

using namespace campus;
using namespace campus::plugins;

// Every LoudKidCore host names itself (campus-shared-code); the tests are "Campus" too.
namespace lkc { const char* productSettingsName(); }
const char* lkc::productSettingsName() { return "Campus"; }

namespace
{
int checks = 0, failures = 0;

void expect (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok)
    {
        ++failures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

void section (const char* name) { std::printf ("%s\n", name); }

juce::File scratch (const juce::String& name)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-plugin-tests").getChildFile (name);
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

const juce::File helper { CAMPUS_SCAN_EXE };
// The build gives the binary's folder (<name>.vst3/Contents/<arch>); the bundle is two up.
const juce::File fxFile = juce::File (CAMPUS_TEST_FX).getParentDirectory().getParentDirectory();
const juce::File synthFile = juce::File (CAMPUS_TEST_SYNTH_PLUGIN).getParentDirectory().getParentDirectory();

juce::PluginDescription fakeDesc (const juce::String& name, const juce::String& vendor, int uid, bool instrument, const juce::String& file)
{
    juce::PluginDescription d;
    d.pluginFormatName = "VST3";
    d.name = name; d.manufacturerName = vendor; d.uniqueId = uid; d.isInstrument = instrument; d.fileOrIdentifier = file;
    return d;
}

// ---- Catalog bookkeeping (no plug-ins needed) ----------------------------------------------------

void testCatalog()
{
    section ("Catalog: rescans, blocked list, cache file (Spec 11, \"Finding plug-ins\")");
    auto dir = scratch ("catalog");
    PluginCatalog cat (dir.getChildFile ("plugins.json"));
    expect (! cat.load() && ! cat.hasScannedOnce(), "no cache yet: the first launch scans everything");

    std::vector<FileStamp> disk { { "A.vst3", 1, 10 }, { "B.vst3", 1, 20 }, { "C.vst3", 1, 30 } };
    expect (cat.filesToScan (disk).size() == 3, "first scan: every file");

    ScanOutcome ok;
    ok.found = { fakeDesc ("Reverb", "Zeta", 0x1234, false, "A.vst3"), fakeDesc ("Synth", "Alpha", 0x99, true, "A.vst3") };
    cat.applyScan (disk[0], ok);
    ScanOutcome crashed; crashed.status = ScanOutcome::Status::crashed;
    cat.applyScan (disk[1], crashed);
    ScanOutcome hung; hung.status = ScanOutcome::Status::timedOut;
    cat.applyScan (disk[2], hung);
    cat.setScannedOnce();

    expect (cat.effects().size() == 1 && cat.instruments().size() == 1, "effects and instruments listed apart");
    expect (cat.getBlocked().size() == 2, "a crash and a time-out go on the blocked list");
    expect (cat.getBlocked()[0].reason == "crashed while scanning" && cat.getBlocked()[1].reason == "timed out", "with the reason shown");
    expect (cat.filesToScan (disk).isEmpty(), "later launches: nothing new, nothing scanned (blocked files wait for Try again)");

    auto changed = disk;
    changed[0].modTime = 2;   // A updated
    changed.push_back ({ "D.vst3", 5, 5 });
    const auto again = cat.filesToScan (changed);
    expect (again.size() == 2 && again.contains ("A.vst3") && again.contains ("D.vst3"), "only new or changed files are scanned");
    changed[1].size = 21;     // a new version of the blocked plug-in
    expect (cat.filesToScan (changed).contains ("B.vst3"), "a blocked file is tried again when it changes");
    cat.unblock ("C.vst3");
    expect (cat.filesToScan (disk).contains ("C.vst3"), "Try again");

    expect (cat.find ("00001234").has_value() && cat.find ("00001234")->name == "Reverb", "found again by class id");
    expect (classIdOf (fakeDesc ("x", "y", -1, false, "")) == "FFFFFFFF", "class ids are 8 hex digits");

    for (int i = 0; i < 12; ++i) cat.noteUsed (juce::String (i));
    cat.noteUsed ("3");
    expect (cat.getRecent().size() == 10 && cat.getRecent()[0] == "3", "Recent: the last 10, newest first");

    cat.setExtraFolders ({ dir.getChildFile ("More").getFullPathName() });
    expect (cat.save().wasOk(), "cache saved");
    PluginCatalog back (dir.getChildFile ("plugins.json"));
    expect (back.load() && back.hasScannedOnce() && back.getPlugins().size() == 2 && back.getBlocked().size() == 1
            && back.getRecent()[0] == "3" && back.getExtraFolders().size() == 1,
            "cache read back: plug-ins, blocked list, recent, folders");
    expect (back.searchPath().getNumPaths() >= 1, "standard folders are always searched");

    back.forgetMissing ({ disk[1], disk[2] });
    expect (back.getPlugins().empty(), "a plug-in whose file is gone is forgotten");

    section ("Catalog: installed copies of LKA plug-ins are hidden (Spec 11)");
    PluginCatalog lka (dir.getChildFile ("lka.json"));
    ScanOutcome withLka;
    withLka.found = { fakeDesc ("VStrip", "Loud Kid Audio", 1, false, "V.vst3"), fakeDesc ("Honor Roll", "Loud Kid Audio", 2, false, "V.vst3"),
                      fakeDesc ("VScream", "Loud Kid Audio", 3, false, "V.vst3"), fakeDesc ("Talent Show", "Loud Kid Audio", 4, true, "V.vst3") };
    lka.applyScan ({ "V.vst3", 1, 1 }, withLka);
    expect (lka.effects().size() == 1 && lka.effects()[0].name == "VScream", "VStrip and Honor Roll hidden, VScream (no built-in) shown");
    expect (lka.instruments().empty(), "Talent Show's VST3 hidden: the built-in is shown");
}

// ---- The helper process ---------------------------------------------------------------------------

void testHelper()
{
    section ("CampusScan helper: scans in its own process (Spec 11)");
    expect (helper.existsAsFile(), "CampusScan was built: " + helper.getFullPathName());
    expect (fxFile.exists() && synthFile.exists(), "the test plug-ins were built");

    auto scan = helperScanner (helper, 30000);
    auto fx = scan (fxFile.getFullPathName(), {});
    expect (fx.status == ScanOutcome::Status::ok && fx.found.size() == 1, "the test effect is found");
    if (! fx.found.empty())
    {
        expect (fx.found[0].name == "Campus Test Fx" && fx.found[0].manufacturerName == "Campus Tests" && ! fx.found[0].isInstrument,
                "name, vendor, effect");
        expect (fx.found[0].uniqueId != 0, "with a class id");
    }
    auto synth = scan (synthFile.getFullPathName(), {});
    expect (synth.status == ScanOutcome::Status::ok && synth.found.size() == 1 && synth.found[0].isInstrument, "the test synth is an instrument");

    auto junk = scratch ("junk").getChildFile ("Broken.vst3");
    junk.replaceWithText ("not a plug-in");
    auto j = scan (junk.getFullPathName(), {});
    expect (j.status == ScanOutcome::Status::ok && j.found.empty(), "a file that is not a plug-in: nothing found, no crash (status "
            + juce::String ((int) j.status) + ", " + juce::String ((int) j.found.size()) + " found, " + j.detail + ")");

    auto crash = helperScanner (helper, 30000, { "--test-crash" }) (fxFile.getFullPathName(), {});
    expect (crash.status == ScanOutcome::Status::crashed, "a plug-in that crashes the helper is reported as crashed; Campus carries on");
    const auto t0 = juce::Time::getMillisecondCounter();
    auto hang = helperScanner (helper, 1500, { "--test-hang" }) (fxFile.getFullPathName(), {});
    expect (hang.status == ScanOutcome::Status::timedOut, "a plug-in that hangs is killed at the time limit");
    expect (juce::Time::getMillisecondCounter() - t0 < 10000, "and does not hold the scan up");

    section ("Background scanner: results arrive on the message thread");
    auto folder = scratch ("vst3folder");
    fxFile.copyDirectoryTo (folder.getChildFile (fxFile.getFileName()));
    synthFile.copyDirectoryTo (folder.getChildFile (synthFile.getFileName()));
    juce::FileSearchPath where; where.add (folder);
    auto onDisk = PluginScanner::listFiles (where);
    expect (onDisk.size() == 2, "both bundles are listed (" + juce::String ((int) onDisk.size()) + ")");
    PluginCatalog cat (folder.getChildFile ("plugins.json"));
    const auto todo = cat.filesToScan (onDisk);
    std::vector<FileStamp> stamps;
    for (auto& s : onDisk) if (todo.contains (s.file)) stamps.push_back (s);
    PluginScanner scanner (helperScanner (helper), stamps);
    bool finished = false; int progress = 0;
    scanner.onProgress = [&] (int, int, const juce::String&, bool) { ++progress; };
    scanner.onFileScanned = [&] (const FileStamp& s, const ScanOutcome& o) { cat.applyScan (s, o); };
    scanner.onFinished = [&] (bool) { finished = true; };
    scanner.start();
    for (int i = 0; i < 600 && ! finished; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    expect (finished && progress == 2, "both files scanned with progress");
    expect (cat.effects().size() == 1 && cat.instruments().size() == 1, "one effect, one instrument in the catalog");
    expect (cat.filesToScan (onDisk).isEmpty(), "the next launch scans nothing");
}

// ---- Shells and slow files ------------------------------------------------------------------------

void testShell()
{
    section ("A shell with 300 slow-starting plug-ins (like WaveShell) is listed without starting them");
    const juce::File shell { CAMPUS_TEST_SHELL };
    expect (shell.exists(), "the test shell was built: " + shell.getFullPathName());
    const auto t0 = juce::Time::getMillisecondCounter();
    const auto r = helperScanner (helper) (shell.getFullPathName(), {});
    const auto ms = juce::Time::getMillisecondCounter() - t0;
    expect (r.status == ScanOutcome::Status::ok, "scanned inside the normal limit (" + r.detail + ")");
    expect (ms < 15000, "in a moment (" + juce::String ((int) ms) + " ms; starting all 300 would take 75 s)");
    expect (r.found.size() == 300, "every plug-in, and no controller (" + juce::String ((int) r.found.size()) + ")");
    if (r.found.size() != 300) return;
    std::set<juce::String> ids;
    for (auto& d : r.found) ids.insert (classIdOf (d));
    expect (ids.size() == 300, "each with its own class id");
    expect (r.found[7].name == "Shell Plug-in 007" && r.found[7].manufacturerName == "Campus Shell" && r.found[7].version == "1.2.3",
            "name, vendor, version");
    expect (r.found[0].isInstrument && ! r.found[1].isInstrument, "instruments told from effects");
}

/** Runs a scanner over made-up files with a made-up scan, then says what the catalog holds. */
void runScanner (PluginScanner& s, PluginCatalog& cat, bool& finished)
{
    s.onFileScanned = [&] (const FileStamp& f, const ScanOutcome& o) { cat.applyScan (f, o); };
    s.onFinished = [&] (bool) { finished = true; };
    s.start();
}

void pump (const std::function<bool()>& done)
{
    for (int i = 0; i < 200 && ! done(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
}

void testSlowFiles()
{
    section ("Files that time out get a second, longer try after the others");
    const std::vector<FileStamp> files { { "Slow.vst3", 1, 1 }, { "Hung.vst3", 1, 1 }, { "Quick.vst3", 1, 1 } };
    juce::StringArray order;   // written by the scan thread, read once it has finished
    const ScanFunction quick = [&] (const juce::String& f, const ScanCancelled&)
    {
        order.add ("1:" + f);
        ScanOutcome o;
        if (f == "Quick.vst3") o.found = { fakeDesc ("Quick", "V", 1, false, f) };
        else { o.status = ScanOutcome::Status::timedOut; o.detail = "timed out"; }
        return o;
    };
    const ScanFunction slow = [&] (const juce::String& f, const ScanCancelled&)
    {
        order.add ("2:" + f);
        ScanOutcome o;
        if (f == "Slow.vst3") o.found = { fakeDesc ("Slow", "V", 2, false, f) };
        else { o.status = ScanOutcome::Status::timedOut; o.detail = "timed out"; }
        return o;
    };
    {
        PluginCatalog cat (scratch ("slow").getChildFile ("plugins.json"));
        PluginScanner s (quick, files, slow);
        bool finished = false;
        runScanner (s, cat, finished);
        pump ([&] { return finished; });
        expect (order.joinIntoString (" ") == "1:Slow.vst3 1:Hung.vst3 1:Quick.vst3 2:Slow.vst3 2:Hung.vst3", "slow ones wait for the rest (" + order.joinIntoString (" ") + ")");
        expect (cat.effects().size() == 2, "the slow one is found on the second try");
        expect (cat.getBlocked().size() == 1 && cat.getBlocked()[0].stamp.file == "Hung.vst3", "only the hung one is blocked");
    }

    // A second try that only ends when it is told to.
    std::atomic<bool> trying { false };
    const ScanFunction endless = [&] (const juce::String&, const ScanCancelled& cancelled)
    {
        trying = true;
        while (! cancelled()) juce::Thread::sleep (5);
        ScanOutcome o; o.status = ScanOutcome::Status::cancelled;
        return o;
    };
    const std::vector<FileStamp> hung { { "Hung.vst3", 1, 1 } };
    {
        PluginCatalog cat (scratch ("skip").getChildFile ("plugins.json"));
        PluginScanner s (quick, hung, endless);
        bool finished = false;
        trying = false;
        runScanner (s, cat, finished);
        pump ([&] { return trying.load(); });
        s.skip();
        pump ([&] { return finished; });
        expect (finished && cat.getBlocked().size() == 1 && cat.getBlocked()[0].reason == "timed out", "Skip ends a second try at once and blocks the file");
    }
    {
        PluginCatalog cat (scratch ("quit").getChildFile ("plugins.json"));
        bool finished = false;
        trying = false;
        const auto t0 = juce::Time::getMillisecondCounter();
        {
            PluginScanner s (quick, hung, endless);
            runScanner (s, cat, finished);
            pump ([&] { return trying.load(); });
        }
        expect (juce::Time::getMillisecondCounter() - t0 < 4500, "closing Campus does not wait for a second try");
        expect (cat.getBlocked().empty() && cat.filesToScan (hung).size() == 1, "and the file is tried again next launch");
    }

    const auto t0 = juce::Time::getMillisecondCounter();
    const auto stopped = helperScanner (helper, 30000, { "--test-hang" }) (fxFile.getFullPathName(), [] { return true; });
    expect (stopped.status == ScanOutcome::Status::cancelled && juce::Time::getMillisecondCounter() - t0 < 5000, "the helper itself is ended early when asked");

    section ("Time-outs from before the second try existed are forgiven once");
    auto old = scratch ("old").getChildFile ("plugins.json");
    old.replaceWithText (R"json({ "format": 1, "firstScanDone": true, "files": [
        { "file": "C:\\VST3\\WaveShell2.vst3", "modTime": 1, "size": 1 }, { "file": "C:\\VST3\\Other.vst3", "modTime": 1, "size": 1 } ], "blocked": [
        { "file": "WaveShell.vst3", "modTime": 1, "size": 1, "reason": "timed out" },
        { "file": "Bad.vst3", "modTime": 1, "size": 1, "reason": "crashed while scanning (exit code 3)" } ] })json");
    PluginCatalog cat (old);
    expect (cat.load() && cat.getBlocked().size() == 1 && cat.getBlocked()[0].stamp.file == "Bad.vst3", "the timed-out shell is tried again; the crash stays blocked");
    const auto redo = cat.filesToScan ({ { "C:\\VST3\\WaveShell2.vst3", 1, 1 }, { "C:\\VST3\\Other.vst3", 1, 1 } });
    expect (redo.size() == 1 && redo[0].contains ("WaveShell2"), "shells listed the old way are listed again, other files are not");
    ScanOutcome timedOut; timedOut.status = ScanOutcome::Status::timedOut;
    cat.applyScan ({ "WaveShell.vst3", 1, 1 }, timedOut);
    cat.save();
    PluginCatalog again (old);
    expect (again.load() && again.getBlocked().size() == 2, "after that a time-out stays blocked");
}

void testBlockOnePlugin()
{
    section ("Blocking one plug-in of a shell leaves the others");
    auto file = scratch ("blockone").getChildFile ("plugins.json");
    PluginCatalog cat (file);
    const FileStamp shell { file.getSiblingFile ("Shell.vst3").getFullPathName(), 1, 1 };
    ScanOutcome o;
    o.found = { fakeDesc ("Grand", "W", 1, true, shell.file), fakeDesc ("Comp", "W", 2, false, shell.file) };
    cat.applyScan (shell, o);
    cat.blockPlugin ("Grand", "crashed Campus while loading");
    expect (cat.instruments().empty() && ! cat.find ("00000001").has_value(), "the blocked one is hidden and never loaded");
    expect (cat.effects().size() == 1 && cat.find ("00000002").has_value(), "the rest of the shell stays");
    expect (cat.filesToScan ({ shell }).isEmpty(), "and the shell is not scanned again");
    cat.save();
    PluginCatalog back (file);
    expect (back.load() && back.getBlocked().size() == 1 && back.getBlocked()[0].name == "Grand" && back.instruments().empty(), "kept in the cache file");
    back.unblock (shell.file, back.getBlocked()[0].classId);
    expect (back.getBlocked().empty() && back.instruments().size() == 1, "Try again brings it back");
}

// ---- Vst3Insert -----------------------------------------------------------------------------------

struct Loaded
{
    juce::VST3PluginFormat format;
    PluginCatalog catalog { scratch ("loaded").getChildFile ("plugins.json") };
    juce::PluginDescription fx, synth;
    bool ok = false;

    Loaded()
    {
        juce::OwnedArray<juce::PluginDescription> found;
        format.findAllTypesForFile (found, fxFile.getFullPathName());
        format.findAllTypesForFile (found, synthFile.getFullPathName());
        for (auto* d : found) (d->isInstrument ? synth : fx) = *d;
        ScanOutcome a; a.found = { fx };
        ScanOutcome b; b.found = { synth };
        catalog.applyScan (FileStamp::of (fxFile), a);
        catalog.applyScan (FileStamp::of (synthFile), b);
        ok = fx.uniqueId != 0 && synth.uniqueId != 0;
    }

    /** The test effect's state with these parameter values. */
    juce::MemoryBlock fxState (float gainDb, bool nan = false, int latency = 0, bool listen = false)
    {
        juce::String error;
        auto inst = format.createInstanceFromDescription (fx, 48000.0, 512, error);
        auto set = [&] (const juce::String& name, float norm)
        {
            for (auto* p : inst->getParameters())
                if (p->getName (64) == name) p->setValueNotifyingHost (norm);
        };
        set ("Gain", (gainDb + 24.0f) / 48.0f);
        set ("NaN", nan ? 1.0f : 0.0f);
        set ("Latency", (float) latency / 2048.0f);
        set ("Listen to sidechain", listen ? 1.0f : 0.0f);
        juce::MemoryBlock mb;
        inst->getStateInformation (mb);
        return mb;
    }
};

float rms (const float* x, int n) { double s = 0; for (int i = 0; i < n; ++i) s += (double) x[i] * x[i]; return (float) std::sqrt (s / juce::jmax (1, n)); }

void testInsert (Loaded& L)
{
    section ("Vst3Insert: loads, keeps its state, processes in place (Spec 11)");
    expect (L.ok, "the test plug-ins load in this process");
    if (! L.ok) return;

    engine::InsertInfo info;
    info.id = "ins_a"; info.type = "vst3"; info.classId = classIdOf (L.fx);
    info.state = std::make_shared<juce::MemoryBlock> (L.fxState (-6.0206f));
    juce::String error;
    auto p = Vst3Insert::create (L.format, L.fx, info, false, error);
    expect (p != nullptr, "created: " + error);
    if (p == nullptr) return;
    expect (p->getProblem().isEmpty(), "stereo in, stereo out accepted");
    expect (p->hasSidechainInput(), "its side-chain bus is offered to the sidechain picker (Spec 10)");
    p->prepare (48000.0, 256);

    std::vector<float> l (256), r (256), sl (256), sr (256);
    for (int i = 0; i < 256; ++i) { l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (i * 0.05); sl[(size_t) i] = sr[(size_t) i] = 0.3f; }
    float* ch[2] { l.data(), r.data() };
    const float* side[2] { sl.data(), sr.data() };
    const float before = rms (l.data(), 256);
    engine::ProcessContext ctx;
    ctx.sidechain = side;
    p->process (ch, 2, 256, ctx);
    expect (std::abs (rms (l.data(), 256) / before - 0.5f) < 0.01f, "the saved state (-6 dB) was restored");

    auto saved = p->getState();
    expect (saved.getSize() > 0 && saved == L.fxState (-6.0206f), "state bytes come back untouched");

    section ("Vst3Insert: bad output is silenced and bypassed (Spec 11)");
    info.state = std::make_shared<juce::MemoryBlock> (L.fxState (0.0f, true));
    auto bad = Vst3Insert::create (L.format, L.fx, info, false, error);
    bad->prepare (48000.0, 256);
    for (auto& x : l) x = 0.25f;
    for (auto& x : r) x = 0.25f;
    bad->process (ch, 2, 256, ctx);
    expect (bad->hasBadOutput(), "NaN noticed");
    expect (rms (l.data(), 256) == 0.0f && rms (r.data(), 256) == 0.0f, "that block is silence, never NaN");
    for (auto& x : l) x = 0.25f;
    bad->process (ch, 2, 256, ctx);
    expect (l[10] == 0.25f, "then bypassed: audio passes through dry");
    bad->turnBackOn();
    expect (! bad->hasBadOutput(), "Turn back on");

    section ("Vst3Insert: side-chain input, latency, instrument");
    info.state = std::make_shared<juce::MemoryBlock> (L.fxState (0.0f, false, 300, true));
    auto sc = Vst3Insert::create (L.format, L.fx, info, false, error);
    sc->prepare (48000.0, 256);
    expect (sc->latencySamples() == 300, "reported latency reaches delay compensation (" + juce::String (sc->latencySamples()) + ")");
    for (int b = 0; b < 3; ++b) { for (auto& x : l) x = 0.0f; for (auto& x : r) x = 0.0f; sc->process (ch, 2, 256, ctx); }
    expect (std::abs (l[200] - 0.3f) < 1e-5f, "the strip's sidechain reaches the plug-in's side-chain bus");

    engine::InsertInfo si; si.id = "inst"; si.type = "vst3"; si.classId = classIdOf (L.synth);
    auto syn = Vst3Insert::create (L.format, L.synth, si, true, error);
    expect (syn != nullptr && syn->getProblem().isEmpty(), "instrument loads with a stereo output");
    if (syn == nullptr) return;
    syn->prepare (48000.0, 256);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 0);
    engine::ProcessContext ictx; ictx.midi = &midi;
    for (auto& x : l) x = 0.0f;
    for (auto& x : r) x = 0.0f;
    syn->process (ch, 2, 256, ictx);
    expect (rms (l.data(), 256) > 0.1f, "plays the notes it is sent");
    syn->allNotesOff();
    midi.clear();
    syn->process (ch, 2, 256, ictx);
    syn->process (ch, 2, 256, ictx);
    expect (rms (l.data(), 256) < 1e-6f, "all notes off on stop");
}

void testManyOutputs()
{
    section ("Vst3Insert: an instrument that writes to all of its outputs (Omnisphere has 9)");
    juce::VST3PluginFormatHeadless listing;
    juce::OwnedArray<juce::PluginDescription> found;
    listing.findAllTypesForFile (found, juce::File (CAMPUS_TEST_MULTI_OUT).getFullPathName());
    expect (found.size() == 2, "both test instruments are listed (" + juce::String (found.size()) + ")");
    juce::VST3PluginFormat format;
    for (auto* d : found)
    {
        engine::InsertInfo info;
        info.id = "inst"; info.type = "vst3"; info.classId = classIdOf (*d);
        juce::String error;
        auto p = Vst3Insert::create (format, *d, info, true, error);
        expect (p != nullptr && p->getProblem().isEmpty(), d->name + " loads: " + error);
        if (p == nullptr) continue;
        auto& inst = p->getInstance();
        bool allOn = inst.getBusCount (false) == (d->name.contains ("40") ? 40 : 9);
        for (int b = 0; b < inst.getBusCount (false); ++b) allOn = allOn && inst.getBus (false, b)->isEnabled();
        expect (allOn, "every output is on, so every output has memory");
        p->prepare (48000.0, 256);
        std::vector<float> l (256), r (256);
        float* ch[2] { l.data(), r.data() };
        engine::ProcessContext ctx;
        bool right = true;
        for (int n : { 256, 37, 1, 200, 256 })   // the engine also asks for short blocks
        {
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            p->process (ch, 2, n, ctx);
            for (int i = 0; i < 256; ++i)
                right = right && juce::exactlyEqual (l[(size_t) i], i < n ? 0.25f : 0.0f) && juce::exactlyEqual (r[(size_t) i], l[(size_t) i]);
        }
        expect (right, "the track hears output 1 only, at every block length");
    }
}

// ---- In a song: engine, save, reopen, missing --------------------------------------------------------

struct SongRig
{
    juce::File parent, songDir;
    std::unique_ptr<SongDocument> doc;
    std::unique_ptr<SongEditor> ed;
    juce::String synthTrack, pattern;

    explicit SongRig (const juce::String& name)
    {
        parent = scratch (name);
        SongFolder::create (parent, name, songDir);
        doc = createNewSong ({ name, 48000, false, false });
        ed = std::make_unique<SongEditor> (*doc);
        ed->setPlayMode (PlayMode::song);
    }

    /** An instrument track on the test synth: one note (A4) for the first bar. */
    void addSynth (const juce::PluginDescription& synth)
    {
        synthTrack = ed->addTrack (TrackType::instrument, "Keys");
        ed->setInstrument (synthTrack, refOf (synth));
        const auto row = ed->addRow (synthTrack, "Keys", RowKind::note, "", 69);
        pattern = ed->addPattern (synthTrack, "Riff");
        ed->addNote (pattern, row, 0, 3840, 100, 69);
        ed->addPatternClip (doc->getSong().findTrack (synthTrack).getLanes().front().getId(), pattern, 0);
    }
    juce::String masterId() { for (auto& t : doc->getSong().getTracks()) if (t.getType() == TrackType::master) return t.getId(); return {}; }
};

void testSong (Loaded& L)
{
    if (! L.ok) return;
    section ("In a song: VST3 instrument and insert in the engine, state saved per Spec 2");
    SongRig rig ("song");
    rig.addSynth (L.synth);
    auto inst = rig.doc->getSong().findTrack (rig.synthTrack).getInstrument();
    expect (inst.getType() == InsertType::vst3 && inst.getClassId() == classIdOf (L.synth) && inst.getPluginName() == "Campus Test Synth",
            "the track's instrument names the plug-in by class id, with readable hints");
    const auto fxId = rig.ed->setInsertPlugin (rig.synthTrack, 0, refOf (L.fx));
    expect (fxId.isNotEmpty(), "an effect in insert 1");
    expect (rig.doc->getUndoManager().canUndo(), "an undo step");

    engine::Engine eng (withVst3 ({}, L.catalog, L.format));
    eng.prepare (48000.0, 256, 0, 2);
    eng.core().setDeviceRunning (true);
    eng.attach (*rig.doc, rig.songDir);
    eng.rebuildNow();
    auto fxProc = std::dynamic_pointer_cast<Vst3Insert> (eng.findProcessor (fxId));
    auto synProc = std::dynamic_pointer_cast<Vst3Insert> (eng.findProcessor (inst.getId()));
    expect (fxProc != nullptr && synProc != nullptr, "the engine made both from the catalog");
    eng.play();
    juce::AudioBuffer<float> out (2, 256);
    float peak = 0;
    for (int b = 0; b < 40; ++b)
    {
        out.clear();
        eng.diskReader().serviceAllNow();
        eng.core().process (nullptr, 0, out.getArrayOfWritePointers(), 2, 256);
        eng.service();
        peak = juce::jmax (peak, out.getMagnitude (0, 256));
    }
    expect (peak > 0.1f, "the VST3 instrument is heard through the master (peak " + juce::String (peak, 3) + ")");
    eng.stop();

    // The user turns the gain down in the plug-in's window; the window writes the state.
    if (fxProc != nullptr)
    {
        fxProc->getInstance().setStateInformation (L.fxState (-12.0f).getData(), (int) L.fxState (-12.0f).getSize());
        SongEditor (*rig.doc).setVst3State (fxId, fxProc->getState());
    }
    exporting::ExportSettings es; es.bits = 16; es.mixOnly = true;
    SongEditor (*rig.doc).setExportSettings (es.toVar());
    SongFolder folder (rig.songDir);
    expect (folder.save (*rig.doc, "Campus tests").wasOk(), "saved");
    const auto stateFile = rig.songDir.getChildFile ("Plugins").getChildFile (fxId + ".vst3state");
    expect (stateFile.existsAsFile(), "Plugins/<insert id>.vst3state written");
    juce::MemoryBlock onDisk;
    stateFile.loadFileAsData (onDisk);
    expect (onDisk == L.fxState (-12.0f), "the plug-in's own bytes, untouched");
    eng.detach();

    auto loaded = SongFolder::loadFile (folder.getSessionFile());
    expect (loaded.result.wasOk(), "reopened");
    if (loaded.result.failed()) return;
    auto& doc2 = *loaded.doc;
    const auto esBack = exporting::ExportSettings::fromVar (doc2.getSong().state[P::exportSettings]);
    expect (esBack.bits == 16 && esBack.mixOnly, "export settings are saved with the song (Spec 12)");
    engine::Engine eng2 (withVst3 ({}, L.catalog, L.format));
    eng2.prepare (48000.0, 256, 0, 2);
    eng2.attach (doc2, rig.songDir);
    eng2.rebuildNow();
    auto again = std::dynamic_pointer_cast<Vst3Insert> (eng2.findProcessor (fxId));
    expect (again != nullptr && again->getState() == L.fxState (-12.0f), "reopened with the same state");
    eng2.detach();

    section ("Missing plug-in: slot kept, state kept, audio passes through (Spec 2, Spec 11)");
    PluginCatalog empty (scratch ("empty").getChildFile ("plugins.json"));
    engine::Engine eng3 (withVst3 ({}, empty, L.format));
    eng3.prepare (48000.0, 256, 0, 2);
    eng3.attach (doc2, rig.songDir);
    eng3.rebuildNow();
    expect (eng3.findProcessor (fxId) == nullptr, "no processor for a plug-in this PC does not have");
    eng3.detach();
    auto ins = doc2.getSong().findTrack (rig.synthTrack).getStrip().getInsertInSlot (0);
    expect (ins.isValid() && ins.getPluginName() == "Campus Test Fx", "the slot keeps its name for \"missing\"");
    auto otherDir = scratch ("missing-copy");
    expect (SongFolder (rig.songDir).save (doc2, "Campus tests").wasOk(), "saved again without the plug-in loaded");
    juce::MemoryBlock still;
    stateFile.loadFileAsData (still);
    expect (still == L.fxState (-12.0f), "its state is written back unchanged");

    section ("Instrument back to Talent Show");
    SongEditor ed2 (doc2);
    ed2.setInstrument (rig.synthTrack);
    expect (doc2.getSong().findTrack (rig.synthTrack).getInstrument().getType() == InsertType::talentShow, "Talent Show again");
    expect (! doc2.getSong().findTrack (rig.synthTrack).getRows().empty(), "rows and patterns stay");
    doc2.undoLast();
    expect (doc2.getSong().findTrack (rig.synthTrack).getInstrument().getType() == InsertType::vst3, "undo brings the VST3 back");
}

// ---- Export -------------------------------------------------------------------------------------

struct Exported
{
    juce::Result result = juce::Result::ok();
    juce::File file;
    exporting::Report report;
    int latency = 0;
    juce::AudioBuffer<float> audio;
};

Exported runExport (SongRig& rig, Loaded& L, exporting::ExportSettings s, const juce::String& name, bool cancelHalfway = false)
{
    Exported e;
    Exporter::Job job;
    job.doc = rig.doc.get();
    job.songFolder = rig.songDir;
    job.factory = withVst3 ({}, L.catalog, L.format);
    job.settings = s;
    engine::SnapshotOptions opts;
    const auto snap = engine::makeSnapshot (rig.doc->getSong(), rig.songDir, opts);
    job.range = exporting::rangeFor (s.range, snap.contentEnd, { snap.loopStart, snap.loopEnd }, { 0, 48000 });
    e.file = rig.songDir.getChildFile ("Exports").getChildFile (name);
    job.target = e.file;
    Exporter ex (job);
    e.result = ex.begin();
    if (e.result.failed()) return e;
    if (cancelHalfway)
    {
        ex.renderSome (1);
        expect (e.file.getSiblingFile (e.file.getFileName() + ".partial").existsAsFile(), "a partial file while rendering");
        ex.cancel();
    }
    while (ex.renderSome (20)) {}
    e.result = ex.getResult();
    e.report = ex.getReport();
    e.latency = ex.getTrimmedLatency();
    if (e.result.wasOk())
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (e.file.createInputStream().release(), true));
        if (r != nullptr)
        {
            e.audio.setSize (2, (int) r->lengthInSamples);
            r->read (&e.audio, 0, (int) r->lengthInSamples, 0, true, true);
        }
    }
    return e;
}

void testExport (Loaded& L)
{
    if (! L.ok) return;
    section ("Export: whole song through the master, latency trimmed, tail auto (Spec 12)");
    SongRig rig ("export");
    rig.addSynth (L.synth);
    // The master gets the test effect with 300 samples of latency (like Honor Roll's lookahead).
    const auto masterFx = rig.ed->setInsertPlugin (rig.masterId(), 0, refOf (L.fx));
    rig.ed->setVst3State (masterFx, L.fxState (0.0f, false, 300));
    // A loop that must be ignored.
    rig.ed->setLoop (0, 960, true);

    exporting::ExportSettings s;
    auto e = runExport (rig, L, s, "Song (Master).wav");
    expect (e.result.wasOk(), "exported: " + e.result.getErrorMessage());
    const auto bar = (int) rig.doc->getSong().getTempoMap().ticksToSamples (3840);
    expect (e.latency >= 300, "the master effect's latency is compensated (" + juce::String (e.latency) + ")");
    const int len = e.audio.getNumSamples();
    expect (len >= bar + 48000 && len < bar + 48000 + 4800, "one bar, then the automatic tail ends after 1 s of quiet; loop ignored (" + juce::String (len) + " vs bar " + juce::String (bar) + ")");
    // The note starts at sample 0: no 300-sample gap at the start of the file.
    int firstSound = -1;
    for (int i = 0; i < len && firstSound < 0; ++i) if (std::abs (e.audio.getSample (0, i)) > 1.0e-4f) firstSound = i;
    expect (firstSound >= 0 && firstSound < 4, "the first sample of the file is the first sample of the song (sound starts at "
            + juce::String (firstSound) + ")");
    expect (e.audio.getMagnitude (0, bar / 2, 480) > 0.2f, "the note is in the file");
    expect (std::abs (e.report.truePeakDb - juce::Decibels::gainToDecibels (0.25)) < 1.0, "true peak measured from the file ("
            + juce::String (e.report.truePeakDb, 2) + " dBTP)");
    expect (e.report.integratedLufs < -5.0 && e.report.integratedLufs > -30.0, "integrated loudness measured (" + juce::String (e.report.integratedLufs, 1) + " LUFS)");
    expect (e.report.bits == 24 && e.report.fileName == "Exports/Song (Master).wav", "report names the file inside the song folder");
    expect (! e.file.getSiblingFile (e.file.getFileName() + ".partial").exists(), "no partial file left behind");

    section ("Export: Mix only skips the master's inserts");
    rig.ed->setVst3State (masterFx, L.fxState (-24.0f, false, 300));
    auto master = runExport (rig, L, s, "quiet.wav");
    s.mixOnly = true;
    auto mix = runExport (rig, L, s, "Song (Mix).wav");
    expect (master.result.wasOk() && mix.result.wasOk(), "both rendered");
    expect (std::abs (mix.audio.getSample (0, 1)) > 1.0e-3f, "no fade-in at bar 1 (a new graph's 5 ms fade is rendered before the song starts)");
    expect (mix.report.truePeakDb - master.report.truePeakDb > 20.0, "the master's -24 dB is not in the Mix-only file");
    expect (mix.latency < 300, "nor its latency");

    section ("Export: 16-bit with dither, fixed tail, loop range, cancel");
    s = {};
    s.bits = 16;
    s.tail = exporting::ExportSettings::Tail::fixed;
    s.tailSeconds = 0.5;
    auto d16 = runExport (rig, L, s, "16.wav");
    expect (d16.result.wasOk() && d16.audio.getNumSamples() == bar + 24000, "16-bit, one bar plus 0.5 s of tail exactly");
    float tailPeak = d16.audio.getMagnitude (0, bar + 12000, 12000);
    expect (tailPeak > 0.0f && tailPeak < 3.0f / 32768.0f, "the silent tail carries only dither");

    s = {};
    s.range = exporting::ExportSettings::Range::loop;
    s.tail = exporting::ExportSettings::Tail::off;
    auto loop = runExport (rig, L, s, "loop.wav");
    expect (loop.result.wasOk() && loop.audio.getNumSamples() == (int) rig.doc->getSong().getTempoMap().ticksToSamples (960),
            "loop range: exactly the loop, no tail");

    auto cancelled = runExport (rig, L, {}, "cancelled.wav", true);
    expect (! rig.songDir.getChildFile ("Exports").getChildFile ("cancelled.wav").exists()
            && ! rig.songDir.getChildFile ("Exports").getChildFile ("cancelled.wav.partial").exists(), "Cancel deletes the partial file");

    SongRig empty ("export-empty");
    auto none = runExport (empty, L, {}, "none.wav");
    expect (none.result.failed() && none.result.getErrorMessage().contains ("empty"), "an empty song says so");
}

// ---- Render in place (Spec 21) ------------------------------------------------------------------

struct RenderRun
{
    juce::Result result = juce::Result::ok();
    render::Rendered rendered;
    float gain = 1.0f;
    juce::AudioBuffer<float> audio;
};

RenderRun runRender (SongRig& rig, Loaded& L, const render::Plan& plan, bool cancelHalfway = false)
{
    RenderRun out;
    Renderer::Job job;
    job.doc = rig.doc.get();
    job.songFolder = rig.songDir;
    job.factory = withVst3 ({}, L.catalog, L.format);
    job.plan = plan;
    Renderer r (job);
    out.result = r.begin();
    if (out.result.failed()) return out;
    if (cancelHalfway)
    {
        r.renderSome (1);
        r.cancel();
    }
    while (r.renderSome (20)) {}
    out.result = r.getResult();
    out.rendered = r.getRendered();
    out.gain = r.getAppliedGain();
    if (out.result.wasOk())
    {
        juce::WavAudioFormat wav;
        auto file = rig.songDir.getChildFile (out.rendered.file.file);
        std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (file.createInputStream().release(), true));
        if (rd != nullptr)
        {
            out.audio.setSize ((int) rd->numChannels, (int) rd->lengthInSamples);
            rd->read (&out.audio, 0, (int) rd->lengthInSamples, 0, true, true);
        }
    }
    return out;
}

render::Plan onePlan (SongRig& rig, const render::Request& r, render::Scope scope)
{
    std::vector<render::Plan> plans;
    auto res = render::plan (rig.doc->getSong(), r, scope, plans);
    expect (res.wasOk() && plans.size() == 1, "planned: " + res.getErrorMessage());
    return plans.empty() ? render::Plan() : plans.front();
}

void testRender (Loaded& L)
{
    if (! L.ok) return;
    section ("Render in place: a pattern clip through the real engine (Spec 21)");
    SongRig rig ("render");
    rig.addSynth (L.synth);
    const auto fxId = rig.ed->setInsertPlugin (rig.synthTrack, 0, refOf (L.fx));
    rig.ed->setVst3State (fxId, L.fxState (-12.0f));
    rig.ed->setFader (rig.synthTrack, -6.0);
    rig.ed->setPan (rig.synthTrack, -0.5);
    const auto clipId = rig.doc->getSong().findTrack (rig.synthTrack).getLanes().front().getClips().front().getId();
    const auto bar = (int) rig.doc->getSong().getTempoMap().ticksToSamples (3840);

    render::Request req;
    req.trackId = rig.synthTrack;
    req.clipIds = { clipId };
    auto with = runRender (rig, L, onePlan (rig, req, render::Scope::withInserts));
    auto dry = runRender (rig, L, onePlan (rig, req, render::Scope::clipOnly));
    expect (with.result.wasOk() && dry.result.wasOk(), "both rendered: " + with.result.getErrorMessage() + dry.result.getErrorMessage());
    if (with.result.failed() || dry.result.failed()) return;
    expect (with.rendered.file.file == "Audio/Keys R1.wav" && dry.rendered.file.file == "Audio/Keys R2.wav", "Audio/<Track> R<n>.wav, never replacing ("
            + with.rendered.file.file + ")");
    expect (with.rendered.file.channels == 1 && with.audio.getNumChannels() == 1, "the synth plays the same in both sides, so the file is mono");
    expect (with.rendered.file.length >= bar && with.rendered.file.length < bar + 4800, "one bar, the tail trimmed where it falls below -90 dB ("
            + juce::String (with.rendered.file.length) + " vs " + juce::String (bar) + ")");
    expect (with.rendered.file.hash.isNotEmpty(), "hashed like every pool file");
    const float pw = with.audio.getMagnitude (0, bar / 4, bar / 2), pd = dry.audio.getMagnitude (0, bar / 4, bar / 2);
    expect (std::abs (pd - 0.25f) < 0.02f, "Clip only: the instrument alone, fader and pan left out (" + juce::String (pd, 3) + ")");
    expect (std::abs (juce::Decibels::gainToDecibels (pw / pd) + 12.0f) < 0.3f, "With inserts: the effect's -12 dB is in it, the fader's -6 dB is not ("
            + juce::String (juce::Decibels::gainToDecibels (pw / pd), 2) + " dB)");
    int firstSound = -1;
    for (int i = 0; i < with.audio.getNumSamples() && firstSound < 0; ++i) if (std::abs (with.audio.getSample (0, i)) > 1.0e-4f) firstSound = i;
    expect (firstSound >= 0 && firstSound < 4, "the file starts where the clip starts (" + juce::String (firstSound) + ")");

    juce::String newTrack;
    auto applied = render::apply (*rig.doc, onePlan (rig, req, render::Scope::withInserts), with.rendered, &newTrack);
    expect (applied.wasOk() && newTrack.isNotEmpty(), "applied to a new track");
    auto t = rig.doc->getSong().findTrack (newTrack);
    expect (std::abs (t.getStrip().getFaderDb() + 6.0) < 1e-9 && std::abs (t.getStrip().getPan() + 0.5) < 1e-9,
            "the new track has the source's fader and pan, so it sits in the mix at the same level");

    section ("Render in place: a mono audio clip keeps its level (pan law) and bakes its clip gain");
    auto audioDir = rig.songDir.getChildFile ("Audio");
    audioDir.createDirectory();
    auto src = audioDir.getChildFile ("tone.wav");
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (src);
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24));
        juce::AudioBuffer<float> tone (1, 48000);
        for (int i = 0; i < 48000; ++i) tone.setSample (0, i, 0.5f * (float) std::sin (i * 2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0));
        w->writeFromAudioSampleBuffer (tone, 0, 48000);
    }
    const auto gtr = rig.ed->addTrack (TrackType::audio, "Gtr");
    const auto a = rig.ed->addAudioFile ({ "Audio/tone.wav", SongFolder::hashFile (src), 1, 48000 });
    const auto clip = rig.ed->addAudioClip (rig.doc->getSong().findTrack (gtr).getLanes().front().getId(), a, 0, LockMode::time);
    rig.ed->setClipGain (clip, -6.0206);
    render::Request ar;
    ar.trackId = gtr;
    ar.clipIds = { clip };
    auto mono = runRender (rig, L, onePlan (rig, ar, render::Scope::clipOnly));
    expect (mono.result.wasOk() && mono.rendered.file.channels == 1 && mono.rendered.file.length == 48000, "mono in, mono out, the clip's length (no clip FX, no tail)");
    expect (std::abs (mono.gain - juce::MathConstants<float>::sqrt2) < 1e-6f, "the mono pan law's -3 dB is taken back off");
    expect (std::abs (mono.audio.getMagnitude (0, 0, 48000) - 0.25f) < 0.005f, "the file is the clip at its clip gain: 0.5 at -6 dB = 0.25 ("
            + juce::String (mono.audio.getMagnitude (0, 0, 48000), 4) + ")");
    render::apply (*rig.doc, onePlan (rig, ar, render::Scope::clipOnly), mono.rendered);
    Clip c (rig.doc->getSong().findById (clip));
    expect (std::abs (c.getGainDb()) < 1e-9 && rig.doc->getSong().findAudioFile (c.getSource()).getFile() == mono.rendered.file.file, "the clip now plays the render at 0 dB");

    section ("Render in place: Cancel leaves no files");
    const auto before = audioDir.findChildFiles (juce::File::findFiles, false).size();
    auto cancelled = runRender (rig, L, onePlan (rig, req, render::Scope::withInserts), true);
    expect (cancelled.result.failed() && audioDir.findChildFiles (juce::File::findFiles, false).size() == before, "cancelled, nothing left in Audio/");
}

void testCrashMarker()
{
    section ("Crash marker: names the plug-in that was running (Spec 11)");
    auto dir = scratch ("marker");
    auto& m = CrashMarker::get();
    expect (m.open (dir).isEmpty(), "first run: nothing crashed");
    const int a = m.registerName ("Good Verb"), b = m.registerName ("Crashy Synth");
    expect (a == 1 && b == 2 && m.registerName ("Good Verb") == 1, "numbers per name");
    m.enter (b);
    // Simulate dying here: open again without close().
    expect (m.open (dir) == "Crashy Synth", "the next launch knows which plug-in it died in");
    expect (m.crashCount ("Crashy Synth") == 1, "counted");
    m.registerName ("Crashy Synth");
    m.enter (1);
    expect (m.open (dir) == "Crashy Synth" && m.crashCount ("Crashy Synth") == 2, "twice: offered for the blocked list");
    expect (! m.diedLoading(), "it was playing, not loading");
    {
        m.registerName ("Playing Fine");
        m.enter (1);
        const CrashMarker::Loading loading ("Crashy Piano");
        expect (m.open (dir) == "Crashy Piano" && m.diedLoading(), "a crash while loading names the plug-in being loaded");
    }
    expect (m.open (dir).isEmpty() && ! m.diedLoading(), "a finished load leaves nothing");
    m.enter (0);
    m.close();
    expect (m.open (dir).isEmpty(), "a normal quit leaves nothing");
    m.close();
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testCatalog();
    testHelper();
    testShell();
    testSlowFiles();
    testBlockOnePlugin();
    {
        Loaded L;
        testInsert (L);
        testManyOutputs();
        testSong (L);
        testExport (L);
        testRender (L);
    }
    testCrashMarker();
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
