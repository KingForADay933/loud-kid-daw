// LKA Campus sound browser (Spec 20). AGPLv3.
#include "BrowserPanel.h"
#include "Tips.h"
#include "NameBox.h"
#include "PatternLogic.h"
#include "PluginHost.h"
#include "StarterKit.h"
#include <SongFolder.h>

namespace campus
{
using library::Sound;

namespace
{
const juce::String favouritesId = library::favouritesPlace;

juce::String lengthText (double sec)
{
    if (sec <= 0) return {};
    if (sec < 10.0) return juce::String (sec, 1) + " s";
    const int s = (int) std::lround (sec);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

struct BpmRange { const char* label; double lo, hi; };
const BpmRange bpmRanges[] {
    { "any", 0, 0 }, { "under 90", 1, 89.99 }, { "90 - 110", 90, 110 }, { "110 - 130", 110, 130 },
    { "130 - 150", 130, 150 }, { "150 and up", 150, 400 },
};
} // namespace

BrowserPanel::BrowserPanel (TimelineState& s) : state (s)
{
    getProperties().set ("help", "Sound browser (F8, Ctrl+F searches): click a sound to hear it, Up / Down to step through, "
                                 "right-click for Similar and tags. Drag onto the timeline or a step grid row.");
    setWantsKeyboardFocus (true);
    search.setTextToShowWhenEmpty ("Search sounds", Pal::muted());
    search.setFont (lkc::Fonts::body (13.0f));
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::black);
    search.setColour (juce::TextEditor::outlineColourId, Pal::outline());
    search.setColour (juce::TextEditor::focusedOutlineColourId, Pal::yellow());
    search.setColour (juce::TextEditor::textColourId, Pal::text());
    search.setIndents (9, 6);
    search.addListener (this);
    search.setSelectAllWhenFocused (true);
    search.setTooltip ("Search sounds by name or tag (Ctrl+F)");
    addAndMakeVisible (search);
    pin.setWantsKeyboardFocus (false);
    pin.setMouseClickGrabsKeyboardFocus (false);
    pin.onClick = [this] { if (onToggleAutoHide) onToggleAutoHide(); };
    addAndMakeVisible (pin);
    setAutoHide (false);
    rebuild();
    startTimer (500);
}

BrowserPanel::~BrowserPanel() { search.removeListener (this); }

juce::File BrowserPanel::capturesFolder()
{
    return SongFolder::defaultSongsDirectory().getSiblingFile ("Captures");
}

void BrowserPanel::setLibrary (library::LibraryIndex* i, library::LibraryScanner* s)
{
    index = i;
    scanner = s;
    loadPrefs();
    runQuery();
}

void BrowserPanel::loadPrefs()
{
    if (index == nullptr) return;
    query.type = index->pref ("browser.type");
    const auto key = index->pref ("browser.key", "any");
    query.key = key == "fits" ? library::Query::Key::fitsSong : key == "any" ? library::Query::Key::any : library::Query::Key::specific;
    query.specificKey = query.key == library::Query::Key::specific ? key : juce::String();
    query.bpmLo = index->pref ("browser.bpmLo", "0").getDoubleValue();
    query.bpmHi = index->pref ("browser.bpmHi", "0").getDoubleValue();
    const auto kind = index->pref ("browser.kind", "all");
    query.kind = kind == "loops" ? library::Query::Kind::loops : kind == "oneShots" ? library::Query::Kind::oneShots : library::Query::Kind::all;
    place = index->pref ("browser.place", everywhere);
    autoPlay = index->pref ("browser.autoPlay", "1") == "1";
    placesOpen = index->pref ("browser.placesOpen", "1") == "1";
    expanded.clear();
    for (auto& e : juce::StringArray::fromLines (index->pref ("browser.expanded")))
        if (e.isNotEmpty()) expanded.insert (e);
}

void BrowserPanel::savePrefs()
{
    if (index == nullptr) return;
    index->setPref ("browser.type", query.type);
    index->setPref ("browser.key", query.key == library::Query::Key::fitsSong ? juce::String ("fits")
                                   : query.key == library::Query::Key::specific ? query.specificKey : juce::String ("any"));
    index->setPref ("browser.bpmLo", juce::String (query.bpmLo));
    index->setPref ("browser.bpmHi", juce::String (query.bpmHi));
    index->setPref ("browser.kind", query.kind == library::Query::Kind::loops ? "loops" : query.kind == library::Query::Kind::oneShots ? "oneShots" : "all");
    index->setPref ("browser.place", place);
    index->setPref ("browser.autoPlay", autoPlay ? "1" : "0");
    index->setPref ("browser.placesOpen", placesOpen ? "1" : "0");
    juce::StringArray open;
    for (auto& e : expanded) open.add (e);
    index->setPref ("browser.expanded", open.joinIntoString ("\n"));
}

void BrowserPanel::refresh()
{
    runQuery();
}

void BrowserPanel::libraryChanged()
{
    runQuery();
}

void BrowserPanel::setAutoHide (bool on)
{
    pin.pinned = ! on;
    pin.setTooltip (tips::withKeys (on ? "Keep the browser open" : "Auto-hide: tuck the browser away at the left edge", Command::toggleBrowserAutoHide));
    pin.repaint();
}

void BrowserPanel::PinButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (3.0f);
    if (highlighted)
    {
        g.setColour (Pal::raised());
        g.fillRoundedRectangle (area, 5.0f);
    }
    // A pushpin: head, collar and needle, 14 px tall.
    juce::Path head;
    head.addRoundedRectangle (-3.0f, -7.0f, 6.0f, 7.0f, 1.0f);
    head.addRoundedRectangle (-5.0f, 0.0f, 10.0f, 2.0f, 1.0f);
    juce::Path needle;
    needle.addRectangle (-0.6f, 2.0f, 1.2f, 5.0f);
    const auto place = juce::AffineTransform::rotation (pinned ? 0.0f : juce::MathConstants<float>::pi / 4.0f)
                           .translated (area.getCentreX(), area.getCentreY());
    g.setColour (pinned ? Pal::yellow() : highlighted ? Pal::text() : Pal::muted());
    if (pinned) g.fillPath (head, place); else g.strokePath (head, juce::PathStrokeType (1.2f), place);
    g.fillPath (needle, place);
}

void BrowserPanel::focusSearch()
{
    search.grabKeyboardFocus();
    search.selectAll();
}

void BrowserPanel::say (const juce::String& text)
{
    state.transientMessage = text;
    state.changed();
}

bool BrowserPanel::isLibraryPlace (const juce::String& id) const
{
    return id != thisSong && id != patternsPlace && id != pluginsPlace;
}

juce::String BrowserPanel::placeLabel (const juce::String& id) const
{
    if (id == everywhere) return "Everywhere";
    if (id == favouritesId) return "Favourites";
    if (id == thisSong) return "This song";
    if (id == patternsPlace) return "Patterns";
    if (id == pluginsPlace) return "Plug-ins";
    if (index != nullptr)
    {
        for (auto& p : index->places())
            if (p.path == id) return p.label;
        // A subfolder: "Samples / Drums / Kicks".
        const auto ref = folderOf (id);
        if (ref.ok)
            return placeLabel (ref.placePath) + " / " + juce::StringArray::fromTokens (ref.folder, "/", {}).joinIntoString (" / ");
    }
    return juce::File (id).getFileName();
}

juce::String BrowserPanel::folderId (const juce::String& placePath, const juce::String& folder)
{
    if (folder.isEmpty()) return placePath;
    const auto sep = juce::File::getSeparatorString();
    return (placePath.endsWith (sep) ? placePath : placePath + sep) + folder.replace ("/", sep);
}

BrowserPanel::FolderRef BrowserPanel::folderOf (const juce::String& id) const
{
    FolderRef best;
    if (index == nullptr || id.isEmpty() || id.startsWithChar ('*')) return best;
    const auto sep = juce::File::getSeparatorString();
    for (auto& p : index->places())
    {
        if (p.path.isEmpty()) continue;
        if (id == p.path) return { p.path, {}, true };
        const auto base = p.path.endsWith (sep) ? p.path : p.path + sep;
        // The deepest place wins when one place sits inside another.
        if (id.startsWith (base) && (! best.ok || p.path.length() > best.placePath.length()))
            best = { p.path, id.substring (base.length()).replace (sep, "/"), true };
    }
    return best;
}

bool BrowserPanel::browsingFolder() const
{
    return similarPath.isEmpty() && place != everywhere && place != favouritesId && isLibraryPlace (place) && folderOf (place).ok;
}

// ---- results ----

void BrowserPanel::runQuery()
{
    results.clear();
    distances.clear();
    // A remembered folder that left the library (removed, or its place forgotten): back to Everywhere.
    if (index != nullptr && isLibraryPlace (place) && place != everywhere && place != favouritesId && ! folderOf (place).ok)
        place = everywhere;
    filters = query;
    if (filters.key == library::Query::Key::fitsSong)
    {
        const auto key = patterns::SongKey::of (state.getDocument().getSong());
        filters.songScale.clear();
        for (int st : key.steps()) filters.songScale.push_back ((key.root + st) % 12);
    }
    if (index != nullptr)
    {
        if (similarPath.isNotEmpty())
        {
            if (auto of = index->findByPath (similarPath))
                for (auto& [s, d] : index->similar (*of, similarAnyType, 60))
                {
                    results.push_back (s);
                    distances.push_back (d);
                }
        }
        else if (browsingFolder() && treeMode())
        {
            // The folder's sounds are listed in the tree, under the folder (rebuild).
        }
        else if (isLibraryPlace (place))
        {
            // Everywhere, Favourites, or a search: one list. A search in a folder looks through
            // the folder and everything below it.
            auto q = filters;
            q.text = search.getText();
            q.place = place;
            if (browsingFolder())
            {
                const auto ref = folderOf (place);
                q.place = ref.placePath;
                q.folder = ref.folder;
                q.recursive = true;
            }
            results = index->search (q, 2000);
        }
    }
    rebuild();
    repaint();
}

bool BrowserPanel::treeMode() const
{
    return similarPath.isEmpty() && search.getText().trim().isEmpty();
}

void BrowserPanel::rebuild()
{
    // `sounds` is every sound row in display order: the tree's, then the results list's.
    const bool wasInTree = selected >= 0 && selected < treeSounds;
    sounds.clear();
    items.clear();
    auto song = state.getDocument().getSong();
    items.push_back ({ Item::heading, "PLACES", placesOpen ? "-" : "+", "places", {}, {} });
    if (filtersOn())
    {
        // Filters are remembered between sessions, so say when they're hiding sounds.
        items.push_back ({ Item::action, "Clear filters (" + filtersText() + ")", "", "clearFilters", {}, {} });
    }
    treeTable.clear();
    if (placesOpen && index != nullptr) treeTable = index->folderTable (filters);
    if (placesOpen)
    {
        auto addPlace = [&] (const juce::String& id, const juce::String& label, const juce::String& detail, int indent = 0)
        {
            Item it { Item::place, label, detail, id, {}, place == id ? Pal::yellow() : Pal::muted() };
            it.indent = indent;
            items.push_back (it);
        };
        // A folder place, with its subfolders under it when it's open.
        auto addFolderPlace = [&] (const library::Place& p, int indent)
        {
            juce::String detail (p.sounds);
            if (filtersOn())
            {
                const auto t = treeTable.find (library::folderKey (p.path, {}));
                const int matching = t != treeTable.end() ? t->second.matching : 0;
                detail = juce::String (matching) + "/" + detail;
                addPlace (p.path, p.label, detail, indent);
                items.back().dim = matching == 0;
            }
            else
                addPlace (p.path, p.label, detail, indent);
            addTreeChildren (p.path, {}, indent + 1);
        };
        addPlace (everywhere, "Everywhere", index != nullptr ? juce::String (index->size()) : juce::String());
        addPlace (favouritesId, "Favourites", {});
        std::vector<library::Place> places;
        if (index != nullptr) places = index->places();
        for (auto& p : places) if (p.kind == "kit") addFolderPlace (p, 0);
        items.push_back ({ Item::note, "My folders", "", {}, {}, {} });
        for (auto& p : places) if (p.kind == "user") addFolderPlace (p, 1);
        if (index != nullptr)
        {
            Item add { Item::addFolder, "Add folder...", "", {}, {}, {} };
            add.indent = 1;
            items.push_back (add);
        }
        addPlace (thisSong, "This song", juce::String ((int) song.getAudioFiles().size()));
        for (auto& p : places) if (p.kind == "captures") addFolderPlace (p, 0);
        addPlace (patternsPlace, "Patterns", juce::String ((int) song.getPatterns().size()));
        addPlace (pluginsPlace, "Plug-ins and presets", {});
    }
    treeSounds = (int) sounds.size();

    if (similarPath.isNotEmpty())
    {
        items.push_back ({ Item::heading, "LIKE " + juce::File (similarPath).getFileNameWithoutExtension().toUpperCase(),
                           juce::String ((int) results.size()), "results", {}, {} });
    }
    else if (browsingFolder() && treeMode())
    {
        // The folder's sounds are in the tree above; nothing more to list.
    }
    else
        items.push_back ({ Item::heading, placeLabel (place).toUpperCase(), isLibraryPlace (place) ? juce::String ((int) results.size()) : juce::String(),
                           "results", {}, {} });

    if (similarPath.isNotEmpty() || (isLibraryPlace (place) && ! (browsingFolder() && treeMode())))
    {
        if (browsingFolder())
            items.push_back ({ Item::note, "Searching this folder and its subfolders", "", {}, {}, {} });
        for (auto& s : results) addSoundItem (s, 0);
        if (results.empty())
        {
            if (index == nullptr) items.push_back ({ Item::note, "The sound library isn't open", "", {}, {}, {} });
            else if (scanner != nullptr && scanner->isBusy()) items.push_back ({ Item::note, "Scanning... sounds appear as they're measured", "", {}, {}, {} });
            else if (search.getText().isNotEmpty()) items.push_back ({ Item::note, "Nothing matches. Try fewer words or Any type.", "", {}, {}, {} });
            else if (place == favouritesId) items.push_back ({ Item::note, "Click a sound's star to keep it here", "", {}, {}, {} });
            else if (place == everywhere) items.push_back ({ Item::note, "Add folder... to bring in your samples", "", {}, {}, {} });
            else items.push_back ({ Item::note, "No sounds match the filters", "", {}, {}, {} });
        }
    }
    else if (place == thisSong)
    {
        for (auto& a : song.getAudioFiles())
            items.push_back ({ Item::audio, juce::File::createFileWithoutCheckingPath (a.getFile()).getFileNameWithoutExtension(),
                               formatTime (a.getLength(), song.getSampleRate()), a.getId(), {}, Pal::muted() });
        items.push_back ({ Item::action, "Import audio...", "", {}, {}, {} });
    }
    else if (place == patternsPlace)
    {
        for (auto& p : song.getPatterns())
        {
            auto t = song.findTrack (p.getTrackId());
            const auto bars = p.getLengthTicks() / juce::jmax<juce::int64> (1, song.getTempoMap().ticksPerBar());
            items.push_back ({ Item::pattern, p.getName(), juce::String (bars) + (bars == 1 ? " bar" : " bars"), p.getId(),
                               p.getTrackId(), colourFromHex (t.getColour()) });
        }
        if (song.getPatterns().empty()) items.push_back ({ Item::note, "Insert makes a pattern on an instrument track", "", {}, {}, {} });
    }
    else if (place == pluginsPlace)
    {
        for (auto* name : { "VStrip", "Assembly", "Honor Roll", "Talent Show", "VPitch" })
            items.push_back ({ Item::plugin, name, "LKA", {}, {}, {} });
        if (auto* host = plugins::PluginHost::instance())
        {
            const auto& cat = host->getCatalog();
            for (auto& d : cat.instruments()) items.push_back ({ Item::plugin, d.name, "VST3i", {}, {}, {} });
            for (auto& d : cat.effects())     items.push_back ({ Item::plugin, d.name, "VST3", {}, {}, {} });
            if (cat.getPlugins().empty())
                items.push_back ({ Item::note, host->isScanning() ? "Scanning for VST3 plug-ins..." : "No VST3s found (Options > Plug-ins)", "", {}, {}, {} });
        }
        items.push_back ({ Item::note, "Add a plug-in from a mixer slot", "", {}, {}, {} });
    }
    // The picked sound keeps its place: the same row in the tree or in the results when it is
    // still there, else its row in the other one.
    selected = -1;
    for (int pass = 0; pass < 2 && selected < 0 && pickedPath.isNotEmpty(); ++pass)
        for (int i = 0; i < (int) sounds.size(); ++i)
            if (sounds[(size_t) i].path == pickedPath && (pass == 1 || (i < treeSounds) == wasInTree)) { selected = i; break; }
    layoutChips();
    clampScroll();
}

void BrowserPanel::addSoundItem (const Sound& s, int indent)
{
    juce::StringArray bits;
    bits.add (library::typeLabel (s.type));
    if (s.key.isNotEmpty()) bits.add (s.key);
    if (s.bpm > 0) bits.add (juce::String (s.bpm, juce::exactlyEqual (s.bpm, std::floor (s.bpm)) ? 0 : 1) + " bpm");
    else bits.add (lengthText (s.lengthSec));
    Item it { Item::sound, s.name, bits.joinIntoString ("  "), s.path, {},
              s.place.isNotEmpty() && index != nullptr && placeLabel (s.place) == "Captures" ? Pal::pink() : s.isLoop() ? Pal::violet() : Pal::yellow() };
    it.soundIndex = (int) sounds.size();
    it.indent = indent;
    sounds.push_back (s);
    items.push_back (it);
}

void BrowserPanel::addTreeChildren (const juce::String& placePath, const juce::String& folder, int indent)
{
    // Called right after the folder's own row went in: that row gets its open/closed arrow.
    // Open, it lists its subfolders (each openable the same way, any depth), then its own
    // sounds, like a file browser. The filters (Type, Key, BPM, kind) apply to those sounds;
    // when they hide some, the counts say "matching/all" and a row says how many are hidden.
    if (index == nullptr || items.empty()) return;
    const auto found = treeTable.find (library::folderKey (placePath, folder));
    if (found == treeTable.end()) { items.back().expander = 0; return; }
    const auto& st = found->second;
    const auto id = folderId (placePath, folder);
    const bool open = expanded.count (id) > 0;
    items.back().expander = st.sounds > 0 ? (open ? 2 : 1) : 0;
    if (! open) return;
    const bool filtering = filtersOn();
    for (auto& name : st.children)
    {
        const auto path = folder.isEmpty() ? name : folder + "/" + name;
        const auto kid = treeTable.find (library::folderKey (placePath, path));
        const int all = kid != treeTable.end() ? kid->second.sounds : 0;
        const int matching = kid != treeTable.end() ? kid->second.matching : 0;
        const auto kidId = folderId (placePath, path);
        Item it { Item::place, name, filtering ? juce::String (matching) + "/" + juce::String (all) : juce::String (all), kidId, {},
                  place == kidId ? Pal::yellow() : Pal::muted() };
        it.indent = indent;
        it.dim = filtering && matching == 0;
        items.push_back (it);
        addTreeChildren (placePath, path, indent + 1);
    }
    // The tree lists its sounds during a search too, so a sound picked from the results can be
    // found, highlighted, in its folder.
    if (st.ownMatching > 0)
    {
        auto own = filters;
        own.place = placePath;
        own.folder = folder;
        own.recursive = false;
        for (auto& s : index->search (own, 2000)) addSoundItem (s, indent);
    }
    if (st.ownSounds > st.ownMatching)
    {
        const int hidden = st.ownSounds - st.ownMatching;
        Item it { Item::action, "Clear filters: " + juce::String (hidden) + " more " + (hidden == 1 ? "sound" : "sounds") + " here", "", "clearFilters", {}, {} };
        it.indent = indent;
        items.push_back (it);
    }
}

bool BrowserPanel::filtersOn() const
{
    return query.type.isNotEmpty() || query.key != library::Query::Key::any || query.bpmHi > 0 || query.kind != library::Query::Kind::all;
}

juce::String BrowserPanel::filtersText() const
{
    juce::StringArray on;
    if (query.type.isNotEmpty()) on.add (library::typeLabel (query.type));
    if (query.key == library::Query::Key::fitsSong) on.add ("fits " + patterns::SongKey::of (state.getDocument().getSong()).name());
    if (query.key == library::Query::Key::specific) on.add ("in " + query.specificKey);
    if (query.bpmHi > 0) on.add (juce::String (query.bpmLo, 0) + "-" + juce::String (query.bpmHi, 0) + " BPM");
    if (query.kind == library::Query::Kind::oneShots) on.add ("one-shots");
    if (query.kind == library::Query::Kind::loops) on.add ("loops");
    return on.joinIntoString (", ");
}

void BrowserPanel::clearFilters()
{
    query.type = {};
    query.key = library::Query::Key::any;
    query.specificKey = {};
    query.bpmLo = query.bpmHi = 0;
    query.kind = library::Query::Kind::all;
    savePrefs();
    runQuery();
}

void BrowserPanel::setExpanded (const juce::String& id, bool open)
{
    if (open) expanded.insert (id); else expanded.erase (id);
    savePrefs();
    rebuild();
    if (open) revealPicked (id);
    repaint();
}

void BrowserPanel::pickSound (const juce::String& path)
{
    for (int i = (int) sounds.size() - 1; i >= 0; --i)   // prefer the results row, like a click there
        if (sounds[(size_t) i].path == path) { selectSound (i, false); return; }
}

bool BrowserPanel::revealPicked (const juce::String& openedFolder)
{
    // Opening a folder that holds the picked sound (say, picked from search results) shows that
    // exact sound highlighted in the tree, scrolled into view.
    if (pickedPath.isEmpty()) return false;
    const auto sep = juce::File::getSeparatorString();
    if (openedFolder.isNotEmpty() && ! pickedPath.startsWith (openedFolder.endsWith (sep) ? openedFolder : openedFolder + sep)) return false;
    for (int i = 0; i < treeSounds; ++i)
        if (sounds[(size_t) i].path == pickedPath)
        {
            selected = i;
            for (size_t k = 0; k < items.size(); ++k)
                if (items[k].kind == Item::sound && items[k].soundIndex == i) scrollToItem ((int) k);
            repaint();
            return true;
        }
    return false;
}

void BrowserPanel::showInTree (const library::Sound& s)
{
    // Open every folder from the sound's place down to the one it sits in.
    if (s.place.isEmpty()) return;
    for (auto f = s.subfolders;; f = library::parentFolder (f))
    {
        expanded.insert (folderId (s.place, f));
        if (f.isEmpty()) break;
    }
    pickedPath = s.path;
    placesOpen = true;
    savePrefs();
    rebuild();
    if (! revealPicked ({}))
        say (s.name + " is hidden in the tree by the filters (Type, Key, BPM or One-shots / Loops).");
    repaint();
}

void BrowserPanel::toggleExpanded (const juce::String& id)
{
    setExpanded (id, expanded.count (id) == 0);
}

void BrowserPanel::goUp()
{
    if (! browsingFolder()) return;
    const auto ref = folderOf (place);
    if (ref.folder.isEmpty()) return;
    selectPlace (folderId (ref.placePath, library::parentFolder (ref.folder)));
}

int BrowserPanel::expanderRight (const Item& it) const
{
    // Row text starts at 6 + 8 + indent * 12; the arrow takes the first 12 px of it.
    return 6 + 8 + it.indent * 12 + 12;
}

// ---- layout and chips ----

void BrowserPanel::resized()
{
    search.setBounds (8, 8, getWidth() - 16 - searchHeight, searchHeight);
    pin.setBounds (getWidth() - 4 - searchHeight, 8, searchHeight, searchHeight);
    layoutChips();
}

juce::Rectangle<int> BrowserPanel::listArea() const
{
    return { 0, 8 + searchHeight + 8 + 2 * (chipHeight + 4), getWidth(), getHeight() - footerHeight - (8 + searchHeight + 8 + 2 * (chipHeight + 4)) };
}

void BrowserPanel::layoutChips()
{
    chips.clear();
    const int w = getWidth() - 16;
    int y = 8 + searchHeight + 6;
    const auto keyLabel = query.key == library::Query::Key::fitsSong ? "Fits " + patterns::SongKey::of (state.getDocument().getSong()).name()
                        : query.key == library::Query::Key::specific ? query.specificKey : juce::String ("any");
    juce::String bpmLabel = "any";
    for (auto& r : bpmRanges) if (juce::exactlyEqual (r.lo, query.bpmLo) && juce::exactlyEqual (r.hi, query.bpmHi)) bpmLabel = r.label;
    const bool similar = similarPath.isNotEmpty();
    // Row 1: Type, Key, BPM
    {
        const int a = w * 30 / 100, b = w * 42 / 100, c = w - a - b - 8;
        chips.push_back ({ "type", "Type: " + (query.type.isEmpty() ? juce::String ("any") : library::typeLabel (query.type)), { 8, y, a, chipHeight }, query.type.isNotEmpty() });
        chips.push_back ({ "key", "Key: " + keyLabel, { 8 + a + 4, y, b, chipHeight }, query.key != library::Query::Key::any });
        chips.push_back ({ "bpm", "BPM: " + bpmLabel, { 8 + a + b + 8, y, c, chipHeight }, query.bpmHi > 0 });
    }
    y += chipHeight + 4;
    if (similar)
    {
        const int a = w * 30 / 100, b = (w - a - 8) / 2;
        chips.push_back ({ "back", "< Back", { 8, y, a, chipHeight }, false });
        chips.push_back ({ "sametype", "Same type", { 8 + a + 4, y, b, chipHeight }, ! similarAnyType });
        chips.push_back ({ "anytype", "Any type", { 8 + a + b + 8, y, w - a - b - 8, chipHeight }, similarAnyType });
    }
    else
    {
        const int a = (w - 8) / 3;
        chips.push_back ({ "kind:oneShots", "One-shots", { 8, y, a, chipHeight }, query.kind == library::Query::Kind::oneShots });
        chips.push_back ({ "kind:loops", "Loops", { 8 + a + 4, y, a, chipHeight }, query.kind == library::Query::Kind::loops });
        chips.push_back ({ "kind:all", "All", { 8 + 2 * a + 8, y, w - 2 * a - 8, chipHeight }, query.kind == library::Query::Kind::all });
    }
    // Footer: Play, Similar, Auto-play
    const int fy = getHeight() - footerHeight + 6;
    const int a = (w - 8) / 3;
    const bool previewing = state.getTransport().isPreviewing();
    chips.push_back ({ "play", previewing ? "Stop" : "Play", { 8, fy, a, chipHeight }, previewing });
    chips.push_back ({ "similar", "Similar", { 8 + a + 4, fy, a, chipHeight }, similar });
    chips.push_back ({ "autoplay", juce::String ("Auto-play"), { 8 + 2 * a + 8, fy, w - 2 * a - 8, chipHeight }, autoPlay });
}

void BrowserPanel::timerCallback()
{
    // The scan status line and the Play/Stop chip follow the scanner and the preview.
    const auto s = scanner != nullptr ? scanner->status() : juce::String();
    const bool previewing = state.getTransport().isPreviewing();
    bool chipChanged = false;
    for (auto& c : chips) if (c.id == "play" && c.on != previewing) chipChanged = true;
    if (s != scanStatus || chipChanged)
    {
        const bool finished = scanStatus.isNotEmpty() && s.isEmpty();
        scanStatus = s;
        layoutChips();
        if (finished) runQuery();
        repaint();
    }
}

// ---- painting ----

int BrowserPanel::itemHeight (const Item& it) const { return it.kind == Item::heading ? headingHeight : rowHeight; }

int BrowserPanel::contentHeight() const
{
    int h = 0;
    for (auto& it : items) h += itemHeight (it);
    return h;
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::outline());
    g.fillRect (getWidth() - 1, 0, 1, getHeight());

    for (auto& c : chips)
    {
        const auto r = c.area.toFloat().reduced (0.5f);
        g.setColour (c.on ? Pal::yellow().withAlpha (0.16f) : Pal::raised());
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (c.on ? Pal::yellow() : Pal::outline());
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (c.on ? Pal::yellow() : Pal::text());
        g.setFont (lkc::Fonts::body (11.0f, true));
        g.drawFittedText (c.label, c.area.reduced (5, 0), juce::Justification::centred, 1, 0.8f);
    }

    const auto list = listArea();
    g.saveState();
    g.reduceClipRegion (list);
    int y = list.getY() - scroll;
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& it = items[i];
        const int h = itemHeight (it);
        if (y + h < list.getY() || y > list.getBottom()) { y += h; continue; }
        auto r = juce::Rectangle<int> (6, y, getWidth() - 12, h);
        if (it.kind == Item::heading)
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (10.5f, true));
            auto tr = r.withTrimmedLeft (4).withTrimmedTop (6);
            g.drawText (it.detail, tr.removeFromRight (40).withTrimmedRight (4), juce::Justification::centredRight);
            g.drawText (it.text, tr, juce::Justification::centredLeft, true);
            y += h;
            continue;
        }
        const bool interactive = it.kind != Item::note;
        // The picked sound is highlighted wherever it shows: in the tree and in the results.
        bool current = it.kind == Item::sound && sounds[(size_t) it.soundIndex].path == pickedPath && pickedPath.isNotEmpty();
        if (it.kind == Item::place && place == it.id && similarPath.isEmpty()) current = true;
        for (auto& [track, src] : state.currentSource)
            if (src == it.id && it.id.isNotEmpty() && (it.kind == Item::pattern || it.kind == Item::audio)) current = true;
        if ((interactive && (int) i == hover) || current)
        {
            g.setColour (current ? Pal::raised().brighter (0.08f) : Pal::raised());
            g.fillRoundedRectangle (r.toFloat(), 5.0f);
        }
        auto text = r.reduced (8, 0).withTrimmedLeft (it.indent * 12);
        if (it.kind == Item::sound)
        {
            const auto& s = sounds[(size_t) it.soundIndex];
            // Star (favourite) at the right.
            auto star = text.removeFromRight (14).toFloat().withSizeKeepingCentre (11, 11);
            juce::Path p;
            p.addStar (star.getCentre(), 5, 2.4f, 5.8f, 0.0f);
            g.setColour (s.favourite ? Pal::yellow() : Pal::outline().brighter (0.2f));
            if (s.favourite) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.0f));
            text.removeFromRight (4);
            g.setColour (it.colour);
            g.fillRoundedRectangle (text.removeFromLeft (4).withSizeKeepingCentre (4, 12).toFloat(), 1.5f);
            text.removeFromLeft (6);
            // Details: grey while they're guesses (Spec 20), text colour once confirmed.
            g.setFont (lkc::Fonts::body (10.0f));
            const int dw = juce::jmin (text.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), it.detail) + 4);
            g.setColour (s.guessed() ? Pal::muted() : Pal::text().withAlpha (0.85f));
            g.drawText (it.detail, text.removeFromRight (dw), juce::Justification::centredRight, true);
            g.setFont (lkc::Fonts::body (12.0f, current));
            g.setColour (Pal::text());
            g.drawText (it.text, text.withTrimmedRight (4), juce::Justification::centredLeft, true);
            y += h;
            continue;
        }
        if (it.kind == Item::place)
        {
            auto arrow = text.removeFromLeft (12).toFloat();
            if (it.expander > 0)
            {
                juce::Path tri;
                const auto c = arrow.getCentre().translated (-1.0f, 0.0f);
                if (it.expander == 2) tri.addTriangle (c.x - 3.5f, c.y - 2.0f, c.x + 3.5f, c.y - 2.0f, c.x, c.y + 2.5f);
                else                  tri.addTriangle (c.x - 2.0f, c.y - 3.5f, c.x - 2.0f, c.y + 3.5f, c.x + 2.5f, c.y);
                g.setColour ((int) i == hover ? Pal::text() : Pal::muted());
                g.fillPath (tri);
            }
            g.setColour (place == it.id && similarPath.isEmpty() ? Pal::yellow() : Pal::muted());
            g.fillEllipse (text.removeFromLeft (6).withSizeKeepingCentre (6, 6).toFloat());
            text.removeFromLeft (7);
        }
        if (it.kind == Item::pattern || it.kind == Item::audio)
        {
            g.setColour (it.colour);
            g.fillRoundedRectangle (text.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat(), 2.0f);
            text.removeFromLeft (6);
        }
        g.setFont (lkc::Fonts::body (12.0f, it.kind == Item::action || it.kind == Item::addFolder));
        g.setColour (it.kind == Item::note ? Pal::muted() : (it.kind == Item::action || it.kind == Item::addFolder) ? Pal::yellow() : Pal::text());
        if (it.detail.isNotEmpty())
        {
            g.setColour (Pal::muted());
            g.setFont (lkc::Fonts::body (10.0f));
            g.drawText (it.detail, text, juce::Justification::centredRight);
            g.setFont (lkc::Fonts::body (12.0f, it.kind == Item::action || it.kind == Item::addFolder));
            g.setColour (it.kind == Item::note ? Pal::muted() : (it.kind == Item::action || it.kind == Item::addFolder) ? Pal::yellow() : Pal::text());
            text.removeFromRight (juce::jmax (30, it.detail.length() * 6 + 6));
        }
        if (it.dim) g.setColour (Pal::muted().withAlpha (0.7f));
        g.drawText (it.text, text, juce::Justification::centredLeft, true);
        y += h;
    }
    g.restoreState();

    // Footer: scan status under the buttons.
    g.setColour (Pal::outline());
    g.fillRect (0, getHeight() - footerHeight, getWidth() - 1, 1);
    g.setColour (Pal::muted());
    g.setFont (lkc::Fonts::body (10.0f));
    auto status = scanStatus;
    if (status.isEmpty() && index != nullptr) status = juce::String (index->size()) + " sounds in the library";
    g.drawText (status, juce::Rectangle<int> (10, getHeight() - 22, getWidth() - 20, 18), juce::Justification::centredLeft, true);
}

// ---- mouse ----

void BrowserPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    scroll = juce::jlimit (0, juce::jmax (0, contentHeight() - listArea().getHeight() + 10), scroll - juce::roundToInt (w.deltaY * 120.0f));
    repaint();
}

int BrowserPanel::itemAt (int py) const
{
    const auto list = listArea();
    if (py < list.getY() || py >= list.getBottom()) return -1;
    int y = list.getY() - scroll;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int h = itemHeight (items[i]);
        if (py >= y && py < y + h) return (int) i;
        y += h;
    }
    return -1;
}

void BrowserPanel::scrollToItem (int i)
{
    int y = 0;
    for (int k = 0; k < i && k < (int) items.size(); ++k) y += itemHeight (items[(size_t) k]);
    const int h = listArea().getHeight();
    if (y < scroll) scroll = y;
    else if (y + rowHeight > scroll + h) scroll = y + rowHeight - h;
}

void BrowserPanel::mouseMove (const juce::MouseEvent& e)
{
    const int i = itemAt (e.y);
    if (i != hover) { hover = i; repaint(); }
}

void BrowserPanel::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

void BrowserPanel::play (int si, double semitones)
{
    if (si < 0 || si >= (int) sounds.size()) return;
    const auto& s = sounds[(size_t) si];
    if (! state.getTransport().previewSound (s.file(), s.isLoop(), semitones))
        say (s.file().existsAsFile() ? "Campus can't play " + s.name + " (no audio device, or an unreadable file)." : s.name + " isn't there any more.");
    layoutChips();
    repaint();
}

void BrowserPanel::selectSound (int si, bool playIt)
{
    if (si < 0 || si >= (int) sounds.size()) return;
    selected = si;
    pickedPath = sounds[(size_t) si].path;
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].kind == Item::sound && items[i].soundIndex == si) scrollToItem ((int) i);
    if (playIt) play (si);
    repaint();
}

void BrowserPanel::moveSelection (int delta)
{
    if (sounds.empty()) return;
    const int to = selected < 0 ? (delta > 0 ? 0 : (int) sounds.size() - 1) : juce::jlimit (0, (int) sounds.size() - 1, selected + delta);
    selectSound (to, autoPlay);
}

void BrowserPanel::selectPlace (const juce::String& id)
{
    place = id;
    // Open the tree down to a subfolder, so the places list shows where the sounds are.
    const auto ref = folderOf (id);
    if (ref.ok) expanded.insert (id);   // a folder opens in the tree when it's picked
    if (ref.ok && ref.folder.isNotEmpty())
        for (auto f = library::parentFolder (ref.folder);; f = library::parentFolder (f))
        {
            expanded.insert (folderId (ref.placePath, f));
            if (f.isEmpty()) break;
        }
    similarPath.clear();
    // The list keeps its scroll position: picking or opening a folder in the tree must not jump
    // the list back to the top (owner, 2026-12-15). runQuery only pulls it back into range.
    savePrefs();
    runQuery();
    if (ref.ok) revealPicked (id);
}

void BrowserPanel::clampScroll()
{
    scroll = juce::jlimit (0, juce::jmax (0, contentHeight() - listArea().getHeight() + 10), scroll);
}

void BrowserPanel::setSearchText (const juce::String& t)
{
    search.setText (t, false);
    similarPath.clear();
    runQuery();
}

void BrowserPanel::showSimilarTo (const juce::String& path)
{
    similarPath = path;
    scroll = 0;
    runQuery();
    if (! sounds.empty()) selected = -1;
    repaint();
}

juce::String BrowserPanel::getTooltip()
{
    const auto pos = getMouseXYRelative();
    for (auto& c : chips)
        if (c.area.contains (pos))
        {
            if (c.id == "type") return "Filter by type: kicks, snares, 808s, loops ...";
            if (c.id == "key") return "Filter by key: any, the song's key, or one you pick";
            if (c.id == "bpm") return "Filter loops by tempo";
            if (c.id == "back") return "Back to the list you were browsing";
            if (c.id == "sametype") return "Sound-alikes of the same type only";
            if (c.id == "anytype") return "Sound-alikes of any type";
            if (c.id.startsWith ("kind:")) return "Show one-shots, loops, or both";
            if (c.id == "play") return "Play or stop the picked sound";
            if (c.id == "similar") return "Find sounds like the picked one (Alt+Up / Down swaps a grid row's sound for them)";
            if (c.id == "autoplay") return "Auto-play: hear each sound as you click it or step with Up / Down";
            return {};
        }
    const int i = itemAt (pos.y);
    if (i < 0) return {};
    const auto& it = items[(size_t) i];
    switch (it.kind)
    {
        case Item::place:     return it.expander > 0 && pos.x < expanderRight (it) ? "Open or close this folder"
                                                                                    : "Click to browse it, right-click for more";
        case Item::addFolder: return "Add a folder of your own sounds to the library";
        case Item::sound:     return pos.x >= getWidth() - 32 ? "Favourite: star it to find it again under Favourites"
                                                              : "Click to hear it, drag onto the timeline or a grid row, right-click for more";
        case Item::pattern:   return "Click so Draw (P) places this pattern; or drag it onto the timeline";
        case Item::audio:     return "Click so Draw (P) places this audio; or drag it onto the timeline";
        case Item::heading: case Item::action: case Item::plugin: case Item::note: case Item::capture: return {};
    }
    return {};
}

void BrowserPanel::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    grabKeyboardFocus();
    for (auto& c : chips)
        if (c.area.contains (e.getPosition()))
        {
            showChipMenu (c);
            return;
        }
    const int i = itemAt (e.y);
    if (i < 0) return;
    auto it = items[(size_t) i];
    switch (it.kind)
    {
        case Item::heading:
            if (it.id == "places") { placesOpen = ! placesOpen; savePrefs(); rebuild(); repaint(); }
            return;
        case Item::place:
            if (e.mods.isPopupMenu()) { showPlaceMenu (it); return; }
            if (it.expander > 0 && e.x < expanderRight (it)) { toggleExpanded (it.id); return; }
            {
                // Clicking a folder's name opens it (showing its sounds in the tree); clicking
                // the folder that's already picked closes it again.
                const bool wasOpen = place == it.id && expanded.count (it.id) > 0;
                selectPlace (it.id);
                if (wasOpen) setExpanded (it.id, false);
            }
            return;
        case Item::addFolder: addFolder(); return;
        case Item::action:
            if (it.id == "clearFilters") clearFilters();
            else if (onImportAudio) onImportAudio();
            return;
        case Item::sound:
        {
            const auto& s = sounds[(size_t) it.soundIndex];
            if (! e.mods.isPopupMenu() && e.x >= getWidth() - 32)   // the star
            {
                if (index != nullptr) index->setFavourite (s.id, ! s.favourite);
                return;
            }
            selectSound (it.soundIndex, autoPlay && ! e.mods.isPopupMenu());
            if (e.mods.isPopupMenu()) showSoundMenu (it.soundIndex);
            return;
        }
        case Item::pattern:
            state.noteSourceUsed (it.trackId, it.id);
            state.transientMessage = "Draw (P) now places " + it.text + " on its track.";
            state.changed();
            return;
        case Item::audio:
            state.lastAudioSource = it.id;
            for (auto& [track, src] : state.currentSource)
                if (src.startsWith (IdPrefix::audioFile)) src = it.id;
            state.transientMessage = "Draw (P) now places " + it.text + " on audio tracks.";
            state.changed();
            return;
        case Item::plugin: case Item::note: case Item::capture: return;
    }
}

void BrowserPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = itemAt (e.y);
    if (i >= 0 && items[(size_t) i].kind == Item::sound) play (items[(size_t) i].soundIndex);

}

void BrowserPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5) return;
    const int i = itemAt (e.getMouseDownY());
    if (i < 0) return;
    auto& it = items[(size_t) i];
    if (it.kind != Item::pattern && it.kind != Item::audio && it.kind != Item::sound) return;
    auto* dnd = juce::DragAndDropContainer::findParentDragContainerFor (this);
    if (dnd == nullptr) return;
    dragStarted = true;
    juce::Image img (juce::Image::ARGB, 140, 22, true);
    {
        juce::Graphics g (img);
        g.setColour (it.colour);
        g.fillRoundedRectangle (0, 0, 140, 22, 5);
        g.setColour (Pal::ink());
        g.setFont (lkc::Fonts::body (11.0f, true));
        g.drawText (it.text, 6, 0, 130, 22, juce::Justification::centredLeft, true);
    }
    juce::String what;
    if (it.kind == Item::sound)
    {
        // Starter kit sounds keep their "starter:" name on a pad; others travel as a file path.
        const auto f = sounds[(size_t) it.soundIndex].file();
        what = f.getParentDirectory() == kit::folder() ? "kit:" + f.getFileName() : "file:" + f.getFullPathName();
    }
    else
        what = "source:" + it.id;
    dnd->startDragging (what, this, juce::ScaledImage (img));
}

bool BrowserPanel::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isAnyModifierKeyDown() && ! mods.isShiftDown()) return false;
    if (key == juce::KeyPress::upKey)   { moveSelection (-1); return true; }
    if (key == juce::KeyPress::downKey) { moveSelection (1); return true; }
    if (key == juce::KeyPress::returnKey) { play (selected); return true; }
    if (key == juce::KeyPress::backspaceKey && browsingFolder()) { goUp(); return true; }
    if (key == juce::KeyPress::escapeKey && similarPath.isNotEmpty()) { similarPath.clear(); runQuery(); return true; }
    return false;
}

void BrowserPanel::textEditorTextChanged (juce::TextEditor&)
{
    similarPath.clear();
    scroll = 0;
    runQuery();
}

void BrowserPanel::textEditorReturnKeyPressed (juce::TextEditor&)
{
    // Enter from the search box goes to the first sound and plays it.
    grabKeyboardFocus();
    if (! sounds.empty()) selectSound (0, autoPlay);
}

void BrowserPanel::textEditorEscapeKeyPressed (juce::TextEditor&)
{
    search.setText ({}, true);
    grabKeyboardFocus();
}

// ---- menus ----

void BrowserPanel::showChipMenu (const Chip& c)
{
    auto opts = juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (c.area));
    auto sp = juce::Component::SafePointer<BrowserPanel> (this);
    if (c.id == "type")
    {
        juce::PopupMenu m;
        m.addItem (1, "Any type", true, query.type.isEmpty());
        for (int i = 0; i < library::types().size(); ++i)
            m.addItem (i + 2, library::typeLabel (library::types()[i]), true, query.type == library::types()[i]);
        m.showMenuAsync (opts, [sp] (int r)
        {
            if (sp == nullptr || r <= 0) return;
            sp->query.type = r == 1 ? juce::String() : library::types()[r - 2];
            sp->savePrefs();
            sp->runQuery();
        });
    }
    else if (c.id == "key")
    {
        juce::PopupMenu m, specific;
        m.addItem (1, "Any key", true, query.key == library::Query::Key::any);
        m.addItem (2, "Fits the song key (" + patterns::SongKey::of (state.getDocument().getSong()).name() + ")", true, query.key == library::Query::Key::fitsSong);
        for (int pc = 0; pc < 12; ++pc)
            for (int minor = 0; minor < 2; ++minor)
            {
                const auto k = library::keyName (pc, minor == 1);
                specific.addItem (100 + pc * 2 + minor, k, true, query.key == library::Query::Key::specific && query.specificKey == k);
            }
        m.addSubMenu ("A specific key", specific);
        m.showMenuAsync (opts, [sp] (int r)
        {
            if (sp == nullptr || r <= 0) return;
            auto& q = sp->query;
            if (r == 1) q.key = library::Query::Key::any;
            else if (r == 2) q.key = library::Query::Key::fitsSong;
            else { q.key = library::Query::Key::specific; q.specificKey = library::keyName ((r - 100) / 2, (r - 100) % 2 == 1); }
            sp->savePrefs();
            sp->runQuery();
        });
    }
    else if (c.id == "bpm")
    {
        juce::PopupMenu m;
        for (int i = 0; i < (int) std::size (bpmRanges); ++i)
            m.addItem (i + 1, bpmRanges[i].label, true, juce::exactlyEqual (bpmRanges[i].lo, query.bpmLo) && juce::exactlyEqual (bpmRanges[i].hi, query.bpmHi));
        m.addSectionHeader ("BPM filters loops only");
        m.showMenuAsync (opts, [sp] (int r)
        {
            if (sp == nullptr || r <= 0) return;
            sp->query.bpmLo = bpmRanges[r - 1].lo;
            sp->query.bpmHi = bpmRanges[r - 1].hi;
            sp->savePrefs();
            sp->runQuery();
        });
    }
    else if (c.id.startsWith ("kind:"))
    {
        const auto k = c.id.fromFirstOccurrenceOf (":", false, false);
        query.kind = k == "loops" ? library::Query::Kind::loops : k == "oneShots" ? library::Query::Kind::oneShots : library::Query::Kind::all;
        savePrefs();
        runQuery();
    }
    else if (c.id == "back") { similarPath.clear(); runQuery(); }
    else if (c.id == "sametype" || c.id == "anytype") { similarAnyType = c.id == "anytype"; runQuery(); }
    else if (c.id == "play")
    {
        if (state.getTransport().isPreviewing()) { state.getTransport().stopPreview(); layoutChips(); repaint(); }
        else if (selected >= 0) play (selected);
        else if (! sounds.empty()) selectSound (0, true);
    }
    else if (c.id == "similar")
    {
        if (similarPath.isNotEmpty()) { similarPath.clear(); runQuery(); }
        else if (selected >= 0) showSimilarTo (sounds[(size_t) selected].path);
        else say ("Pick a sound first, then Similar lists the sounds most like it.");
    }
    else if (c.id == "autoplay")
    {
        autoPlay = ! autoPlay;
        savePrefs();
        layoutChips();
        repaint();
    }
}

void BrowserPanel::showSoundMenu (int si)
{
    if (index == nullptr || si < 0 || si >= (int) sounds.size()) return;
    const auto s = sounds[(size_t) si];
    juce::PopupMenu m, tags, type;
    m.addItem (1, "Play");
    m.addItem (2, "Find similar");
    const int rowNote = selectedRowNote ? selectedRowNote() : -1;
    const int own = library::noteOf (s.pitchHz);
    m.addItem (3, "Preview at row note", rowNote >= 0 && own >= 0);
    m.addSeparator();
    m.addItem (4, s.favourite ? "Remove from Favourites" : "Add to Favourites");
    const auto all = s.tags();
    for (int i = 0; i < all.size(); ++i) tags.addItem (100 + i, all[i], true, true);
    if (! all.isEmpty()) tags.addSeparator();
    tags.addItem (5, "Add tag...");
    m.addSubMenu ("Tags (untick to remove)", tags);
    for (int i = 0; i < library::types().size(); ++i)
        type.addItem (200 + i, library::typeLabel (library::types()[i]), true, s.type == library::types()[i]);
    m.addSubMenu (juce::String ("Type: ") + library::typeLabel (s.type) + (s.guessed() ? " (guessed)" : ""), type);
    if (s.guessed()) m.addItem (6, "Tags are right (stop showing them grey)");
    m.addSeparator();
    m.addItem (8, "Show in the tree", s.place.isNotEmpty() && folderOf (s.place).ok);
    m.addItem (7, "Show in folder");
    auto sp = juce::Component::SafePointer<BrowserPanel> (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [sp, s, si, all, rowNote, own] (int r)
        {
            if (sp == nullptr || r <= 0 || sp->index == nullptr) return;
            auto& idx = *sp->index;
            if (r == 1) sp->play (si);
            else if (r == 2) sp->showSimilarTo (s.path);
            else if (r == 3) sp->play (si, rowNote - own);
            else if (r == 4) idx.setFavourite (s.id, ! s.favourite);
            else if (r == 6) idx.confirm (s.id);
            else if (r == 7) s.file().revealToUser();
            else if (r == 8) sp->showInTree (s);
            else if (r >= 200) idx.setType (s.id, library::types()[r - 200]);
            else if (r >= 100) idx.removeTag (s.id, all[r - 100]);
            else if (r == 5)
            {
                auto* w = new juce::AlertWindow ("Add a tag", "A word to find " + s.name + " by (it stays in Campus's library, never in the file).", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("tag", {}, "Tag");
                w->addButton ("Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w, id = s.id] (int result)
                {
                    if (result == 1 && sp != nullptr && sp->index != nullptr)
                        sp->index->addTag (id, w->getTextEditorContents ("tag"));
                }), true);
                namebox::focusAndSelectAll (*w, "tag");
            }
        });
}

void BrowserPanel::showPlaceMenu (const Item& it)
{
    if (index == nullptr || ! isLibraryPlace (it.id) || it.id == everywhere || it.id == favouritesId) return;
    const auto ref = folderOf (it.id);
    if (ref.ok && ref.folder.isNotEmpty())
    {
        // A subfolder: it belongs to its place, so it can only be shown or opened here.
        juce::PopupMenu m;
        m.addItem (1, expanded.count (it.id) > 0 ? "Close in the tree" : "Open in the tree");
        m.addItem (3, "Show in folder");
        auto sp = juce::Component::SafePointer<BrowserPanel> (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
            [sp, path = it.id] (int r)
            {
                if (sp == nullptr) return;
                if (r == 1) sp->toggleExpanded (path);
                if (r == 3) juce::File (path).revealToUser();
            });
        return;
    }
    juce::PopupMenu m;
    m.addItem (1, "Scan again");
    bool user = false;
    for (auto& p : index->places()) if (p.path == it.id && p.kind == "user") user = true;
    m.addItem (2, "Remove from the library", user);
    m.addItem (3, "Show in folder");
    auto sp = juce::Component::SafePointer<BrowserPanel> (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [sp, path = it.id] (int r)
        {
            if (sp == nullptr || sp->index == nullptr) return;
            if (r == 1 && sp->scanner != nullptr) sp->scanner->scan (juce::File (path));
            if (r == 2)
            {
                sp->index->removePlace (path);
                if (sp->place == path || sp->folderOf (sp->place).placePath == path) sp->place = everywhere;
                sp->savePrefs();
                sp->say ("Removed " + juce::File (path).getFileName() + " from the library. The files are untouched.");
                sp->runQuery();
            }
            if (r == 3) juce::File (path).revealToUser();
        });
}

void BrowserPanel::addFolder()
{
    if (index == nullptr) return;
    chooser = std::make_unique<juce::FileChooser> ("Add a sample folder to the library",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    auto sp = juce::Component::SafePointer<BrowserPanel> (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [sp] (const juce::FileChooser& fc)
        {
            if (sp == nullptr || sp->index == nullptr) return;
            const auto dir = fc.getResult();
            if (! dir.isDirectory()) return;
            sp->index->addPlace (dir, "user");
            if (sp->scanner != nullptr) sp->scanner->scan (dir);
            sp->selectPlace (dir.getFullPathName());
            sp->say ("Added " + dir.getFileName() + ". Campus is measuring its sounds in the background; they appear as they're done.");
        });
}
} // namespace campus
