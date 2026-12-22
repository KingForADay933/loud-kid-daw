// LKA Campus: the open song, its folder, saving, opening and autosave (Spec 2). AGPLv3.
#pragma once
#include "SongFolder.h"
#include "NewSong.h"
#include "Editor.h"

namespace campus::audioimport { struct Imported; }

namespace campus
{
/** Owns the one open song. The window asks it to make a new song, open, save and import; it
    autosaves every 2 minutes while there are changes (Spec 2) and keeps the crash marker. */
class SongSession : private juce::Timer
{
public:
    SongSession();
    ~SongSession() override;

    SongDocument& getDocument() { return *doc; }
    bool hasFolder() const { return folder.has_value(); }
    const SongFolder* getFolder() const { return folder ? &*folder : nullptr; }
    /** "Late Night", or "Untitled" for a song that was never saved. */
    juce::String getSongName() const;

    /** Called after New and Open replace the document (the old one is gone by then). */
    std::function<void()> onSongReplaced;
    /** The current song is about to be closed and freed (the engine lets go of it here). */
    std::function<void()> onSongClosing;
    /** Autosave never runs while recording (Spec 2). */
    std::function<bool()> isRecording;
    /** Called just before a save, Save As or autosave: VST3s write their current state into the
        song here, so Plugins/ gets what the user hears (Spec 2, Spec 11). */
    std::function<void()> onBeforeSave;
    /** A one-line note for the help strip (for example: audio converted to the song's rate on open). */
    std::function<void (const juce::String&)> onNotice;
    /** Called after a save, an autosave or anything that changes the title. */
    std::function<void()> onTitleChanged;

    void newSong();
    /** Replaces the song with a loaded one. Missing audio and warnings are reported, not fatal. */
    SongFolder::LoadResult open (const juce::File& sessionFile);
    /** Adopts an already-made document (demo song, recovery). */
    void adopt (std::unique_ptr<SongDocument>, std::optional<SongFolder>);

    /** Fails if the song has no folder yet (the window asks for one with Save As). */
    juce::Result save();
    /** First save of a new song, or Save As (copies the audio along, Spec 2). */
    juce::Result saveAs (const juce::File& parentFolder, const juce::String& songName);

    /** Copies a WAV into Audio/ and adds it to the pool. Needs a saved song. Returns the pool id. */
    juce::Result importAudio (const juce::File& source, juce::String& audioIdOut);
    /** Adds a file a BackgroundImport already wrote into this song's Audio/ to the pool. Returns
        its audio id (empty if the song is read-only or has no folder). */
    juce::String addImportedAudio (const audioimport::Imported&);

    static juce::String savedBy() { return juce::String ("Campus ") + CAMPUS_VERSION; }

    /** Undo journal: brings back the undo history written with the file whose SHA-256 this is
        (the session file, or the autosave opened after a crash). True if it did. */
    bool restoreUndoFor (const juce::String& openedFileHash);

    /** Clears the crash marker; called when the window closes normally. */
    void closeCleanly();

private:
    void timerCallback() override;
    void replace (std::unique_ptr<SongDocument>, std::optional<SongFolder>);
    /** Pool files at another rate than the song's are converted on open (they would play fast or
        slow, out of time with their waveforms). Returns the note for onNotice, empty if none. */
    juce::String fixPoolRates();
    /** Copies pads' library sounds into Audio/ (audioimport::collectPadSounds). True if any changed. */
    bool collectPadSounds();
    /** Undo/save.journal or Undo/autosave.journal in the song folder. */
    juce::File journalFile (bool forAutosave) const;
    /** Writes the undo steps next to the file just saved (or removes a journal that can't be). */
    void writeUndoJournal (const juce::File& savedFile, bool forAutosave);

    std::unique_ptr<SongDocument> doc;
    std::optional<SongFolder> folder;
    AutosavePolicy autosave;
    juce::Time lastAutosave;
    juce::uint64 changeCountAtAutosave = 0;
};
} // namespace campus
