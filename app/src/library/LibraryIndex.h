// LKA Campus sound browser: the library index (Spec 20, "The library index"). AGPLv3.
//
// One SQLite database (public domain, one C file in third_party/sqlite) in
// Documents/Loud Kid Audio/Campus/Library/, shared by all songs and rebuildable: deleting it only
// means rescanning. Per file it holds path, size, modified time, content hash, the tags from the
// names and the user, the measurements and the fingerprint. Nothing is ever written into a sample.
//
// Every row is also kept in memory, so search and sound-alike answer without touching the disk
// (Spec 20 target: under 50 ms across 100,000 sounds). All calls are thread-safe: the scanner
// writes from its worker while the browser searches on the message thread.
//
// Places: the starter kit, the Captures folder (Spec 19) and the user's own folders ("Add
// folder"). Favourites is a filter, not a place.
//
// Moved files: a file found at a new path whose content hash matches a row whose file is gone
// takes over that row, keeping its tags, type and favourite.
#pragma once
#include "NameTags.h"
#include "SoundAnalysis.h"
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

struct sqlite3;

namespace campus::library
{
struct Sound
{
    juce::int64 id = 0;
    juce::String path;            // full path
    juce::String name;            // file name without extension
    juce::String place;           // the place (folder) it was found under
    juce::String subfolders;      // folders between the place and the file, "/" separated
    juce::String hash;
    juce::int64 size = 0, modified = 0;

    juce::String type;            // types() id
    bool typeByUser = false;      // right-click > Type
    juce::String key;             // "F", "C#m" or empty
    double bpm = 0, lengthSec = 0, pitchHz = 0;
    juce::StringArray nameTags;   // words from the names
    juce::StringArray userTags;   // added by the user
    juce::StringArray removedTags;// name words the user took off
    bool favourite = false;
    bool confirmed = false;       // the user accepted the guessed tags (they stop being grey)
    bool missing = false;         // the file is gone; kept for its user data in case it moves back
    std::vector<float> fingerprint;

    bool isLoop() const { return type == "loop"; }
    /** Guessed tags show in grey until the user confirms or edits them (Spec 20). */
    bool guessed() const { return ! typeByUser && ! confirmed; }
    /** Name words and user tags, without the removed ones. */
    juce::StringArray tags() const;
    bool hasUserData() const { return favourite || typeByUser || confirmed || ! userTags.isEmpty() || ! removedTags.isEmpty(); }
    juce::File file() const { return juce::File (path); }
};

struct Place
{
    juce::String path, kind;      // kind: "kit", "captures", "user"
    juce::String label;
    int sounds = 0;
};

/** The browser's filters (Spec 20 layout). */
struct Query
{
    juce::String text;            // words; all must match the name, folders or tags
    juce::String type;            // empty = any
    enum class Key { any, fitsSong, specific } key = Key::any;
    juce::String specificKey;     // "F#m" with Key::specific
    std::vector<int> songScale;   // pitch classes of the song's key, for Key::fitsSong
    double bpmLo = 0, bpmHi = 0;  // 0, 0 = any; loops only
    enum class Kind { all, oneShots, loops } kind = Kind::all;
    juce::String place;           // empty = everywhere; favouritesPlace; or a place's path
    juce::String folder;          // with a place: a subfolder inside it, "/" separated (empty = its top)
    bool recursive = true;        // false: only sounds directly in `folder`, not in its subfolders
};

/** A subfolder of a place, as the browser's tree shows it. */
struct Folder
{
    juce::String name;            // the folder's own name
    juce::String path;            // from the place, "/" separated (Sound::subfolders style)
    int sounds = 0;               // sounds in it and below it that pass the query's filters
    bool hasChildren = false;     // it holds subfolders with sounds
};

/** Every folder of every place, counted in one pass (the browser's tree). */
struct FolderStats
{
    int sounds = 0, matching = 0;        // in it and below it: all / passing the filters
    int ownSounds = 0, ownMatching = 0;  // directly in it
    juce::StringArray children;          // subfolder names that hold sounds, in name order
};
/** The key of a folder in a FolderTable: place path, a newline, the "/" subfolder path. */
inline juce::String folderKey (const juce::String& place, const juce::String& folder) { return place + "\n" + folder; }
using FolderTable = std::map<juce::String, FolderStats>;

/** "Drums/Kicks" -> "Drums"; "Drums" -> "". */
juce::String parentFolder (const juce::String& folder);
inline const juce::String favouritesPlace = "*favourites";

/** Does a sound's key fit the song key? One-shots: their note is in the scale. Loops (with a
    mode): their tonic triad is in the scale. */
bool keyFits (const juce::String& soundKey, bool isLoop, const std::vector<int>& songScale);

class LibraryIndex
{
public:
    LibraryIndex();
    ~LibraryIndex();

    /** Documents/Loud Kid Audio/Campus/Library (CAMPUS_LIBRARY_DIR overrides, for tests). */
    static juce::File defaultFolder();
    /** Screenshots and tests: use this folder instead (empty = back to normal). */
    static void setFolderOverride (const juce::File&);
    /** Opens (making if needed) the database file and loads every row into memory. */
    juce::Result open (const juce::File& databaseFile);
    bool isOpen() const;
    juce::File getFile() const { return dbFile; }

    // ---- places ----
    void addPlace (const juce::File& folder, const juce::String& kind);
    /** Forgets a place and its rows (user data included). */
    void removePlace (const juce::String& path);
    std::vector<Place> places() const;

    // ---- the scanner's side ----
    struct FileState { juce::int64 id = 0, size = 0, modified = 0; juce::String hash; };
    std::optional<FileState> stateOf (const juce::String& path) const;
    /** Adds or updates a measured file. A new path whose hash matches a row whose file is gone
        takes that row over (moved file). Returns the row id. */
    juce::int64 store (const juce::File&, const juce::String& place, juce::int64 size, juce::int64 modified,
                       const juce::String& hash, const NameInfo&, const Measurements&);
    /** A file that only got a new modified time (same content). */
    void touch (juce::int64 id, juce::int64 size, juce::int64 modified);
    /** After scanning a place: rows under it that were not seen and whose file is gone are deleted,
        or kept as missing when they hold user data. */
    void sweep (const juce::String& place, const std::set<juce::String>& seenPaths);
    /** Groups writes into one transaction (much faster for a scan). Nested calls are counted. */
    void beginBatch();
    void endBatch();

    // ---- the browser's side ----
    std::vector<Sound> search (const Query&, int limit = 2000) const;
    /** Sounds closest to `of`, nearest first, of its type unless anyType. Never `of` itself. */
    std::vector<std::pair<Sound, float>> similar (const Sound& of, bool anyType, int limit = 50) const;
    /** The subfolders directly inside q.folder of q.place that hold sounds passing q's filters
        (q.text, type, key, BPM, kind), in name order, each with its count. q.recursive is ignored. */
    std::vector<Folder> childFolders (const Query& q) const;
    /** Every folder (places' tops included) with its counts and subfolders; `filters` decides
        what "matching" means (type, key, BPM, kind, text; its place and folder are ignored). */
    FolderTable folderTable (const Query& filters) const;
    std::optional<Sound> find (juce::int64 id) const;
    std::optional<Sound> findByPath (const juce::String& path) const;
    int size() const;

    // ---- the user's edits (Spec 20: a user's tag always wins over a guessed one) ----
    void setFavourite (juce::int64 id, bool);
    void addTag (juce::int64 id, const juce::String& tag);
    void removeTag (juce::int64 id, const juce::String& tag);
    void setType (juce::int64 id, const juce::String& type);
    void confirm (juce::int64 id);

    /** Per-user browser preferences (open places, filters). */
    juce::String pref (const juce::String& key, const juce::String& fallback = {}) const;
    void setPref (const juce::String& key, const juce::String& value);

    /** Called (on whatever thread made the change) after rows change. */
    std::function<void()> onChanged;

private:
    bool exec (const char* sql) const;
    void loadAll();
    void writeRow (const Sound&);
    void deleteRow (juce::int64 id);
    void rebuildMaps();
    Sound* rowFor (juce::int64 id);
    void changed();
    static juce::String haystackOf (const Sound&);
    struct Matcher;
    void sortIfDirty() const;

    mutable juce::CriticalSection lock;
    sqlite3* db = nullptr;
    juce::File dbFile;
    int batchDepth = 0;
    std::vector<Sound> rows;
    std::vector<juce::String> haystacks;               // lower-case search text, same order as rows
    std::unordered_map<juce::int64, size_t> byId;
    std::map<juce::String, size_t> byPath;
    mutable std::vector<size_t> sorted;                 // rows by name, rebuilt when dirty
    mutable bool sortDirty = true;
    std::map<juce::String, Place> placeMap;
};
} // namespace campus::library
