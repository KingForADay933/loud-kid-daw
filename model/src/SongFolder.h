// LKA Campus session file: the song folder, saving, autosave and crash recovery (Spec 2). AGPLv3.
#pragma once
#include "SongDocument.h"

namespace campus
{
/** One saved song on disk:

        <Song name>/
            <Song name>.campus   session file (JSON)
            Audio/               recordings and imports, WAV; never overwritten or edited
            Plugins/             third-party plug-in state, one file per insert
            Backups/             autosaves (newest 10) and pre-upgrade copies
            Cache/               rebuildable data; also the "song is open" marker
            Unused/              audio moved out by "Clean up unused audio"
            Exports/             exported mixes (Spec 12)

    Nothing here deletes audio. The only files it ever deletes are autosaves past the newest 10
    and its own open marker. */
class SongFolder
{
public:
    explicit SongFolder (juce::File folder);

    static inline const juce::StringArray subfolders { "Audio", "Plugins", "Backups", "Cache", "Unused", "Exports" };
    static constexpr int autosavesKept = 10;
    static constexpr int autosaveIntervalSeconds = 120;

    /** Documents/Loud Kid Audio/Campus/Songs (Spec 2). */
    static juce::File defaultSongsDirectory();

    /** Makes a new, empty song folder under parent (adds a number if the name is taken). */
    static juce::Result create (const juce::File& parent, const juce::String& songName, juce::File& folderOut);

    juce::File getFolder() const { return folder; }
    juce::File getSubfolder (const juce::String& name) const { return folder.getChildFile (name); }
    /** The .campus file in the folder; if there is none yet, "<folder name>.campus". */
    juce::File getSessionFile() const;
    juce::File resolve (const juce::String& relativePath) const { return folder.getChildFile (relativePath); }
    juce::String relativePathOf (const juce::File& f) const;

    // ---- Save and load --------------------------------------------------------------------
    /** Saves atomically: writes beside the old file, flushes, then swaps it in with one rename.
        Writes third-party plug-in state files first. The first save after an upgrade first copies
        the old file into Backups/ with its version in the name. */
    juce::Result save (SongDocument&, const juce::String& savedBy);

    struct LoadResult
    {
        juce::Result result = juce::Result::ok();
        std::unique_ptr<SongDocument> doc;
        int fileVersion = 0;
        bool readOnly = false;            // made by a newer Campus
        juce::StringArray missingAudio;   // relative paths not found; their clips show as missing
        juce::StringArray warnings;       // integrity problems found (the song still opens)
    };
    LoadResult load() const;
    static LoadResult loadFile (const juce::File& sessionFile);

    /** Save As: a new song folder with copies of Audio/, Plugins/, Unused/ and Exports/, so the
        new song never depends on the old one. The document then belongs to the new folder. */
    juce::Result saveAs (SongDocument&, const juce::File& newParent, const juce::String& newName,
                         const juce::String& savedBy, juce::File& newFolderOut);

    // ---- Autosave -------------------------------------------------------------------------
    /** Writes Backups/<Song name> autosave <yyyy-mm-dd hh-mm-ss>.campus and keeps the newest 10.
        Does not mark the song saved. */
    juce::Result writeAutosave (const SongDocument&, const juce::String& savedBy, juce::Time now, juce::File* written = nullptr);
    juce::Array<juce::File> getAutosaves() const; // newest first

    // ---- Crash recovery -------------------------------------------------------------------
    /** Marker in Cache/ while the song is open; still there on the next open = it did not close cleanly. */
    void markOpen() const;
    void markClosedCleanly() const;
    bool wasLeftOpen() const;

    struct RecoveryChoice
    {
        juce::File file;
        juce::Time time;
    };
    /** The last manual save and the newest autosave, for the user to pick between. */
    std::vector<RecoveryChoice> getRecoveryChoices() const;

    /** Take files in Audio/ that are newer than the session file and that nothing in the song
        points at: recordings a crash cut off from the session (Spec 2). */
    juce::Array<juce::File> findOrphanTakeFiles (const Song&) const;

    // ---- Audio files ----------------------------------------------------------------------
    /** "<Track> P<pass> T<take>.wav" in Audio/, with characters Windows forbids replaced and a
        number added if the name is taken. An existing file is never replaced. */
    juce::File newTakeFile (const juce::String& trackName, int passNumber, int takeNumber) const;

    /** "<Track> C<n>.wav" in Audio/: a captured take (Spec 19), the first free number. */
    juce::File newCaptureFile (const juce::String& trackName) const;
    /** "<Track> R<n>.wav" in Audio/: a render in place or consolidate (Spec 21), the first free number. */
    juce::File newRenderFile (const juce::String& trackName) const;
    /** A name with the characters Windows forbids in file names replaced. */
    static juce::String safeFileName (const juce::String&);

    /** Copies a file into Audio/ (Spec 2 import rule) under a free name. Returns the copy. */
    juce::Result importCopy (const juce::File& source, juce::File& copyOut) const;

    /** SHA-256 of a file's bytes, as hex: the content hash used by "Find missing audio". */
    static juce::String hashFile (const juce::File&);

    /** Audio the song does not use: pool entries no take or clip points at, and WAVs in Audio/
        that are not in the pool. */
    juce::Array<juce::File> listUnusedAudio (const Song&) const;

    /** "Clean up unused audio": moves the ticked files to Unused/ and drops their pool entries
        (one undo step). Never deletes anything. */
    juce::Result moveToUnused (SongDocument&, const juce::Array<juce::File>& files);

private:
    juce::File folder;
};

/** Writes text to a file safely: temp file beside it, flush, rename over. UTF-8, no BOM. */
juce::Result writeFileAtomically (const juce::File& target, const juce::String& text);
juce::Result writeFileAtomically (const juce::File& target, const juce::MemoryBlock& data);

/** Problems a loaded song should not have: duplicate ids, dangling references, broken comps,
    pattern clips on the wrong track. Empty = clean. */
juce::StringArray checkIntegrity (const Song&);

/** When to autosave (Spec 2): every 2 minutes while there are changes the last autosave does
    not have, and never while recording. The app's timer asks this once a second or so. */
struct AutosavePolicy
{
    juce::RelativeTime interval = juce::RelativeTime::seconds (SongFolder::autosaveIntervalSeconds);

    bool isDue (juce::Time now, juce::Time lastAutosave, juce::uint64 changeCount,
                juce::uint64 changeCountAtLastAutosave, bool isRecording) const
    {
        return ! isRecording && changeCount != changeCountAtLastAutosave && now - lastAutosave >= interval;
    }
};
} // namespace campus
