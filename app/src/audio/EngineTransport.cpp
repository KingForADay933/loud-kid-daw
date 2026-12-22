// LKA Campus: the engine-backed Transport. AGPLv3.
#include "EngineTransport.h"
#include "StarterKit.h"

namespace campus
{
std::unique_ptr<juce::PropertiesFile> EngineTransport::openSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Campus";
    o.filenameSuffix = "settings";
    o.folderName = "Loud Kid Audio" + juce::String (juce::File::getSeparatorString()) + "Campus";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

EngineTransport::EngineTransport (engine::ProcessorFactory factory)
    : engine (std::move (factory)), settings (openSettings())
{
    engine.startThreads();
    // Spec 19 preferences (per user): keep a capture buffer while armed, and its length.
    engine.setCaptureSettings (settings->getBoolValue ("captureBuffer", true), settings->getDoubleValue ("captureMinutes", 5.0));
    auto saved = settings->getXmlValue ("audioDevice");
    deviceError = device.initialise (saved.get());

    engine.onProblem = [this] (const juce::String& text) { if (onProblem) onProblem (text); };
    engine.onPassFinished = [this] (const engine::PassResult&, const engine::CommitResult&)
    {
        if (onRecordingFinished) onRecordingFinished();
    };
    openMidiInputs();
    device.manager().addMidiInputDeviceCallback ({}, this);
    startTimerHz (60);
}

EngineTransport::~EngineTransport()
{
    stopTimer();
    device.manager().removeMidiInputDeviceCallback ({}, this);
    saveDeviceSettings();
    engine.stop();
    engine.detach();
    device.manager().closeAudioDevice();
    engine.stopThreads();
}

void EngineTransport::saveDeviceSettings()
{
    if (auto xml = device.saveState())
    {
        settings->setValue ("audioDevice", xml.get());
        settings->saveIfNeeded();
    }
}

void EngineTransport::setSong (SongDocument* s)
{
    if (engine.isPlaying()) engine.stop();
    song = s;
    pinned.clear();
    if (s == nullptr) { engine.detach(); return; }
    kit::fillEmptyKits (*s);
    currentPatterns.clear();
    kit::setSongFolder (songFolder ? songFolder() : juce::File());   // pads' "song:" files (Spec 20)
    engine.attach (*s, songFolder ? songFolder() : juce::File());
    engine.locate (0);
}

void EngineTransport::songFolderChanged()
{
    if (song == nullptr) return;
    const auto pos = engine.getPosition();
    const auto patterns = currentPatterns;
    kit::setSongFolder (songFolder ? songFolder() : juce::File());
    engine.attach (*song, songFolder ? songFolder() : juce::File());
    for (auto& [track, pattern] : patterns)
        setCurrentPattern (track, pattern);
    engine.locate (pos);
}

void EngineTransport::play()
{
    if (! device.status().running && onProblem)
        onProblem ("No audio device is open, so nothing will be heard. Options > Audio settings picks one."
                   + (deviceError.isNotEmpty() ? " (" + deviceError + ")" : juce::String()));
    engine.play();
}

void EngineTransport::stop() { engine.stop(); }

void EngineTransport::record() { recordRange (std::nullopt); }

void EngineTransport::recordRange (std::optional<std::pair<juce::int64, juce::int64>> range)
{
    if (song != nullptr && (songFolder == nullptr || songFolder() == juce::File()))
    {
        if (onProblem) onProblem ("Save the song first: recordings are written into the song's folder.");
        return;
    }
    std::optional<engine::Engine::RecordRange> sel;
    if (range && range->second > range->first) sel = engine::Engine::RecordRange { range->first, range->second };
    auto r = engine.record (sel);
    if (r.failed() && onProblem) onProblem (r.getErrorMessage());
}

juce::StringArray EngineTransport::getInputChannelNames() const
{
    if (auto* d = const_cast<engine::DeviceHost&> (device).manager().getCurrentAudioDevice())
        return d->getInputChannelNames();
    return {};
}

int EngineTransport::getNumOutputPairs() const
{
    if (auto* d = const_cast<engine::DeviceHost&> (device).manager().getCurrentAudioDevice())
        return juce::jmax (1, d->getOutputChannelNames().size() / 2);
    return 1;
}

juce::Array<int> EngineTransport::getBufferSizes() const
{
    if (auto* d = const_cast<engine::DeviceHost&> (device).manager().getCurrentAudioDevice())
        return d->getAvailableBufferSizes();
    return {};
}

int EngineTransport::getBufferSize() const
{
    if (auto* d = const_cast<engine::DeviceHost&> (device).manager().getCurrentAudioDevice())
        return d->getCurrentBufferSizeSamples();
    return 0;
}

void EngineTransport::setBufferSize (int samples)
{
    auto& dm = device.manager();
    auto setup = dm.getAudioDeviceSetup();
    if (setup.bufferSize == samples) return;
    setup.bufferSize = samples;
    const auto err = dm.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty() && onProblem) onProblem ("The buffer size could not be changed: " + err);
    cachedStatus.clear();
    saveDeviceSettings();
}

double EngineTransport::getDeviceSampleRate() const
{
    if (auto* d = const_cast<engine::DeviceHost&> (device).manager().getCurrentAudioDevice())
        return d->getCurrentSampleRate();
    return 0.0;
}

double EngineTransport::getRoundTripMs() const
{
    return const_cast<engine::DeviceHost&> (device).status().running ? engine.liveLatencyMs() : 0.0;
}

void EngineTransport::setCurrentPattern (const juce::String& trackId, const juce::String& patternId)
{
    auto& current = currentPatterns[trackId];
    if (current == patternId) return;
    current = patternId;
    engine.setCurrentPattern (trackId, patternId);
}

bool EngineTransport::previewSound (const juce::File& file, bool startOnBar, double semitones, double gainDb)
{
    // Decoded here, at the device's rate (the engine never resamples), up to a minute.
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0) return false;
    const double outRate = getSampleRate();
    const double speed = reader->sampleRate / outRate * std::pow (2.0, semitones / 12.0);
    const int inLen = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    const int chans = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> in (chans, juce::jmax (1, inLen));
    in.clear();
    reader->read (&in, 0, inLen, 0, true, chans > 1);
    auto out = std::make_shared<juce::AudioBuffer<float>>();
    if (std::abs (speed - 1.0) < 1.0e-9)
        *out = std::move (in);
    else
    {
        const int outLen = juce::jmax (1, (int) (inLen / speed));
        out->setSize (chans, outLen);
        for (int c = 0; c < chans; ++c)
        {
            juce::WindowedSincInterpolator interp;
            interp.process (speed, in.getReadPointer (c), out->getWritePointer (c), outLen, inLen, 0);
        }
    }
    juce::int64 startAt = -1;
    if (startOnBar && engine.isPlaying() && song != nullptr)
    {
        // The next bar line at or after where the transport is now.
        const auto& map = song->getSong().getTempoMap();
        const auto bar = juce::jmax<juce::int64> (1, map.ticksPerBar());
        const auto now = engine.getPosition();
        const auto tick = map.samplesToTicks (now);
        startAt = map.ticksToSamples ((tick / bar + 1) * bar);
        if (startAt - now <= 0) startAt = -1;
    }
    engine.preview (std::move (out), juce::Decibels::decibelsToGain ((float) gainDb), startAt);
    return true;
}

std::optional<EngineTransport::LiveNote> EngineTransport::liveNoteFor (const juce::String& trackId, const juce::String& rowId, int note) const
{
    if (song == nullptr) return {};
    auto track = song->getSong().findTrack (trackId);
    auto rowTree = track.state.getChildWithName (P::rows).getChildWithProperty (P::id, rowId);
    if (! rowTree.isValid()) return {};
    Row row (rowTree);
    int channel = 1;
    if (row.getKind() == RowKind::hit)
    {
        note = engine::padNote (row.getTarget());
        if (note < 0) note = row.getRoot();
    }
    else
    {
        // A chromatic pad listens on its own channel (Spec 7), saved in the instrument's extra.
        const auto pad = track.getInstrument().getExtra().getProperty ("pads", {}).getProperty (row.getTarget(), {});
        const int ch = (int) pad.getProperty ("midiChannel", 0);
        channel = ch >= 2 && ch <= 16 ? ch : 2;
        if (track.getInstrument().getType() == InsertType::vst3) channel = 1;   // most synths listen on 1
        if (note < 0) note = row.getRoot();
    }
    return LiveNote { channel, juce::jlimit (0, 127, note) };
}

void EngineTransport::previewNote (const juce::String& trackId, const juce::String& rowId, int note, int velocity)
{
    const auto live = liveNoteFor (trackId, rowId, note);
    if (! live) return;
    engine.sendLiveMidi (trackId, juce::MidiMessage::noteOn (live->channel, live->note, (juce::uint8) juce::jlimit (1, 127, velocity)));
    held.push_back ({ trackId, live->channel, live->note, juce::Time::getMillisecondCounter() + 350 });
}

void EngineTransport::holdNotes (const juce::String& trackId, const juce::String& rowId, const std::vector<HeldNote>& notes)
{
    struct Wanted { Pinned at; int velocity; };
    std::vector<Wanted> wanted;
    for (auto& n : notes)
        if (const auto live = liveNoteFor (trackId, rowId, n.note))
            wanted.push_back ({ { trackId, live->channel, live->note, n.start }, n.velocity });
    const auto same = [] (const Pinned& a, const Pinned& b)
    {
        return a.track == b.track && a.channel == b.channel && a.note == b.note && a.start == b.start;
    };

    // Note-offs first, so a repeated pitch is let go before it is struck again.
    for (auto it = pinned.begin(); it != pinned.end();)
    {
        if (std::any_of (wanted.begin(), wanted.end(), [&] (const Wanted& w) { return same (w.at, *it); })) { ++it; continue; }
        engine.sendLiveMidi (it->track, juce::MidiMessage::noteOff (it->channel, it->note));
        it = pinned.erase (it);
    }
    for (auto& w : wanted)
    {
        if (std::any_of (pinned.begin(), pinned.end(), [&] (const Pinned& p) { return same (w.at, p); })) continue;
        // A brief preview of the same pitch must not cut this note off when its time is up.
        std::erase_if (held, [&] (const Held& h) { return h.track == w.at.track && h.channel == w.at.channel && h.note == w.at.note; });
        engine.sendLiveMidi (w.at.track, juce::MidiMessage::noteOn (w.at.channel, w.at.note, (juce::uint8) juce::jlimit (1, 127, w.velocity)));
        pinned.push_back (w.at);
    }
}

void EngineTransport::followSongRate()
{
    // The engine plays the song at the device's rate, sample for sample. If the interface runs at
    // another rate than the song's, everything plays fast or slow and drifts from its waveform,
    // so the interface follows the song (Spec 3). Only while stopped: switching restarts it.
    if (song == nullptr || engine.isPlaying() || engine.isRecording()) return;
    auto* dev = device.manager().getCurrentAudioDevice();
    if (dev == nullptr || ! engine.sampleRateMismatch()) { rateTriedFor = {}; return; }
    const auto key = dev->getName() + "@" + juce::String (song->getSong().getSampleRate());
    if (key == rateTriedFor) return;
    rateTriedFor = key;
    const auto problem = device.matchSampleRate ((double) song->getSong().getSampleRate());
    cachedStatus = {};
    if (problem.isNotEmpty() && onProblem) onProblem (problem);
    else saveDeviceSettings();
}

uint64_t EngineTransport::takeLateBlocks()
{
    const auto now = engine.core().stats.lateCallbacks.load();
    const auto late = now >= lateSeen ? now - lateSeen : 0;
    lateSeen = now;
    return late;
}

juce::String EngineTransport::getStatusText() const
{
    // The top bar repaints often; the device status is cheap but not free.
    const auto now = juce::Time::getMillisecondCounter();
    if (cachedStatus.isNotEmpty() && now - statusAt < 500) return cachedStatus;
    statusAt = now;

    auto st = const_cast<engine::DeviceHost&> (device).status();
    if (! st.running)
        cachedStatus = "No audio device";
    else
    {
        juce::String s = st.deviceName + "\n" + juce::String (st.sampleRate / 1000.0, 1) + " kHz, "
                       + juce::String (st.bufferSize) + " samples, " + juce::String (engine.liveLatencyMs(), 1) + " ms";
        if (engine.sampleRateMismatch()) s << " (song rate differs)";
        cachedStatus = s;
    }
    return cachedStatus;
}

void EngineTransport::openMidiInputs()
{
    // Spec 16: Campus listens to every MIDI keyboard connected; nothing to set up.
    juce::StringArray names;
    for (auto& d : juce::MidiInput::getAvailableDevices())
    {
        if (! device.manager().isMidiInputDeviceEnabled (d.identifier))
            device.manager().setMidiInputDeviceEnabled (d.identifier, true);
        names.add (d.name);
    }
    midiInputNames = names;
}

juce::StringArray EngineTransport::getMidiInputNames() const { return midiInputNames; }

void EngineTransport::setLiveMidiTarget (const juce::String& trackId, int noteChannel)
{
    liveChannel.store (noteChannel);
    if (trackId == liveTrack) return;
    // Notes still sounding on the old track would hang: all notes off there first.
    if (liveTrack.isNotEmpty())
        for (int ch = 1; ch <= 16; ++ch)
            engine.sendLiveMidi (liveTrack, juce::MidiMessage::allNotesOff (ch));
    liveTrack = trackId;
    engine.setLiveInputTrack (trackId);
}

void EngineTransport::setMidiCapture (bool on)
{
    const juce::ScopedLock sl (captureLock);
    captured.clear();
    capturing.store (on);
}

std::vector<Transport::TimedMidi> EngineTransport::takeCapturedMidi()
{
    const juce::ScopedLock sl (captureLock);
    std::vector<TimedMidi> out;
    out.swap (captured);
    return out;
}

void EngineTransport::setCaptureSettings (bool enabled, double minutes)
{
    engine.setCaptureSettings (enabled, minutes);
    settings->setValue ("captureBuffer", enabled);
    settings->setValue ("captureMinutes", minutes);
    settings->saveIfNeeded();
}

void EngineTransport::setMidiHistory (bool on, double keepSeconds)
{
    const juce::ScopedLock sl (captureLock);
    historySeconds = juce::jmax (1.0, keepSeconds);
    if (! on) history.clear();   // forgotten as soon as nothing is armed
    keepHistory.store (on);
}

std::vector<Transport::TimedMidi> EngineTransport::recentMidi() const
{
    const juce::ScopedLock sl (captureLock);
    return { history.begin(), history.end() };
}

Transport::CaptureOutcome EngineTransport::captureAudio (const juce::File& capturesFolder)
{
    CaptureOutcome out;
    engine::Engine::CaptureResult r;
    auto result = engine.capture (capturesFolder, r);
    out.ok = result.wasOk();
    out.message = result.getErrorMessage();
    out.toTimeline = r.toTimeline;
    out.files = r.files;
    out.seconds = r.seconds;
    for (auto& [track, ids] : r.commit.takesByTrack) out.takes += ids.size();
    if (out.ok && ! r.commit.problems.isEmpty()) out.message = r.commit.problems.joinIntoString (" ");
    return out;
}

void EngineTransport::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& in)
{
    // The MIDI driver's thread. Plays the instrument at once, and keeps the message (with where
    // the player heard the music) while recording.
    if (in.isActiveSense() || in.isMidiClock() || in.isSysEx()) return;
    auto m = in;
    const int ch = liveChannel.load();
    if (ch >= 1 && ch <= 16 && m.getChannel() > 0) m.setChannel (ch);
    engine.sendLiveInput (m);
    if (! capturing.load() && ! keepHistory.load()) return;
    const auto heard = engine.getAudiblePosition() - engine.core().getCountInLeft();
    const TimedMidi timed { m, heard, juce::Time::getMillisecondCounterHiRes(), engine.isPlaying() && engine.core().getCountInLeft() <= 0 };
    const juce::ScopedLock sl (captureLock);
    if (capturing.load() && captured.size() < 100000) captured.push_back (timed);
    if (keepHistory.load())
    {
        history.push_back (timed);
        while (! history.empty() && (timed.ms - history.front().ms > historySeconds * 1000.0 || history.size() > 200000))
            history.pop_front();
    }
}

void EngineTransport::timerCallback()
{
    engine.service();
    if (const auto now = juce::Time::getMillisecondCounter(); now - midiCheckedAt > 2000)
    {
        midiCheckedAt = now;
        if (juce::MidiInput::getAvailableDevices().size() != midiInputNames.size()) openMidiInputs();
    }
    followSongRate();
    const auto now = juce::Time::getMillisecondCounter();
    for (auto it = held.begin(); it != held.end();)
    {
        if ((juce::int32) (now - it->offAt) >= 0)
        {
            engine.sendLiveMidi (it->track, juce::MidiMessage::noteOff (it->channel, it->note));
            it = held.erase (it);
        }
        else
            ++it;
    }
}
} // namespace campus
