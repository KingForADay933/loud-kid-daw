// LKA Campus sound browser (Spec 20; layout from Spec 9). AGPLv3.
//
//   [ search: dark 808          x ]
//   [Type: 808] [Key: Fits C minor] [BPM: any]
//   [One-shots | Loops | All]
//   PLACES: Everywhere, Favourites, Starter kit, My folders (+ Add folder...), This song,
//           Captures, Patterns, Plug-ins. Folder places open as a tree, like a file browser: an
//           open folder lists its subfolders, then its own sounds, any depth (Backspace goes up).
//   SOUNDS: typing a search in a folder lists matches from it and everything below it as one
//           list; Everywhere and Favourites list across the whole library. Each sound: name,
//           type (grey = guessed), key, length, star
//   [Play] [Similar] [Auto-play]                      scan status
//
// Clicking a sound plays it (Auto-play); Up / Down move through the sounds and play each.
// Right-click: Find similar, Preview at row note, favourite, tags, type. Sounds drag onto the
// timeline (copied into the song as WAV, Spec 2) or onto a step grid row (Spec 6). The library
// lives in Documents/Loud Kid Audio/Campus/Library and is shared by all songs; the browser's
// filters are per-user preferences kept there too, never in the song.
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"
#include "LibraryIndex.h"
#include "LibraryScanner.h"
#include <set>

namespace campus
{
class BrowserPanel final : public juce::Component, public juce::TooltipClient, private juce::TextEditor::Listener, private juce::Timer
{
public:
    explicit BrowserPanel (TimelineState&);
    ~BrowserPanel() override;
    /** The sound library (null: the browser shows the starter kit and the song only). */
    void setLibrary (library::LibraryIndex*, library::LibraryScanner*);
    /** Song changed (patterns, audio, key): rebuilds the lists. */
    void refresh();
    /** The library changed (a scan wrote rows, or tags changed): searches again. */
    void libraryChanged();
    /** Ctrl+F: focus the search box. */
    void focusSearch();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    /** Tips for the filter chips, the buttons along the bottom, folders and each sound's star. */
    juce::String getTooltip() override;

    std::function<void()> onImportAudio;
    /** The button beside the search box: hide at the window's edge, or stay open. */
    std::function<void()> onToggleAutoHide;
    /** How that button looks; the window decides where the panel goes. */
    void setAutoHide (bool);
    bool isTyping() const { return search.hasKeyboardFocus (true); }
    /** The note of the step grid's selected note row, or -1 ("Preview at row note"). */
    std::function<int()> selectedRowNote;
    /** Documents/Loud Kid Audio/Campus/Captures: what Capture keeps while stopped (Spec 19). */
    static juce::File capturesFolder();

    /** Place ids besides a folder's path. */
    static inline const juce::String everywhere = "", thisSong = "*song", patternsPlace = "*patterns", pluginsPlace = "*plugins";

    // For screenshots and tests.
    /** id: a place id, a folder place's path, or the full path of a subfolder inside one. */
    void selectPlace (const juce::String& id);
    void setExpanded (const juce::String& id, bool open);
    /** Picks (selects) a listed sound by its file, as a click would, without playing it. */
    void pickSound (const juce::String& path);
    /** Type filter (the Type chip), "" = any. */
    void setTypeFilter (const juce::String& type) { query.type = type; savePrefs(); runQuery(); }
    void setSearchText (const juce::String&);
    void showSimilarTo (const juce::String& path);
    int numSounds() const { return (int) sounds.size(); }

private:
    struct Item
    {
        enum Kind { heading, place, addFolder, sound, pattern, audio, plugin, note, action, capture } kind;
        juce::String text, detail, id, trackId;
        juce::Colour colour;
        int indent = 0;
        int soundIndex = -1;   // into `sounds`
        int expander = 0;      // places: 0 nothing to open, 1 closed, 2 open
        bool dim = false;      // a folder with nothing that passes the filters
    };
    /** A library place id split into the place it's under and the subfolder inside it. */
    struct FolderRef { juce::String placePath, folder; bool ok = false; };
    struct Chip { juce::String id, label; juce::Rectangle<int> area; bool on = false; };

    void rebuild();
    void runQuery();
    void layoutChips();
    int itemAt (int y) const;
    int contentHeight() const;
    int itemHeight (const Item&) const;
    juce::Rectangle<int> listArea() const;
    void scrollToItem (int index);
    void selectSound (int soundIndex, bool play);
    void play (int soundIndex, double semitones = 0.0);
    void moveSelection (int delta);
    void showChipMenu (const Chip&);
    void showSoundMenu (int soundIndex);
    void showPlaceMenu (const Item&);
    void addFolder();
    void savePrefs();
    void loadPrefs();
    void say (const juce::String& text);
    bool isLibraryPlace (const juce::String& id) const;
    juce::String placeLabel (const juce::String& id) const;
    /** A folder place's id (its full path) as its place + "/" subfolder; ok = false if no place holds it. */
    FolderRef folderOf (const juce::String& id) const;
    /** The id (full path) of a subfolder of a place. */
    static juce::String folderId (const juce::String& placePath, const juce::String& folder);
    /** Is the current place a folder (a place or a subfolder of one) browsed as a tree? */
    bool browsingFolder() const;
    void addTreeChildren (const juce::String& placePath, const juce::String& folder, int indent);
    void toggleExpanded (const juce::String& id);
    void goUp();
    void addSoundItem (const library::Sound&, int indent);
    /** The picked sound, if it's in the tree under openedFolder (empty = anywhere): highlight it, scroll to it. */
    bool revealPicked (const juce::String& openedFolder);
    /** Right-click > Show in the tree: opens the folders down to the sound and highlights it. */
    void showInTree (const library::Sound&);
    /** No search text and not Similar: folders show their sounds in the tree. */
    bool treeMode() const;
    bool filtersOn() const;
    juce::String filtersText() const;
    void clearFilters();
    void clampScroll();
    int expanderRight (const Item&) const;
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    void textEditorEscapeKeyPressed (juce::TextEditor&) override;
    void timerCallback() override;

    TimelineState& state;
    library::LibraryIndex* index = nullptr;
    library::LibraryScanner* scanner = nullptr;
    juce::TextEditor search;
    /** A pin: lit while the browser stays open, hollow and tilted while it auto-hides. */
    struct PinButton final : juce::Button
    {
        PinButton() : juce::Button ("Pin") {}
        bool pinned = true;
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };
    PinButton pin;
    std::vector<Chip> chips;
    library::Query query;
    juce::String place;                 // everywhere, favourites, a folder path, or a * place
    bool autoPlay = true, similarAnyType = false, placesOpen = true;
    juce::String similarPath;           // "Similar" mode: sounds like this one
    std::set<juce::String> expanded;    // open folders in the places tree (ids = full paths)
    library::FolderTable treeTable;     // every folder's counts, rebuilt with the tree
    library::Query filters;             // the chips' filters, song key resolved (runQuery)
    std::vector<library::Sound> results;// the list under the tree (search, Everywhere, Similar)
    std::vector<library::Sound> sounds; // every sound row shown, tree's then results', in order
    std::vector<float> distances;       // Similar mode, alongside `results`
    int selected = -1;                  // into `sounds`
    juce::String pickedPath;            // the picked sound's file, kept while its row is out of sight
    int treeSounds = 0;                 // sounds[0, treeSounds) are rows in the tree, the rest results
    std::vector<Item> items;
    int hover = -1, scroll = 0;
    bool dragStarted = false;
    juce::String scanStatus;
    std::unique_ptr<juce::FileChooser> chooser;
    static constexpr int rowHeight = 22, headingHeight = 24, searchHeight = 28, chipHeight = 22, footerHeight = 52;
};
} // namespace campus
