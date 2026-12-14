// LKA Campus session file: song folder, saving, autosave and crash recovery. AGPLv3.
#include "SongFolder.h"
#include "Editor.h"
#include "Ids.h"
#include "SessionJson.h"
#include <juce_cryptography/juce_cryptography.h>
#include <set>
#include <algorithm>
#include <functional>

namespace campus
{
namespace
{
const char* const sessionExtension = ".campus";
const char* const openMarkerName = "session-open.marker";

juce::String safeName (const juce::String& s)
{
    auto n = juce::File::createLegalFileName (s.trim());
    return n.isNotEmpty() ? n : juce::String ("Untitled");
}

/** dir/base+ext, or "base 2", "base 3"... if taken. An existing file is never chosen. */
juce::File freeChild (const juce::File& dir, const juce::String& base, const juce::String& ext)
{
    auto f = dir.getChildFile (base + ext);
    for (int n = 2; f.exists(); ++n)
        f = dir.getChildFile (base + " " + juce::String (n) + ext);
    return f;
}

void forEachInsert (const juce::ValueTree& t, const std::function<void (juce::ValueTree)>& fn)
{
    if (t.hasType (NodeType::Insert) || t.hasType (NodeType::Instrument))
        fn (t);
    for (auto c : t)
        forEachInsert (c, fn);
}

/** Every audio-pool id a take or an audio clip points at. */
std::set<juce::String> usedAudioIds (const Song& song)
{
    std::set<juce::String> used;
    for (auto& t : song.getTracks())
    {
        for (auto& lane : t.getClipLanes()) // take lanes too
            for (auto& c : lane.getClips())
                if (c.getKind() == ClipKind::audio)
                    used.insert (c.getSource());
    }
    return used;
}
} // namespace

juce::Result writeFileAtomically (const juce::File& target, const juce::MemoryBlock& data)
{
    if (! target.getParentDirectory().createDirectory())
        return juce::Result::fail ("Could not create " + target.getParentDirectory().getFullPathName());

    juce::TemporaryFile temp (target, juce::TemporaryFile::useHiddenFile);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return juce::Result::fail ("Could not write " + temp.getFile().getFullPathName() + " (" + out.getStatus().getErrorMessage() + ")");
        out.write (data.getData(), data.getSize());
        out.flush(); // JUCE flushes to the disk itself here (FlushFileBuffers / fsync)
        if (out.getStatus().failed())
            return juce::Result::fail ("Writing " + target.getFileName() + " failed: " + out.getStatus().getErrorMessage());
    }
    if (! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Could not replace " + target.getFullPathName() + ". The previous file is untouched.");
    return juce::Result::ok();
}

juce::Result writeFileAtomically (const juce::File& target, const juce::String& text)
{
    juce::MemoryBlock data (text.toRawUTF8(), text.getNumBytesAsUTF8()); // UTF-8, no BOM
    return writeFileAtomically (target, data);
}

juce::StringArray checkIntegrity (const Song& song)
{
    juce::StringArray problems;
    std::set<juce::String> ids;
    std::function<void (const juce::ValueTree&)> walk = [&] (const juce::ValueTree& t)
    {
        const auto id = t[P::id].toString();
        if (id.isNotEmpty() && ! ids.insert (id).second)
            problems.add ("Id used twice: " + id);
        for (auto c : t)
            walk (c);
    };
    walk (song.state);

    if (! song.getMaster().isValid()) problems.add ("The song has no master track.");
    if (! song.getMixBus().isValid()) problems.add ("The song has no mix bus.");

    for (auto& p : song.getPatterns())
        if (song.findTrack (p.getTrackId()).getType() != TrackType::instrument)
            problems.add ("Pattern " + p.getName() + " belongs to no instrument track.");

    for (auto& t : song.getTracks())
    {
        for (auto& lane : t.getLanes())
            for (auto& c : lane.getClips())
            {
                if (c.getKind() == ClipKind::pattern)
                {
                    auto p = song.findPattern (c.getSource());
                    if (! p.isValid()) problems.add ("Clip " + c.getId() + " plays a missing pattern.");
                    else if (p.getTrackId() != t.getId()) problems.add ("Clip " + c.getId() + " is on another track than its pattern.");
                }
                else if (! song.findAudioFile (c.getSource()).isValid())
                {
                    problems.add ("Clip " + c.getId() + " points at audio not in the pool.");
                }
            }

        std::set<juce::String> takeIds;
        for (auto& take : t.getTakes())
        {
            takeIds.insert (take.getId());
            for (auto& c : take.getClips())
            {
                if (c.getKind() != ClipKind::audio)
                    problems.add ("Take " + take.getId() + " holds a pattern clip.");
                else if (! song.findAudioFile (c.getSource()).isValid())
                    problems.add ("Take " + take.getId() + " points at audio not in the pool.");
                if (c.getLock() != LockMode::time)
                    problems.add ("Clip " + c.getId() + " on a take lane is not time-locked.");
            }
        }
        const auto comp = t.getComp();
        if (! Comp::isValid (comp))
            problems.add ("The comp on " + t.getName() + " has gaps, overlaps or silent ends.");
        for (auto& s : comp)
            if (s.take.isNotEmpty() && takeIds.count (s.take) == 0)
                problems.add ("The comp on " + t.getName() + " plays a take it does not have.");
    }
    return problems;
}

// ---- SongFolder ------------------------------------------------------------------------------

SongFolder::SongFolder (juce::File f) : folder (std::move (f)) {}

juce::File SongFolder::defaultSongsDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Loud Kid Audio").getChildFile ("Campus").getChildFile ("Songs");
}

juce::Result SongFolder::create (const juce::File& parent, const juce::String& songName, juce::File& out)
{
    if (! parent.createDirectory())
        return juce::Result::fail ("Could not create " + parent.getFullPathName());
    out = freeChild (parent, safeName (songName), "");
    if (! out.createDirectory())
        return juce::Result::fail ("Could not create " + out.getFullPathName());
    for (auto& s : subfolders)
        out.getChildFile (s).createDirectory();
    return juce::Result::ok();
}

juce::File SongFolder::getSessionFile() const
{
    auto found = folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + sessionExtension);
    found.sort();
    for (auto& f : found)
        if (! f.getFileName().startsWithChar ('.'))
            return f;
    return folder.getChildFile (folder.getFileName() + sessionExtension);
}

juce::String SongFolder::relativePathOf (const juce::File& f) const
{
    return f.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
}

juce::Result SongFolder::save (SongDocument& doc, const juce::String& savedBy)
{
    if (doc.isReadOnly())
        return juce::Result::fail ("This song was made by a newer Campus and is open read-only. Update Campus to save it.");
    for (auto& s : subfolders)
        folder.getChildFile (s).createDirectory();

    auto sessionFile = getSessionFile();

    // First save after an upgrade: keep the original, with its old version in the name (Spec 2).
    if (doc.getLoadedFormatVersion() > 0 && doc.getLoadedFormatVersion() < currentFormatVersion && sessionFile.existsAsFile())
    {
        auto backup = freeChild (getSubfolder ("Backups"),
            sessionFile.getFileNameWithoutExtension() + " format v" + juce::String (doc.getLoadedFormatVersion()), sessionExtension);
        if (! sessionFile.copyFileTo (backup))
            return juce::Result::fail ("Could not back up the original file before upgrading it. Nothing was saved.");
        doc.setLoadedFormatVersion (currentFormatVersion);
    }

    // Third-party plug-in state first, so the session file never points at a state file that is not there.
    juce::Result r = juce::Result::ok();
    forEachInsert (doc.getTree(), [&] (juce::ValueTree ins)
    {
        if (r.failed() || ! ins[P::vst3State].isBinaryData())
            return;
        r = writeFileAtomically (resolve (ins[P::stateFile].toString()), *ins[P::vst3State].getBinaryData());
    });
    if (r.failed())
        return r;

    r = writeFileAtomically (sessionFile, SessionJson::write (doc.getTree(), savedBy));
    if (r.wasOk())
        doc.markSaved();
    return r;
}

SongFolder::LoadResult SongFolder::load() const
{
    return loadFile (getSessionFile());
}

SongFolder::LoadResult SongFolder::loadFile (const juce::File& sessionFile)
{
    LoadResult out;
    if (! sessionFile.existsAsFile())
    {
        out.result = juce::Result::fail ("No session file at " + sessionFile.getFullPathName());
        return out;
    }
    juce::MemoryBlock bytes;
    if (! sessionFile.loadFileAsData (bytes))
    {
        out.result = juce::Result::fail ("Could not read " + sessionFile.getFullPathName());
        return out;
    }
    auto text = juce::String::createStringFromData (bytes.getData(), (int) bytes.getSize()); // skips a BOM if one was added by an editor

    auto parsed = SessionJson::read (text);
    if (parsed.result.failed())
    {
        out.result = parsed.result;
        return out;
    }

    SongFolder songFolder (sessionFile.getParentDirectory());
    auto& tree = parsed.song;

    // Third-party plug-in state back from Plugins/ (kept byte for byte even if the plug-in is missing).
    forEachInsert (tree, [&] (juce::ValueTree ins)
    {
        const auto path = ins[P::stateFile].toString();
        if (path.isEmpty())
            return;
        juce::MemoryBlock state;
        if (songFolder.resolve (path).loadFileAsData (state))
            ins.setProperty (P::vst3State, juce::var (state), nullptr);
        else
            out.warnings.add ("Plug-in state file missing: " + path);
    });

    for (auto a : tree.getChildWithName (P::audioPool))
    {
        const auto path = a[P::file].toString();
        if (! songFolder.resolve (path).existsAsFile())
        {
            a.setProperty (P::missing, true, nullptr);
            out.missingAudio.add (path);
        }
    }

    out.warnings.addArray (checkIntegrity (Song (tree)));
    out.fileVersion = parsed.fileVersion;
    out.readOnly = parsed.newerThanApp;
    out.doc = std::make_unique<SongDocument> (tree);
    out.doc->setReadOnly (parsed.newerThanApp);
    out.doc->setLoadedFormatVersion (parsed.fileVersion);
    out.doc->markSaved();
    return out;
}

juce::Result SongFolder::saveAs (SongDocument& doc, const juce::File& newParent, const juce::String& newName,
                                 const juce::String& savedBy, juce::File& newFolderOut)
{
    if (doc.isReadOnly())
        return juce::Result::fail ("This song is open read-only.");
    auto r = create (newParent, newName, newFolderOut);
    if (r.failed())
        return r;

    for (auto sub : { "Audio", "Plugins", "Unused", "Exports" })
    {
        auto from = getSubfolder (sub);
        if (from.isDirectory() && ! from.copyDirectoryTo (newFolderOut.getChildFile (sub)))
            return juce::Result::fail (juce::String ("Could not copy ") + sub + " into the new song folder.");
    }

    doc.getTree().setProperty (P::name, newName, nullptr);
    SongFolder target (newFolderOut);
    r = target.save (doc, savedBy);
    if (r.wasOk())
        folder = newFolderOut;
    return r;
}

// ---- Autosave --------------------------------------------------------------------------------

juce::Result SongFolder::writeAutosave (const SongDocument& doc, const juce::String& savedBy, juce::Time now, juce::File* written)
{
    auto backups = getSubfolder ("Backups");
    const auto base = getSessionFile().getFileNameWithoutExtension() + " autosave " + now.formatted ("%Y-%m-%d %H-%M-%S");
    auto file = freeChild (backups, base, sessionExtension);

    auto r = writeFileAtomically (file, SessionJson::write (const_cast<SongDocument&> (doc).getTree(), savedBy));
    if (r.failed())
        return r;
    if (written != nullptr)
        *written = file;

    auto all = getAutosaves();
    for (int i = autosavesKept; i < all.size(); ++i)
        all.getReference (i).deleteFile();
    return juce::Result::ok();
}

juce::Array<juce::File> SongFolder::getAutosaves() const
{
    auto files = getSubfolder ("Backups").findChildFiles (juce::File::findFiles, false,
                                                          juce::String ("* autosave *") + sessionExtension);
    // Names carry the date and time, so name order is time order.
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName() > b.getFileName(); });
    return files;
}

// ---- Crash recovery --------------------------------------------------------------------------

void SongFolder::markOpen() const
{
    auto marker = getSubfolder ("Cache").getChildFile (openMarkerName);
    marker.getParentDirectory().createDirectory();
    marker.replaceWithText (juce::Time::getCurrentTime().toISO8601 (true));
}

void SongFolder::markClosedCleanly() const
{
    getSubfolder ("Cache").getChildFile (openMarkerName).deleteFile();
}

bool SongFolder::wasLeftOpen() const
{
    return getSubfolder ("Cache").getChildFile (openMarkerName).existsAsFile();
}

std::vector<SongFolder::RecoveryChoice> SongFolder::getRecoveryChoices() const
{
    std::vector<RecoveryChoice> out;
    if (auto s = getSessionFile(); s.existsAsFile())
        out.push_back ({ s, s.getLastModificationTime() });
    if (auto a = getAutosaves(); ! a.isEmpty())
        out.push_back ({ a.getFirst(), a.getFirst().getLastModificationTime() });
    return out;
}

juce::Array<juce::File> SongFolder::findOrphanTakeFiles (const Song& song) const
{
    std::set<juce::String> known;
    for (auto& a : song.getAudioFiles())
        known.insert (a.getFile());

    const auto session = getSessionFile();
    const auto savedAt = session.existsAsFile() ? session.getLastModificationTime() : juce::Time();
    juce::Array<juce::File> out;
    for (auto& f : getSubfolder ("Audio").findChildFiles (juce::File::findFiles, false, "*.wav"))
        if (known.count (relativePathOf (f)) == 0 && f.getLastModificationTime() > savedAt)
            out.add (f);
    out.sort();
    return out;
}

// ---- Audio files -----------------------------------------------------------------------------

juce::File SongFolder::newTakeFile (const juce::String& trackName, int passNumber, int takeNumber) const
{
    const auto base = safeName (trackName) + " P" + juce::String (passNumber).paddedLeft ('0', 3)
                    + " T" + juce::String (takeNumber);
    return freeChild (getSubfolder ("Audio"), base, ".wav");
}

juce::File SongFolder::newCaptureFile (const juce::String& trackName) const
{
    // "<Track> C<n>.wav" (Spec 19), the first number not yet on disk.
    auto audio = getSubfolder ("Audio");
    auto f = audio.getChildFile (safeName (trackName) + " C1.wav");
    for (int n = 2; f.exists(); ++n)
        f = audio.getChildFile (safeName (trackName) + " C" + juce::String (n) + ".wav");
    return f;
}

juce::File SongFolder::newRenderFile (const juce::String& trackName) const
{
    // "<Track> R<n>.wav" (Spec 21, Spec 2's naming: never replacing an existing file).
    auto audio = getSubfolder ("Audio");
    auto f = audio.getChildFile (safeName (trackName) + " R1.wav");
    for (int n = 2; f.exists() || f.getSiblingFile (f.getFileName() + ".partial").exists(); ++n)
        f = audio.getChildFile (safeName (trackName) + " R" + juce::String (n) + ".wav");
    return f;
}

juce::String SongFolder::safeFileName (const juce::String& name) { return safeName (name); }

juce::Result SongFolder::importCopy (const juce::File& source, juce::File& copyOut) const
{
    auto audio = getSubfolder ("Audio");
    audio.createDirectory();
    copyOut = freeChild (audio, safeName (source.getFileNameWithoutExtension()), source.getFileExtension());
    if (! source.copyFileTo (copyOut))
        return juce::Result::fail ("Could not copy " + source.getFileName() + " into the song folder.");
    return juce::Result::ok();
}

juce::String SongFolder::hashFile (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk())
        return {};
    return juce::SHA256 (in).toHexString();
}

juce::Array<juce::File> SongFolder::listUnusedAudio (const Song& song) const
{
    const auto used = usedAudioIds (song);
    std::set<juce::String> inPool;
    juce::Array<juce::File> out;
    for (auto& a : song.getAudioFiles())
    {
        inPool.insert (a.getFile());
        if (used.count (a.getId()) == 0 && resolve (a.getFile()).existsAsFile())
            out.addIfNotAlreadyThere (resolve (a.getFile()));
    }
    for (auto& f : getSubfolder ("Audio").findChildFiles (juce::File::findFiles, false, "*.wav"))
        if (inPool.count (relativePathOf (f)) == 0)
            out.addIfNotAlreadyThere (f);
    out.sort();
    return out;
}

juce::Result SongFolder::moveToUnused (SongDocument& doc, const juce::Array<juce::File>& files)
{
    if (doc.isReadOnly())
        return juce::Result::fail ("This song is open read-only.");
    const auto song = doc.getSong();
    const auto used = usedAudioIds (song);
    auto unused = getSubfolder ("Unused");
    unused.createDirectory();

    ScopedCommand cmd (doc, "Clean up unused audio");
    for (auto& f : files)
    {
        const auto rel = relativePathOf (f);
        auto entry = doc.getTree().getChildWithName (P::audioPool).getChildWithProperty (P::file, rel);
        if (entry.isValid() && used.count (entry[P::id].toString()) > 0)
            return juce::Result::fail (f.getFileName() + " is still used by the song.");

        auto dest = freeChild (unused, f.getFileNameWithoutExtension(), f.getFileExtension());
        if (! f.moveFileTo (dest))
            return juce::Result::fail ("Could not move " + f.getFileName() + " to Unused.");
        if (entry.isValid())
            entry.getParent().removeChild (entry, cmd.um());
    }
    return juce::Result::ok();
}
} // namespace campus
