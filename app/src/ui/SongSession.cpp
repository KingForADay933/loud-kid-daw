// LKA Campus song session. AGPLv3.
#include "SongSession.h"
#include <juce_audio_formats/juce_audio_formats.h>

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
    lastAutosave = juce::Time::getCurrentTime();
    changeCountAtAutosave = doc->getChangeCount();
    if (onSongReplaced) onSongReplaced();
    if (onTitleChanged) onTitleChanged();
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
    auto r = folder->save (*doc, savedBy());
    if (r.wasOk() && onTitleChanged) onTitleChanged();
    return r;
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
    if (onTitleChanged) onTitleChanged();
    return juce::Result::ok();
}

juce::Result SongSession::importAudio (const juce::File& source, juce::String& audioIdOut)
{
    if (! folder) return juce::Result::fail ("Save the song first, so the audio has a folder to go in.");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (source));
    if (reader == nullptr) return juce::Result::fail ("Campus can't read " + source.getFileName() + ".");

    juce::File copy;
    if (auto r = folder->importCopy (source, copy); r.failed()) return r;
    RecordedFile rf;
    rf.file = folder->relativePathOf (copy);
    rf.hash = SongFolder::hashFile (copy);
    rf.channels = (int) reader->numChannels;
    // Pool lengths are at the song's rate (Spec 1); a file at another rate is resampled on playback.
    rf.length = (juce::int64) std::llround ((double) reader->lengthInSamples
                                            * doc->getSong().getSampleRate() / juce::jmax (1.0, reader->sampleRate));
    audioIdOut = SongEditor (*doc).addAudioFile (rf);
    return audioIdOut.isNotEmpty() ? juce::Result::ok() : juce::Result::fail ("The song is read-only.");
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
