// LKA Campus sound browser library tests (Spec 20). AGPLv3.
// Headless: name tags, measurement and fingerprints on the starter kit, the SQLite index,
// scanning, moved files, search speed and grid sound swapping. `--dump` prints the kit's
// measurements (for tuning the type rules).
#include "LibraryIndex.h"
#include "LibraryScanner.h"
#include "SoundSwap.h"
#include <cstdio>
#include <map>

// Some checks compare exact values on purpose (BPMs read from names).
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

using namespace campus::library;

namespace
{
int failures = 0, checks = 0;

void expect (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok) { ++failures; std::printf ("  [FAIL] %s\n", what.toRawUTF8()); }
}
void section (const char* name) { std::printf ("%s\n", name); }

juce::File kitFolder() { return juce::File (CAMPUS_STARTER_KIT_SOURCE); }

/** The kit file's group as the starter kit names it ("kick-1-..." -> "kick", "ohat" -> "open hat"). */
juce::String kitType (const juce::File& f)
{
    const auto p = f.getFileName().upToFirstOccurrenceOf ("-", false, false);
    if (p == "ohat") return "open hat";
    return p;
}

juce::File scratch (const juce::String& name)
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("CampusLibraryTests").getChildFile (name);
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

juce::AudioBuffer<float> load (const juce::File& f, double& rate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    rate = r->sampleRate;
    return b;
}

/** Linear-interpolated speed change: ratio > 1 plays faster and higher. */
juce::AudioBuffer<float> respeed (const juce::AudioBuffer<float>& in, double ratio)
{
    const int n = (int) (in.getNumSamples() / ratio);
    juce::AudioBuffer<float> out (in.getNumChannels(), n);
    for (int c = 0; c < in.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i)
        {
            const double p = i * ratio;
            const int a = (int) p;
            const float f = (float) (p - a);
            const float x0 = in.getSample (c, juce::jmin (a, in.getNumSamples() - 1));
            const float x1 = in.getSample (c, juce::jmin (a + 1, in.getNumSamples() - 1));
            out.setSample (c, i, x0 + (x1 - x0) * f);
        }
    return out;
}

void testNames()
{
    section ("Names: words, type, key and BPM from file and folder names");
    auto n = readNames ("808 - Sub Dark (F) 140bpm", { "Drum kits 2025", "808s" });
    expect (n.type == "808", "808 from the file name, got " + n.type);
    expect (n.key == "F", "lone capital F is a key, got " + n.key);
    expect (n.bpm == 140.0, "140bpm");
    expect (n.words.contains ("dark") && n.words.contains ("drum") && n.words.contains ("808s"), "words from both names");

    expect (readNames ("Kick01", {}).type == "kick", "Kick01 splits into kick");
    expect (readNames ("Hard 808 Kick", {}).type == "kick", "a kick named 808 kick is a kick");
    expect (readNames ("Open Hat 3", {}).type == "open hat", "open hat as two words");
    expect (readNames ("ohat-1-boombap", {}).type == "open hat", "starter kit ohat");
    expect (readNames ("Thing 4", { "Snares" }).type == "snare", "folder name gives the type");
    expect (readNames ("Rim 2", { "Snares" }).type == "perc", "file name beats folder name");

    auto loop = readNames ("Dusty Keys Loop Cmin 90", {});
    expect (loop.type == "loop" && loop.saysLoop, "loop named loop");
    expect (loop.key == "Cm", "Cmin -> Cm, got " + loop.key);
    expect (loop.bpm == 90.0, "bare 90 in a loop name is its BPM");
    expect (readNames ("Pad 90", {}).bpm == 0.0, "bare numbers in one-shot names aren't BPMs");

    expect (keyFromWords ({ "C#", "minor" }) == "C#m", "C# minor");
    expect (keyFromWords ({ "Ebm" }) == "D#m", "Ebm written with sharps");
    expect (keyFromWords ({ "Bb" }) == "A#", "Bb");
    expect (keyFromWords ({ "a", "bass", "dark" }).isEmpty(), "lower-case a and words starting with a-g aren't keys");
    expect (keyFromWords ({ "Am" }) == "Am", "Am");

    std::vector<int> cMinor { 0, 2, 3, 5, 7, 8, 10 };
    expect (keyFits ("G", false, cMinor) && ! keyFits ("E", false, cMinor), "one-shot notes in C minor");
    expect (keyFits ("Cm", true, cMinor) && keyFits ("D#", true, cMinor) && ! keyFits ("C", true, cMinor), "loop keys: Cm and Eb fit C minor, C major doesn't");
}

void testKitMeasurements (bool dump)
{
    section ("Measurement: the starter kit's types from the sound alone");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    auto files = kitFolder().findChildFiles (juce::File::findFiles, false, "*.wav");
    files.sort();
    expect (files.size() == 26, "26 kit sounds found");
    int right = 0;
    for (auto& f : files)
    {
        const auto m = analyseFile (f, fm);
        const bool ok = m.type == kitType (f);
        right += ok ? 1 : 0;
        if (dump || ! ok)
            std::printf ("  %-26s %-9s len %.2f snd %.2f att %5.1fms dec %.2f cen %6.0f flat %.3f pitch %6.1f ons %d bursts %d low %.2f hflat %.2f key %s%s\n",
                         f.getFileName().toRawUTF8(), m.type.toRawUTF8(), m.lengthSec, m.soundSec, m.attackMs, m.decaySec,
                         m.centroidHz, m.flatness, m.pitchHz, m.onsets, m.attackBursts, m.lowRatio, m.highFlatness, m.key.toRawUTF8(), ok ? "" : "   <- guessed wrong");
        expect (m.ok && (int) m.fingerprint.size() == fingerprintSize, f.getFileName() + " measured");
    }
    std::printf ("  %d of %d types right from the sound alone\n", right, files.size());
    expect (right >= 20, "at least 20 of 26 kit types guessed from the sound alone");

    // Tonal sounds: 808s are tuned to C2 and keys to C4 (starter kit README).
    for (auto name : { "808-1-short.wav", "808-2-long.wav" })
    {
        const auto m = analyseFile (kitFolder().getChildFile (name), fm);
        expect (m.key == "C", juce::String (name) + " measures as C, got " + m.key + " (" + juce::String (m.pitchHz, 1) + " Hz)");
    }
}

/** Kit plus variations: at -12 dB, at 44.1 kHz, a semitone up, with a noise floor. */
struct Labelled { juce::String type, name; std::vector<float> fp; };

std::vector<Labelled> labelledSet()
{
    std::vector<Labelled> set;
    auto files = kitFolder().findChildFiles (juce::File::findFiles, false, "*.wav");
    files.sort();
    juce::Random rnd (7);
    for (auto& f : files)
    {
        double rate = 0;
        const auto b = load (f, rate);
        auto add = [&] (const juce::String& variant, const juce::AudioBuffer<float>& buf, double r)
        {
            set.push_back ({ kitType (f), f.getFileNameWithoutExtension() + variant, analyse (buf, r).fingerprint });
        };
        add ("", b, rate);
        auto quiet = b; quiet.applyGain (0.25f);
        add (" -12dB", quiet, rate);
        add (" 44k1", respeed (b, rate / 44100.0), 44100.0);
        add (" +1st", respeed (b, std::pow (2.0, 1.0 / 12.0)), rate);
        auto noisy = b;
        for (int c = 0; c < noisy.getNumChannels(); ++c)
            for (int i = 0; i < noisy.getNumSamples(); ++i)
                noisy.addSample (c, i, (rnd.nextFloat() * 2.0f - 1.0f) * 0.003f);
        add (" noise", noisy, rate);
    }
    return set;
}

void testSoundAlike()
{
    section ("Sound-alike: nearest fingerprints share type; level doesn't matter (Spec 20 target)");
    const auto set = labelledSet();
    int queries = 0, good = 0, levelOk = 0, levelQueries = 0;
    for (size_t i = 0; i < set.size(); ++i)
    {
        std::vector<std::pair<float, size_t>> d;
        for (size_t j = 0; j < set.size(); ++j)
            if (j != i) d.push_back ({ distance (set[i].fp, set[j].fp), j });
        std::sort (d.begin(), d.end());
        int same = 0;
        for (int k = 0; k < 5; ++k) same += set[d[(size_t) k].second].type == set[i].type ? 1 : 0;
        ++queries;
        if (same >= 4) ++good;
        if (set[i].name.endsWith (" -12dB"))
        {
            ++levelQueries;
            const auto original = set[i].name.upToLastOccurrenceOf (" -12dB", false, false);
            if (set[d.front().second].name == original) ++levelOk;
            else std::printf ("  %s: nearest is %s\n", set[i].name.toRawUTF8(), set[d.front().second].name.toRawUTF8());
        }
    }
    std::printf ("  %d of %d queries have 4 or more of 5 nearest of the same type (any type searched)\n", good, queries);
    expect (good * 10 >= queries * 8, "at least 80% of queries: 4 of 5 nearest share the type");
    expect (levelOk == levelQueries, "every sound at -12 dB finds itself first (" + juce::String (levelOk) + " of " + juce::String (levelQueries) + ")");
}

/** A library folder made of the kit in subfolders, so names and folders both matter. */
juce::File makeLibraryFolder (const juce::String& name)
{
    auto dir = scratch (name);
    for (auto& f : kitFolder().findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        const auto group = kitType (f);
        const auto to = dir.getChildFile ("Kit 2025").getChildFile (group + "s").getChildFile (f.getFileName());
        to.getParentDirectory().createDirectory();
        f.copyFileTo (to);
    }
    return dir;
}

void testIndexAndScan()
{
    section ("Index: scan, rescan, search, filters, user tags, moved and deleted files");
    auto root = scratch ("index");
    auto lib = makeLibraryFolder ("index-files");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    LibraryIndex index;
    expect (index.open (root.getChildFile ("Library.db")).wasOk(), "opens a new database");
    index.addPlace (lib, "user");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto r = scanPlace (index, lib, fm);
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::printf ("  scanned %d files in %.0f ms (%.1f ms each; 10,000 one-shots ~ %.0f s)\n", r.files, ms, ms / r.files, ms / r.files * 10.0);
    expect (r.files == 26 && r.measured == 26 && r.failed == 0, "26 files measured");
    expect (ms / r.files < 40.0, "under 40 ms a one-shot (Spec 20 target: 10,000 in under 3 minutes)");
    expect (index.size() == 26, "26 rows");

    auto again = scanPlace (index, lib, fm);
    expect (again.measured == 0 && again.unchanged == 26, "a rescan measures nothing unchanged");

    Query q;
    q.text = "kick";
    expect (index.search (q).size() == 4, "search 'kick' finds the 4 kicks");
    q.text = "trap kick";
    expect (index.search (q).size() == 2, "several words must all match (2 trap kicks)");
    q.text = "kit 2025";
    expect (index.search (q).size() == 26, "folder names match");
    q = {};
    q.type = "808";
    const auto eights = index.search (q);
    expect (eights.size() == 3, "type filter: 3 808s");
    expect (! eights.empty() && eights.front().key == "C", "808 key from the sound: C");
    q = {};
    q.key = Query::Key::fitsSong;
    q.songScale = { 0, 2, 3, 5, 7, 8, 10 };   // C minor
    for (auto& s : index.search (q)) expect (keyFits (s.key, s.isLoop(), q.songScale), s.name + " fits C minor");
    q = {};
    q.place = lib.getFullPathName();
    expect (index.search (q).size() == 26, "place filter");

    auto kick = index.findByPath (lib.getChildFile ("Kit 2025/kicks/kick-1-trap-punch.wav").getFullPathName());
    expect (kick.has_value() && kick->guessed(), "kick found by path, tags guessed (grey)");
    if (! kick.has_value()) return;
    index.setFavourite (kick->id, true);
    index.addTag (kick->id, "Zingy");
    index.setType (kick->id, "perc");
    q = {};
    q.place = favouritesPlace;
    expect (index.search (q).size() == 1, "favourites");
    q = {};
    q.text = "zingy";
    expect (index.search (q).size() == 1, "user tag is searchable");
    kick = index.find (kick->id);
    expect (kick->type == "perc" && kick->typeByUser && ! kick->guessed(), "a user's type wins and is no longer grey");

    // Rescan after a content change keeps the user's type (a user's tag always wins).
    index.removeTag (kick->id, "trap");
    expect (! index.find (kick->id)->tags().contains ("trap"), "a name word can be taken off the tags");

    // Move the file: same content, new path. It keeps its tags and favourite.
    const auto oldFile = kick->file();
    const auto newFile = lib.getChildFile ("Moved").getChildFile ("punchy.wav");
    newFile.getParentDirectory().createDirectory();
    expect (oldFile.moveFileTo (newFile), "moved the kick");
    scanPlace (index, lib, fm);
    auto moved = index.findByPath (newFile.getFullPathName());
    expect (moved.has_value() && moved->favourite && moved->userTags.contains ("zingy") && moved->type == "perc",
            "a moved file keeps its favourite, tags and type");
    expect (moved.has_value() && moved->id == kick->id, "and its row");
    expect (! index.findByPath (oldFile.getFullPathName()).has_value(), "the old path is gone");
    expect (index.size() == 26, "still 26 sounds");

    // Delete a file without user data: its row goes.
    lib.getChildFile ("Kit 2025/hats/hat-1-trap-tight.wav").deleteFile();
    scanPlace (index, lib, fm);
    expect (index.size() == 25, "a deleted file leaves the index");

    // Deleted with user data: kept as missing, comes back with its data when the file returns.
    index.setFavourite (index.findByPath (lib.getChildFile ("Kit 2025/claps/clap-1-trap-stack.wav").getFullPathName())->id, true);
    const auto clap = lib.getChildFile ("Kit 2025/claps/clap-1-trap-stack.wav");
    const auto parked = root.getChildFile ("parked.wav");
    clap.moveFileTo (parked);
    scanPlace (index, lib, fm);
    expect (index.size() == 24, "missing files aren't listed");
    lib.getChildFile ("Back").createDirectory();
    expect (parked.moveFileTo (lib.getChildFile ("Back").getChildFile ("clap again.wav")), "file comes back");
    scanPlace (index, lib, fm);
    auto back = index.findByPath (lib.getChildFile ("Back").getChildFile ("clap again.wav").getFullPathName());
    expect (back.has_value() && back->favourite, "a returning file picks up its favourite");

    // Prefs, and reopening loads everything back.
    index.setPref ("kind", "loops");
    {
        LibraryIndex reopened;
        expect (reopened.open (root.getChildFile ("Library.db")).wasOk(), "reopens");
        expect (reopened.size() == index.size(), "same rows after reopening");
        expect (reopened.pref ("kind") == "loops", "prefs kept");
        expect (reopened.places().size() == 1 && reopened.places().front().sounds == index.size(), "places and counts kept");
        auto m2 = reopened.findByPath (newFile.getFullPathName());
        expect (m2.has_value() && m2->fingerprint.size() == (size_t) fingerprintSize, "fingerprints kept");
    }
    index.removePlace (lib.getFullPathName());
    expect (index.size() == 0 && index.places().empty(), "removing a place forgets its sounds");
}

void testFolderTree()
{
    section ("Folders: a scanned folder keeps its subfolder tree; search still spans everything");
    auto root = scratch ("tree");
    auto lib = makeLibraryFolder ("tree-files");
    // A deeper level and a loose file at the top: Kit 2025/kicks/Hard/..., and Loose/top.wav.
    const auto kicks = lib.getChildFile ("Kit 2025/kicks");
    kicks.getChildFile ("Hard").createDirectory();
    expect (kicks.getChildFile ("kick-3-trap-hard.wav").moveFileTo (kicks.getChildFile ("Hard/kick-3-trap-hard.wav")), "made a deeper folder");
    expect (kicks.getChildFile ("kick-1-trap-punch.wav").copyFileTo (lib.getChildFile ("top punch.wav")), "a file at the top");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    LibraryIndex index;
    index.open (root.getChildFile ("Library.db"));
    index.addPlace (lib, "user");
    scanPlace (index, lib, fm);
    expect (index.size() == 27, "27 sounds");

    Query q;
    q.place = lib.getFullPathName();
    auto top = index.childFolders (q);
    expect (top.size() == 1 && top.front().name == "Kit 2025" && top.front().path == "Kit 2025" && top.front().sounds == 26
            && top.front().hasChildren, "the top holds one folder, Kit 2025, with 26 sounds below it");
    q.recursive = false;
    auto here = index.search (q);
    expect (here.size() == 1 && here.front().name == "top punch", "only the loose file sits directly at the top");

    q.folder = "Kit 2025";
    auto groups = index.childFolders (q);
    juce::StringArray names;
    for (auto& f : groups) names.add (f.name);
    expect (names.joinIntoString (",") == "808s,claps,hats,keyss,kicks,open hats,percs,snares", "Kit 2025's subfolders in name order: " + names.joinIntoString (","));
    expect (index.search (q).empty(), "no sounds sit directly in Kit 2025");

    q.folder = "Kit 2025/kicks";
    auto kickKids = index.childFolders (q);
    expect (kickKids.size() == 1 && kickKids.front().path == "Kit 2025/kicks/Hard" && kickKids.front().sounds == 1 && ! kickKids.front().hasChildren,
            "kicks holds Hard, with one sound and nothing below");
    expect (index.search (q).size() == 3, "3 kicks directly in kicks");
    q.recursive = true;
    expect (index.search (q).size() == 4, "4 kicks in kicks and below");

    // Search and filters look through the folder and everything below it.
    q = {};
    q.place = lib.getFullPathName();
    q.text = "hard";
    expect (index.search (q).size() == 1, "searching from the top finds the kick two folders down");
    q.place = {};
    q.text = "kick";
    {
        bool deep = false;
        for (auto& k : index.search (q)) deep = deep || k.subfolders == "Kit 2025/kicks/Hard";
        expect (index.search (q).size() >= 4 && deep, "Everywhere: kicks from every depth, the Hard one included");
    }

    // Folder counts follow the filters, and folders with nothing that passes drop out.
    q = {};
    q.place = lib.getFullPathName();
    q.folder = "Kit 2025";
    q.type = "kick";
    auto onlyKicks = index.childFolders (q);
    expect (onlyKicks.size() == 1 && onlyKicks.front().name == "kicks" && onlyKicks.front().sounds == 4, "Type: Kick leaves only kicks (4)");

    // Any depth: a sound six folders down shows up level by level.
    {
        const auto deepDir = lib.getChildFile ("A/B/C/D/E/F");
        deepDir.createDirectory();
        kicks.getChildFile ("kick-2-boombap-knock.wav").copyFileTo (deepDir.getChildFile ("deep kick.wav"));
        scanPlace (index, lib, fm);
        Query d;
        d.place = lib.getFullPathName();
        juce::String walked;
        for (auto folder : { "", "A", "A/B", "A/B/C", "A/B/C/D", "A/B/C/D/E" })
        {
            d.folder = folder;
            auto kids = index.childFolders (d);
            for (auto& k : kids)
                if (k.path.startsWith ("A")) walked << k.name << (k.hasChildren ? "+" : "") << " ";
        }
        expect (walked.trim() == "A+ B+ C+ D+ E+ F", "six levels deep, each with an arrow but the last: " + walked);
        d.folder = "A/B/C/D/E/F";
        d.recursive = false;
        expect (index.search (d).size() == 1, "the sound sits in F");
    }
    // One pass for the whole tree: counts all and matching, own and below, and subfolders.
    {
        Query f;
        f.type = "kick";
        const auto table = index.folderTable (f);
        const auto place = lib.getFullPathName();
        const auto& kit = table.at (folderKey (place, "Kit 2025"));
        expect (kit.ownSounds == 0 && kit.sounds == 26 && kit.matching == 4, "Kit 2025: 26 below, 4 kicks, none of its own");
        const auto& k = table.at (folderKey (place, "Kit 2025/kicks"));
        expect (k.ownSounds == 3 && k.ownMatching == 3 && k.children.joinIntoString (",") == "Hard", "kicks: 3 of its own, all kicks, and Hard");
        const auto& snares = table.at (folderKey (place, "Kit 2025/snares"));
        expect (snares.matching == 0 && snares.ownSounds == 4, "snares: none pass Type: Kick");
        expect (table.at (folderKey (place, "A/B/C/D/E")).children.joinIntoString (",") == "F", "deep folders too");
    }
    expect (parentFolder ("Kit 2025/kicks/Hard") == "Kit 2025/kicks" && parentFolder ("Kit 2025").isEmpty(), "parentFolder");
}

void testSwap()
{
    section ("Swap on the grid: Alt+Down walks sound-alikes, Alt+Up comes back (Spec 20)");
    auto root = scratch ("swap");
    auto lib = makeLibraryFolder ("swap-files");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    LibraryIndex index;
    index.open (root.getChildFile ("Library.db"));
    index.addPlace (lib, "user");
    scanPlace (index, lib, fm);

    const auto start = lib.getChildFile ("Kit 2025/kicks/kick-1-trap-punch.wav").getFullPathName();
    SwapChain chain;
    auto up = swapSound (index, chain, start, -1);
    expect (up.path.isEmpty() && up.message.contains ("started"), "Alt+Up at the start does nothing");
    auto a = swapSound (index, chain, start, 1);
    expect (a.path.isNotEmpty() && a.path != start, "Alt+Down gives another sound");
    expect (index.findByPath (a.path)->type == "kick", "of the same type");
    auto b = swapSound (index, chain, a.path, 1);
    auto c = swapSound (index, chain, b.path, 1);
    expect (b.path != a.path && c.path != b.path && c.path != start, "each press a new kick");
    auto d = swapSound (index, chain, c.path, 1);
    expect (d.path.isEmpty() && d.message.contains ("last"), "after the 3 other kicks, nothing further");
    auto back1 = swapSound (index, chain, c.path, -1);
    expect (back1.path == b.path, "Alt+Up goes back one");
    auto back2 = swapSound (index, chain, a.path, -1);
    expect (back2.path == start, "and back to where it started");
    SwapChain fresh;
    auto none = swapSound (index, fresh, "/not/in/library.wav", 1);
    expect (none.path.isEmpty() && none.message.contains ("isn't in"), "a sound outside the library says so");
}

void testSearchSpeed()
{
    section ("Search speed: 100,000 sounds (Spec 20 target: under 50 ms)");
    auto root = scratch ("speed");
    LibraryIndex index;
    index.open (root.getChildFile ("Library.db"));
    auto place = root.getChildFile ("Big");
    index.addPlace (place, "user");
    juce::Random rnd (3);
    static const char* adj[] = { "dark", "hard", "dusty", "bright", "punchy", "soft", "lofi", "big", "tight", "wet" };
    index.beginBatch();
    for (int i = 0; i < 100000; ++i)
    {
        const auto& type = types()[i % types().size()];
        NameInfo names;
        names.type = type;
        names.words = { type, adj[rnd.nextInt (10)], adj[rnd.nextInt (10)], "pack" + juce::String (i % 300) };
        Measurements m;
        m.ok = true;
        m.type = type;
        m.lengthSec = 1.0;
        m.fingerprint.resize ((size_t) fingerprintSize);
        for (auto& v : m.fingerprint) v = rnd.nextFloat();
        const auto f = place.getChildFile ("pack" + juce::String (i % 300)).getChildFile (type + " " + juce::String (i) + ".wav");
        index.store (f, place.getFullPathName(), 1000, 1, juce::String::toHexString ((juce::int64) i), names, m);
    }
    index.endBatch();
    expect (index.size() == 100000, "100,000 rows");
    Query q;
    q.text = "dark";   // warms the sorted order once
    index.search (q, 500);
    double worst = 0;
    for (auto text : { "d", "da", "dar", "dark", "dark ki", "dark kick", "dusty snare pack12", "zzz" })
    {
        q.text = text;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto res = index.search (q, 2000);
        worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - t0);
    }
    q = {};
    q.type = "808";
    q.text = "punchy";
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    index.search (q, 2000);
    worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - t0);
    std::printf ("  slowest search while typing: %.1f ms\n", worst);
    expect (worst < 50.0, "every search under 50 ms");
    auto one = index.search ({}, 1).front();
    t0 = juce::Time::getMillisecondCounterHiRes();
    auto sim = index.similar (one, true, 50);
    const auto simMs = juce::Time::getMillisecondCounterHiRes() - t0;
    std::printf ("  Similar across 100,000: %.1f ms\n", simMs);
    expect (sim.size() == 50 && simMs < 100.0, "Similar answers in under 100 ms");

    // The browser's tree, the top open: one childFolders for the top, then for each of the 300
    // folders shown, its own childFolders and a check for sounds of its own.
    {
        Query t;
        t.place = place.getFullPathName();
        t0 = juce::Time::getMillisecondCounterHiRes();
        auto kids = index.childFolders (t);
        for (auto& k : kids)
        {
            Query c = t;
            c.folder = k.path;
            index.childFolders (c);
            c.recursive = false;
            index.search (c, 1);
        }
        const auto oldMs = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("  tree, a pass per folder (%d folders): %.1f ms\n", (int) kids.size(), oldMs);
        Query f;
        f.type = "kick";
        t0 = juce::Time::getMillisecondCounterHiRes();
        const auto table = index.folderTable (f);
        const auto tableMs = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("  tree, one folderTable pass: %.1f ms\n", tableMs);
        expect (tableMs < 100.0, "the whole tree's counts in under 100 ms at 100,000 sounds");
        const auto top = table.find (folderKey (place.getFullPathName(), {}));
        expect (top != table.end() && top->second.sounds == 100000 && top->second.children.size() == 300, "top: 100,000 sounds in 300 folders");
        const auto pack = table.find (folderKey (place.getFullPathName(), "pack7"));
        expect (pack != table.end() && pack->second.ownSounds == pack->second.sounds && pack->second.sounds > 300
                && pack->second.matching <= pack->second.sounds, "a pack: all its sounds are its own");
    }
}
} // namespace

int main (int argc, char** argv)
{
    const bool dump = argc > 1 && juce::String (argv[1]) == "--dump";
    testNames();
    testKitMeasurements (dump);
    if (! dump)
    {
        testSoundAlike();
        testIndexAndScan();
        testFolderTree();
        testSwap();
        testSearchSpeed();
    }
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
