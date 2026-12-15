// LKA Campus sound browser: the library index (Spec 20). AGPLv3.
#include "LibraryIndex.h"
#include <sqlite3.h>
#include <algorithm>

namespace campus::library
{
namespace
{
juce::String joined (const juce::StringArray& a) { return a.joinIntoString ("\n"); }
juce::StringArray split (const juce::String& s)
{
    juce::StringArray a;
    a.addTokens (s, "\n", {});
    a.removeEmptyStrings();
    return a;
}

/** A prepared statement that finalizes itself. */
struct Stmt
{
    Stmt (sqlite3* db, const char* sql) { sqlite3_prepare_v2 (db, sql, -1, &s, nullptr); }
    ~Stmt() { sqlite3_finalize (s); }
    Stmt& text (int i, const juce::String& v) { sqlite3_bind_text (s, i, v.toRawUTF8(), -1, SQLITE_TRANSIENT); return *this; }
    Stmt& integer (int i, juce::int64 v) { sqlite3_bind_int64 (s, i, v); return *this; }
    Stmt& real (int i, double v) { sqlite3_bind_double (s, i, v); return *this; }
    Stmt& blob (int i, const std::vector<float>& v)
    {
        sqlite3_bind_blob (s, i, v.data(), (int) (v.size() * sizeof (float)), SQLITE_TRANSIENT);
        return *this;
    }
    bool step() { return sqlite3_step (s) == SQLITE_ROW; }
    bool run() { const int r = sqlite3_step (s); return r == SQLITE_DONE || r == SQLITE_ROW; }
    juce::String colText (int i) const { auto* t = sqlite3_column_text (s, i); return t != nullptr ? juce::String::fromUTF8 ((const char*) t) : juce::String(); }
    juce::int64 colInt (int i) const { return sqlite3_column_int64 (s, i); }
    double colReal (int i) const { return sqlite3_column_double (s, i); }
    std::vector<float> colBlob (int i) const
    {
        const int bytes = sqlite3_column_bytes (s, i);
        const auto* p = (const float*) sqlite3_column_blob (s, i);
        return p != nullptr && bytes > 0 ? std::vector<float> (p, p + bytes / (int) sizeof (float)) : std::vector<float>();
    }
    sqlite3_stmt* s = nullptr;
};

const char* schema = R"SQL(
CREATE TABLE IF NOT EXISTS places (path TEXT PRIMARY KEY, kind TEXT NOT NULL, added INTEGER);
CREATE TABLE IF NOT EXISTS sounds (
    id INTEGER PRIMARY KEY,
    path TEXT UNIQUE NOT NULL,
    place TEXT NOT NULL,
    subfolders TEXT,
    name TEXT,
    size INTEGER, modified INTEGER, hash TEXT,
    type TEXT, type_by_user INTEGER DEFAULT 0,
    key TEXT, bpm REAL, length REAL, pitch REAL,
    name_tags TEXT, user_tags TEXT, removed_tags TEXT,
    favourite INTEGER DEFAULT 0, confirmed INTEGER DEFAULT 0, missing INTEGER DEFAULT 0,
    fingerprint BLOB);
CREATE INDEX IF NOT EXISTS sounds_hash ON sounds (hash);
CREATE TABLE IF NOT EXISTS prefs (k TEXT PRIMARY KEY, v TEXT);
CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v TEXT);
INSERT OR IGNORE INTO meta (k, v) VALUES ('format', '1');
)SQL";
} // namespace

juce::StringArray Sound::tags() const
{
    juce::StringArray t;
    for (auto& w : nameTags) if (! removedTags.contains (w)) t.add (w);
    for (auto& w : userTags) t.addIfNotAlreadyThere (w);
    return t;
}

bool keyFits (const juce::String& soundKey, bool isLoop, const std::vector<int>& scale)
{
    const auto k = parseKey (soundKey);
    if (! k.has_value() || scale.empty()) return false;
    auto in = [&] (int pc) { return std::find (scale.begin(), scale.end(), ((pc % 12) + 12) % 12) != scale.end(); };
    const auto [tonic, minor] = *k;
    if (! isLoop) return in (tonic);                       // a one-shot's note
    return in (tonic) && in (tonic + (minor ? 3 : 4)) && in (tonic + 7);   // a loop's tonic triad
}

LibraryIndex::LibraryIndex() = default;

LibraryIndex::~LibraryIndex()
{
    const juce::ScopedLock sl (lock);
    if (db != nullptr) sqlite3_close (db);
}

namespace { juce::File& folderOverride() { static juce::File f; return f; } }

void LibraryIndex::setFolderOverride (const juce::File& f) { folderOverride() = f; }

juce::File LibraryIndex::defaultFolder()
{
    if (folderOverride() != juce::File()) return folderOverride();
    const auto env = juce::SystemStats::getEnvironmentVariable ("CAMPUS_LIBRARY_DIR", {});
    if (env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Loud Kid Audio").getChildFile ("Campus").getChildFile ("Library");
}

bool LibraryIndex::exec (const char* sql) const
{
    char* err = nullptr;
    const int r = sqlite3_exec (db, sql, nullptr, nullptr, &err);
    if (err != nullptr) { DBG ("Library index: " << err); sqlite3_free (err); }
    return r == SQLITE_OK;
}

juce::Result LibraryIndex::open (const juce::File& file)
{
    const juce::ScopedLock sl (lock);
    if (db != nullptr) { sqlite3_close (db); db = nullptr; }
    file.getParentDirectory().createDirectory();
    if (sqlite3_open_v2 (file.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK)
    {
        const juce::String why = db != nullptr ? sqlite3_errmsg (db) : "out of memory";
        if (db != nullptr) sqlite3_close (db);
        db = nullptr;
        return juce::Result::fail ("Couldn't open the sound library index (" + why + ").");
    }
    dbFile = file;
    exec ("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
    if (! exec (schema))
    {
        // The index is rebuildable (Spec 20): a damaged one is moved aside and made again.
        sqlite3_close (db);
        db = nullptr;
        file.moveFileTo (file.getSiblingFile (file.getFileNameWithoutExtension() + " damaged.db"));
        if (sqlite3_open_v2 (file.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK
            || ! exec (schema))
            return juce::Result::fail ("Couldn't make the sound library index in " + file.getParentDirectory().getFullPathName());
    }
    loadAll();
    return juce::Result::ok();
}

bool LibraryIndex::isOpen() const
{
    const juce::ScopedLock sl (lock);
    return db != nullptr;
}

void LibraryIndex::loadAll()
{
    rows.clear();
    placeMap.clear();
    {
        Stmt q (db, "SELECT path, kind FROM places ORDER BY added");
        while (q.step())
        {
            Place p { q.colText (0), q.colText (1), {}, 0 };
            p.label = p.kind == "kit" ? juce::String ("Starter kit") : p.kind == "captures" ? juce::String ("Captures") : juce::File (p.path).getFileName();
            placeMap[p.path] = p;
        }
    }
    Stmt q (db, "SELECT id, path, place, subfolders, name, size, modified, hash, type, type_by_user, key, bpm, length, pitch,"
                " name_tags, user_tags, removed_tags, favourite, confirmed, missing, fingerprint FROM sounds");
    while (q.step())
    {
        Sound s;
        s.id = q.colInt (0); s.path = q.colText (1); s.place = q.colText (2); s.subfolders = q.colText (3);
        s.name = q.colText (4); s.size = q.colInt (5); s.modified = q.colInt (6); s.hash = q.colText (7);
        s.type = q.colText (8); s.typeByUser = q.colInt (9) != 0; s.key = q.colText (10);
        s.bpm = q.colReal (11); s.lengthSec = q.colReal (12); s.pitchHz = q.colReal (13);
        s.nameTags = split (q.colText (14)); s.userTags = split (q.colText (15)); s.removedTags = split (q.colText (16));
        s.favourite = q.colInt (17) != 0; s.confirmed = q.colInt (18) != 0; s.missing = q.colInt (19) != 0;
        s.fingerprint = q.colBlob (20);
        rows.push_back (std::move (s));
    }
    rebuildMaps();
}

juce::String LibraryIndex::haystackOf (const Sound& s)
{
    return (s.name + " " + s.subfolders.replaceCharacter ('/', ' ') + " " + s.tags().joinIntoString (" ")
            + " " + s.type + " " + s.key).toLowerCase();
}

void LibraryIndex::rebuildMaps()
{
    byId.clear();
    byPath.clear();
    haystacks.clear();
    haystacks.reserve (rows.size());
    for (auto& [path, p] : placeMap) p.sounds = 0;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        byId[rows[i].id] = i;
        byPath[rows[i].path] = i;
        haystacks.push_back (haystackOf (rows[i]));
        if (! rows[i].missing)
            if (auto it = placeMap.find (rows[i].place); it != placeMap.end()) ++it->second.sounds;
    }
    sortDirty = true;
}

Sound* LibraryIndex::rowFor (juce::int64 id)
{
    auto it = byId.find (id);
    return it == byId.end() ? nullptr : &rows[it->second];
}

void LibraryIndex::changed()
{
    if (onChanged) onChanged();
}

void LibraryIndex::writeRow (const Sound& s)
{
    Stmt q (db, "INSERT OR REPLACE INTO sounds (id, path, place, subfolders, name, size, modified, hash, type, type_by_user, key, bpm,"
                " length, pitch, name_tags, user_tags, removed_tags, favourite, confirmed, missing, fingerprint)"
                " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21)");
    if (s.id > 0) q.integer (1, s.id);
    q.text (2, s.path).text (3, s.place).text (4, s.subfolders).text (5, s.name).integer (6, s.size).integer (7, s.modified)
     .text (8, s.hash).text (9, s.type).integer (10, s.typeByUser ? 1 : 0).text (11, s.key).real (12, s.bpm).real (13, s.lengthSec)
     .real (14, s.pitchHz).text (15, joined (s.nameTags)).text (16, joined (s.userTags)).text (17, joined (s.removedTags))
     .integer (18, s.favourite ? 1 : 0).integer (19, s.confirmed ? 1 : 0).integer (20, s.missing ? 1 : 0).blob (21, s.fingerprint);
    q.run();
}

void LibraryIndex::deleteRow (juce::int64 id)
{
    Stmt (db, "DELETE FROM sounds WHERE id = ?1").integer (1, id).run();
}

void LibraryIndex::beginBatch()
{
    const juce::ScopedLock sl (lock);
    if (db != nullptr && batchDepth++ == 0) exec ("BEGIN");
}

void LibraryIndex::endBatch()
{
    {
        const juce::ScopedLock sl (lock);
        if (db == nullptr || batchDepth == 0) return;
        if (--batchDepth == 0) exec ("COMMIT");
    }
    changed();
}

// ---- places ----

void LibraryIndex::addPlace (const juce::File& folder, const juce::String& kind)
{
    {
        const juce::ScopedLock sl (lock);
        if (db == nullptr) return;
        const auto path = folder.getFullPathName();
        if (placeMap.count (path) > 0 && placeMap[path].kind == kind) return;
        Stmt (db, "INSERT OR REPLACE INTO places (path, kind, added) VALUES (?1, ?2, ?3)")
            .text (1, path).text (2, kind).integer (3, juce::Time::currentTimeMillis()).run();
        Place p { path, kind, {}, 0 };
        p.label = kind == "kit" ? juce::String ("Starter kit") : kind == "captures" ? juce::String ("Captures") : folder.getFileName();
        placeMap[path] = p;
        rebuildMaps();
    }
    changed();
}

void LibraryIndex::removePlace (const juce::String& path)
{
    {
        const juce::ScopedLock sl (lock);
        if (db == nullptr) return;
        Stmt (db, "DELETE FROM places WHERE path = ?1").text (1, path).run();
        Stmt (db, "DELETE FROM sounds WHERE place = ?1").text (1, path).run();
        placeMap.erase (path);
        rows.erase (std::remove_if (rows.begin(), rows.end(), [&] (const Sound& s) { return s.place == path; }), rows.end());
        rebuildMaps();
    }
    changed();
}

std::vector<Place> LibraryIndex::places() const
{
    const juce::ScopedLock sl (lock);
    std::vector<Place> out;
    for (auto& [path, p] : placeMap) out.push_back (p);
    auto rank = [] (const Place& p) { return p.kind == "kit" ? 0 : p.kind == "captures" ? 2 : 1; };
    std::stable_sort (out.begin(), out.end(), [&] (const Place& a, const Place& b)
                      { return rank (a) != rank (b) ? rank (a) < rank (b) : a.label.compareNatural (b.label) < 0; });
    return out;
}

// ---- scanning ----

std::optional<LibraryIndex::FileState> LibraryIndex::stateOf (const juce::String& path) const
{
    const juce::ScopedLock sl (lock);
    auto it = byPath.find (path);
    if (it == byPath.end()) return std::nullopt;
    const auto& s = rows[it->second];
    return FileState { s.id, s.size, s.modified, s.hash };
}

juce::int64 LibraryIndex::store (const juce::File& f, const juce::String& place, juce::int64 size, juce::int64 modified,
                                 const juce::String& hash, const NameInfo& names, const Measurements& m)
{
    juce::int64 id = 0;
    {
        const juce::ScopedLock sl (lock);
        if (db == nullptr) return 0;
        const auto path = f.getFullPathName();
        Sound s;
        if (auto it = byPath.find (path); it != byPath.end())
            s = rows[it->second];
        else
        {
            // Moved: the same content whose old file is gone keeps its row and user data.
            for (auto& r : rows)
                if (r.hash == hash && hash.isNotEmpty() && r.path != path && (r.missing || ! juce::File (r.path).existsAsFile()))
                {
                    s = r;
                    break;
                }
        }
        s.path = path;
        s.place = place;
        s.name = f.getFileNameWithoutExtension();
        const auto rel = f.getParentDirectory().getRelativePathFrom (juce::File (place));
        s.subfolders = rel == "." ? juce::String() : rel.replaceCharacter ('\\', '/');
        s.size = size;
        s.modified = modified;
        s.hash = hash;
        s.missing = false;
        if (! s.typeByUser) s.type = names.type.isNotEmpty() ? names.type : m.type.isNotEmpty() ? m.type : juce::String ("other");
        s.key = names.key.isNotEmpty() ? names.key : (isTonalType (s.type) ? m.key : juce::String());
        s.bpm = names.bpm > 0 ? names.bpm : (s.type == "loop" ? m.bpm : 0.0);
        s.lengthSec = m.lengthSec;
        s.pitchHz = m.pitchHz;
        s.nameTags = names.words;
        s.fingerprint = m.fingerprint;

        const bool isNew = s.id == 0;
        writeRow (s);
        if (isNew) s.id = sqlite3_last_insert_rowid (db);
        id = s.id;
        if (auto it = byId.find (s.id); it != byId.end())
        {
            byPath.erase (rows[it->second].path);
            rows[it->second] = s;
            byPath[s.path] = it->second;
            haystacks[it->second] = haystackOf (s);
            sortDirty = true;
        }
        else
        {
            rows.push_back (s);
            byId[s.id] = rows.size() - 1;
            byPath[s.path] = rows.size() - 1;
            haystacks.push_back (haystackOf (s));
            if (auto p = placeMap.find (place); p != placeMap.end()) ++p->second.sounds;
            sortDirty = true;
        }
    }
    if (batchDepth == 0) changed();
    return id;
}

void LibraryIndex::touch (juce::int64 id, juce::int64 size, juce::int64 modified)
{
    const juce::ScopedLock sl (lock);
    if (auto* s = rowFor (id))
    {
        s->size = size;
        s->modified = modified;
        Stmt (db, "UPDATE sounds SET size = ?1, modified = ?2 WHERE id = ?3").integer (1, size).integer (2, modified).integer (3, id).run();
    }
}

void LibraryIndex::sweep (const juce::String& place, const std::set<juce::String>& seen)
{
    {
        const juce::ScopedLock sl (lock);
        if (db == nullptr) return;
        bool any = false;
        std::vector<Sound> keep;
        keep.reserve (rows.size());
        for (auto& s : rows)
        {
            if (s.place != place || seen.count (s.path) > 0 || juce::File (s.path).existsAsFile()) { keep.push_back (s); continue; }
            any = true;
            if (s.hasUserData())
            {
                s.missing = true;
                Stmt (db, "UPDATE sounds SET missing = 1 WHERE id = ?1").integer (1, s.id).run();
                keep.push_back (s);
            }
            else
                deleteRow (s.id);
        }
        if (! any) return;
        rows.swap (keep);
        rebuildMaps();
    }
    changed();
}

// ---- queries ----

juce::String parentFolder (const juce::String& folder)
{
    const int slash = folder.lastIndexOfChar ('/');
    return slash < 0 ? juce::String() : folder.substring (0, slash);
}

/** The filters of one query, worked out once and applied row by row. */
struct LibraryIndex::Matcher
{
    const Query& q;
    juce::StringArray words;
    std::optional<std::pair<int, bool>> specific;
    juce::String folderSlash;     // q.folder + "/"

    explicit Matcher (const Query& query) : q (query)
    {
        words.addTokens (q.text.toLowerCase(), " ", "\"");
        words.removeEmptyStrings();
        if (q.key == Query::Key::specific) specific = parseKey (q.specificKey);
        if (q.folder.isNotEmpty()) folderSlash = q.folder + "/";
    }

    /** Is the sound inside the query's place and folder (any depth when `recursive`)? */
    bool inFolder (const Sound& s, bool recursive) const
    {
        if (q.place == favouritesPlace) return s.favourite;
        if (q.place.isEmpty()) return true;
        if (s.place != q.place) return false;
        if (s.subfolders == q.folder) return true;
        return recursive && (q.folder.isEmpty() || s.subfolders.startsWith (folderSlash));
    }

    bool passes (const Sound& s, const juce::String& haystack) const
    {
        if (s.missing) return false;
        if (q.type.isNotEmpty() && s.type != q.type) return false;
        if (q.kind == Query::Kind::loops && ! s.isLoop()) return false;
        if (q.kind == Query::Kind::oneShots && s.isLoop()) return false;
        if (q.key == Query::Key::fitsSong && ! keyFits (s.key, s.isLoop(), q.songScale)) return false;
        if (specific.has_value())
        {
            auto k = parseKey (s.key);
            if (! k.has_value() || k->first != specific->first) return false;
            if (s.key.endsWith ("m") != specific->second && s.key.length() > 0 && s.isLoop()) return false;
        }
        if (q.bpmHi > 0 && (s.bpm <= 0 || s.bpm < q.bpmLo || s.bpm > q.bpmHi)) return false;
        for (auto& w : words)
            if (! haystack.contains (w)) return false;
        return true;
    }
};

void LibraryIndex::sortIfDirty() const
{
    if (! sortDirty) return;
    sorted.resize (rows.size());
    for (size_t i = 0; i < rows.size(); ++i) sorted[i] = i;
    std::sort (sorted.begin(), sorted.end(), [this] (size_t a, size_t b)
    {
        const int c = rows[a].name.compareIgnoreCase (rows[b].name);
        return c != 0 ? c < 0 : rows[a].path < rows[b].path;
    });
    sortDirty = false;
}

std::vector<Sound> LibraryIndex::search (const Query& q, int limit) const
{
    const juce::ScopedLock sl (lock);
    sortIfDirty();
    const Matcher m (q);
    std::vector<Sound> out;
    for (auto i : sorted)
    {
        const auto& s = rows[i];
        if (! m.inFolder (s, q.recursive) || ! m.passes (s, haystacks[i])) continue;
        out.push_back (s);
        if ((int) out.size() >= limit) break;
    }
    return out;
}

FolderTable LibraryIndex::folderTable (const Query& filters) const
{
    auto q = filters;
    q.place = {};
    q.folder = {};
    // Pass 1, over the sounds: counts for the folder each one sits in.
    struct Own { juce::String place, folder; int all = 0, matching = 0; };
    std::map<juce::String, Own> own;
    {
        const juce::ScopedLock sl (lock);
        const Matcher m (q);
        const Sound* last = nullptr;
        Own* lastOwn = nullptr;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& s = rows[i];
            if (s.missing || s.place.isEmpty()) continue;
            Own* o = lastOwn;
            if (last == nullptr || s.subfolders != last->subfolders || s.place != last->place)
            {
                o = &own[folderKey (s.place, s.subfolders)];
                if (o->all == 0) { o->place = s.place; o->folder = s.subfolders; }
            }
            last = &s;
            lastOwn = o;
            ++o->all;
            if (m.passes (s, haystacks[i])) ++o->matching;
        }
    }
    // Pass 2, over the folders that hold sounds: add them to every folder above.
    FolderTable table;
    std::map<juce::String, std::set<juce::String>> kids;
    for (auto& [key, o] : own)
    {
        auto& st = table[key];
        st.ownSounds = o.all;
        st.ownMatching = o.matching;
        for (auto f = o.folder;; )
        {
            auto& up = table[folderKey (o.place, f)];
            up.sounds += o.all;
            up.matching += o.matching;
            if (f.isEmpty()) break;
            const auto parent = parentFolder (f);
            kids[folderKey (o.place, parent)].insert (f.substring (parent.isEmpty() ? 0 : parent.length() + 1));
            f = parent;
        }
    }
    for (auto& [key, names] : kids)
    {
        auto& c = table[key].children;
        for (auto& n : names) c.add (n);
        c.sortNatural();
    }
    return table;
}

std::vector<Folder> LibraryIndex::childFolders (const Query& q) const
{
    std::vector<Folder> out;
    if (q.place.isEmpty() || q.place == favouritesPlace) return out;
    const juce::ScopedLock sl (lock);
    const Matcher m (q);
    std::map<juce::String, size_t> at;   // child name -> index in out
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& s = rows[i];
        if (s.subfolders == q.folder || ! m.inFolder (s, true) || ! m.passes (s, haystacks[i])) continue;
        const auto rest = s.subfolders.substring (m.folderSlash.length());   // "Kicks/Hard" under "Drums"
        const int slash = rest.indexOfChar ('/');
        const auto name = slash < 0 ? rest : rest.substring (0, slash);
        auto [it, isNew] = at.try_emplace (name, out.size());
        if (isNew) out.push_back ({ name, m.folderSlash + name, 0, false });
        auto& f = out[it->second];
        ++f.sounds;
        if (slash >= 0) f.hasChildren = true;
    }
    std::sort (out.begin(), out.end(), [] (const Folder& a, const Folder& b)
    {
        return a.name.compareNatural (b.name) < 0;
    });
    return out;
}

std::vector<std::pair<Sound, float>> LibraryIndex::similar (const Sound& of, bool anyType, int limit) const
{
    const juce::ScopedLock sl (lock);
    std::vector<std::pair<float, size_t>> d;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& s = rows[i];
        if (s.missing || s.id == of.id || s.path == of.path || s.fingerprint.empty()) continue;
        if (! anyType && s.type != of.type) continue;
        d.push_back ({ distance (of.fingerprint, s.fingerprint), i });
    }
    const auto n = (size_t) juce::jmin ((int) d.size(), limit);
    std::partial_sort (d.begin(), d.begin() + (long) n, d.end(), [] (const auto& a, const auto& b) { return a < b; });
    std::vector<std::pair<Sound, float>> out;
    for (size_t k = 0; k < n; ++k) out.push_back ({ rows[d[k].second], d[k].first });
    return out;
}

std::optional<Sound> LibraryIndex::find (juce::int64 id) const
{
    const juce::ScopedLock sl (lock);
    auto it = byId.find (id);
    if (it == byId.end()) return std::nullopt;
    return rows[it->second];
}

std::optional<Sound> LibraryIndex::findByPath (const juce::String& path) const
{
    const juce::ScopedLock sl (lock);
    auto it = byPath.find (path);
    if (it == byPath.end()) return std::nullopt;
    return rows[it->second];
}

int LibraryIndex::size() const
{
    const juce::ScopedLock sl (lock);
    int n = 0;
    for (auto& s : rows) if (! s.missing) ++n;
    return n;
}

// ---- user edits ----

void LibraryIndex::setFavourite (juce::int64 id, bool on)
{
    {
        const juce::ScopedLock sl (lock);
        auto* s = rowFor (id);
        if (s == nullptr) return;
        s->favourite = on;
        writeRow (*s);
    }
    changed();
}

void LibraryIndex::addTag (juce::int64 id, const juce::String& tag)
{
    const auto t = tag.trim().toLowerCase();
    if (t.isEmpty()) return;
    {
        const juce::ScopedLock sl (lock);
        auto* s = rowFor (id);
        if (s == nullptr) return;
        s->removedTags.removeString (t);
        if (! s->nameTags.contains (t)) s->userTags.addIfNotAlreadyThere (t);
        s->confirmed = true;
        writeRow (*s);
        haystacks[byId[id]] = haystackOf (*s);
    }
    changed();
}

void LibraryIndex::removeTag (juce::int64 id, const juce::String& tag)
{
    const auto t = tag.trim().toLowerCase();
    {
        const juce::ScopedLock sl (lock);
        auto* s = rowFor (id);
        if (s == nullptr) return;
        s->userTags.removeString (t);
        if (s->nameTags.contains (t)) s->removedTags.addIfNotAlreadyThere (t);
        s->confirmed = true;
        writeRow (*s);
        haystacks[byId[id]] = haystackOf (*s);
    }
    changed();
}

void LibraryIndex::setType (juce::int64 id, const juce::String& type)
{
    {
        const juce::ScopedLock sl (lock);
        auto* s = rowFor (id);
        if (s == nullptr || ! types().contains (type)) return;
        s->type = type;
        s->typeByUser = true;
        writeRow (*s);
        haystacks[byId[id]] = haystackOf (*s);
    }
    changed();
}

void LibraryIndex::confirm (juce::int64 id)
{
    {
        const juce::ScopedLock sl (lock);
        auto* s = rowFor (id);
        if (s == nullptr) return;
        s->confirmed = true;
        writeRow (*s);
    }
    changed();
}

juce::String LibraryIndex::pref (const juce::String& key, const juce::String& fallback) const
{
    const juce::ScopedLock sl (lock);
    if (db == nullptr) return fallback;
    Stmt q (db, "SELECT v FROM prefs WHERE k = ?1");
    q.text (1, key);
    return q.step() ? q.colText (0) : fallback;
}

void LibraryIndex::setPref (const juce::String& key, const juce::String& value)
{
    const juce::ScopedLock sl (lock);
    if (db == nullptr) return;
    Stmt (db, "INSERT OR REPLACE INTO prefs (k, v) VALUES (?1, ?2)").text (1, key).text (2, value).run();
}
} // namespace campus::library
