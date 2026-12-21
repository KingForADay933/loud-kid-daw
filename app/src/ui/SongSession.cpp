// LKA Campus song session. AGPLv3.
#include "SongSession.h"
#include "AudioImport.h"

namespace campus
{
SongSession::SongSession()
{
    doc = createNewSong();
    lastAutosave = juce::Time::getCurrentTime();
    startTimer (1000);
}

SongSession::~SongSession()
{
    stopTimer();
}

juce::String SongSession::getSongName() const
{
    if (folder) return folder->getFolder().getFileName();
    auto name = doc->getSong().getName();
    return name.isNotEmpty() ? name : juce::String ("Untitled");
}

void SongSession::replace (std::unique_ptr<SongDocument> d, std::optional<SongFolder> f)
{
    if (onSongClosing) onSongClosing();
    if (folder) folder->markClosedCleanly();
    doc = std::move (d);
    folder = std::move (f);
    if (folder) folder->markOpen();
    const auto notice = fixPoolRates();
    lastAutosave = juce::Time::getCurrentTime();
    changeCountAtAutosave = doc->getChangeCount();
    if (onSongReplaced) onSongReplaced();
    if (onTitleChanged) onTitleChanged();
    if (notice.isNotEmpty() && onNotice) onNotice (notice);
}

juce::String SongSession::fixPoolRates()
{
    if (! folder || doc->isReadOnly()) return {};
    const auto report = audioimport::convertPoolToSongRate (*doc, *folder);
    if (! report.anyFixed() && report.failed.isEmpty()) return {};

    juce::String note;
    if (report.anyFixed())
    {
        // A repair, not an edit: nothing to undo back to, and saved now so the next open is quick
        // and doesn't convert again. The original files stay in Audio/.
        doc->getUndoManager().clearUndoHistory();
        folder->save (*doc, savedBy());
        const auto n = (int) report.fixed.size();
        const auto rate = juce::String (doc->getSong().getSampleRate() / 1000.0, doc->getSong().getSampleRate() % 1000 == 0 ? 0 : 1);
        note << (n == 1 ? juce::String ("1 audio file was") : juce::String (n) + " audio files were")
             << " at another sample rate and played out of time with " << (n == 1 ? "its" : "their")
             << " waveform. Converted to " << rate << " kHz; the originals are still in Audio/.";
    }
    if (report.failed.size() > 0)
        note << (note.isEmpty() ? "" : " ") << "Could not convert " << report.failed.joinIntoString ("; ") << ".";
    return note;
}

void SongSession::newSong() { replace (createNewSong(), std::nullopt); }

void SongSession::adopt (std::unique_ptr<SongDocument> d, std::optional<SongFolder> f)
{
    replace (std::move (d), std::move (f));
}

SongFolder::LoadResult SongSession::open (const juce::File& sessionFile)
{
    auto r = SongFolder::loadFile (sessionFile);
    if (r.result.wasOk() && r.doc != nullptr)
        replace (std::move (r.doc), SongFolder (sessionFile.getParentDirectory()));
    return r;
}

juce::Result SongSession::save()
{
    if (! folder) return juce::Result::fail ("This song has no folder yet.");
    if (onBeforeSave) onBeforeSave();
    collectPadSounds();
    auto r = folder->save (*doc, savedBy());
    if (r.wasOk() && onTitleChanged) onTitleChanged();
    return r;
}

bool SongSession::collectPadSounds()
{
    // Spec 20 gap: a library sound given to a pad before the first save played from the library
    // forever. Every save now copies such sounds into Audio/ (Spec 2: a song folder holds its audio).
    if (! folder) return false;
    juce::StringArray failed;
    const int changed = audioimport::collectPadSounds (*doc, *folder, failed);
    if (! failed.isEmpty() && onNotice)
        onNotice ("Couldn't copy into the song: " + failed.joinIntoString ("; ") + ".");
    return changed > 0;
}

juce::Result SongSession::saveAs (const juce::File& parent, const juce::String& name)
{
    juce::File newFolder;
    if (onBeforeSave) onBeforeSave();
    if (! folder)
    {
        auto r = SongFolder::create (parent, name, newFolder);
        if (r.failed()) return r;
        SongFolder f (newFolder);
        r = f.save (*doc, savedBy());
        if (r.failed()) return r;
        folder = f;
        folder->markOpen();
    }
    else
    {
        auto r = folder->saveAs (*doc, parent, name, savedBy(), newFolder);
        if (r.failed()) return r;
        folder->markClosedCleanly();
        folder = SongFolder (newFolder);
        folder->markOpen();
    }
    // The song has a folder now: pads playing library files get their copies, saved at once.
    if (collectPadSounds())
        if (auto r = folder->save (*doc, savedBy()); r.failed()) return r;
    if (onTitleChanged) onTitleChanged();
    return juce::Result::ok();
}

juce::Result SongSession::importAudio (const juce::File& source, juce::String& audioIdOut)
{
    if (! folder) return juce::Result::fail ("Save the song first, so the audio has a folder to go in.");
    // Spec 2: Audio/ holds WAVs at the song's rate. MP3s, other formats and other rates are
    // converted here, once; the engine never resamples.
    audioimport::Imported imported;
    if (auto r = audioimport::importInto (source, folder->getSubfolder ("Audio"), doc->getSong().getSampleRate(), imported);
        r.failed())
        return r;
    audioIdOut = addImportedAudio (imported);
    return audioIdOut.isNotEmpty() ? juce::Result::ok() : juce::Result::fail ("The song is read-only.");
}

juce::String SongSession::addImportedAudio (const audioimport::Imported& imported)
{
    if (! folder) return {};
    RecordedFile rf;
    rf.file = folder->relativePathOf (imported.file);
    rf.hash = SongFolder::hashFile (imported.file);
    rf.channels = imported.channels;
    rf.length = imported.length;
    return SongEditor (*doc).addAudioFile (rf);
}

void SongSession::closeCleanly()
{
    if (folder) folder->markClosedCleanly();
}

void SongSession::timerCallback()
{
    if (! folder) return;
    const auto now = juce::Time::getCurrentTime();
    if (autosave.isDue (now, lastAutosave, doc->getChangeCount(), changeCountAtAutosave, isRecording && isRecording()))
    {
        if (onBeforeSave) onBeforeSave();
        folder->writeAutosave (*doc, savedBy(), now);
        lastAutosave = now;
        changeCountAtAutosave = doc->getChangeCount();
    }
}
} // namespace campus
