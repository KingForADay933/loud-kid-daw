// LKA Campus: what the app window needs from the audio engine. AGPLv3.
//
// The window talks to playback only through this interface. The app uses EngineTransport
// (app/src/audio, the real engine and audio device). StubTransport (silent: it moves the
// playhead on a clock) is for tests and screenshots.
//
// Rules:
//   - Every call is made on the message thread.
//   - Positions are in samples at the song's sample rate (Spec 1); the window converts to
//     bars and beats with the song's TempoMap.
//   - getPositionSamples() is polled by the window about 60 times a second while playing, so
//     it must be cheap and must not lock against the audio thread.
//   - The loop range lives in the song (SongEditor::setLoop); the engine reads it from the model.
//   - "Stop returns to where playback started" (Spec 9) is done by the window, not the engine:
//     the window calls setPositionSamples() after stop() when that setting is on.
#pragma once
#include "Roll.h"
#include "SongDocument.h"
#include <optional>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace campus
{
class Transport
{
public:
    virtual ~Transport() = default;

    /** The song to play. Called after New and Open, and with nullptr before a song closes.
        The engine listens to the document itself (SongDocument::onStructureChanged /
        onParameterChanged are the window's; use a juce::ValueTree::Listener on getTree()). */
    virtual void setSong (SongDocument* song) = 0;
    /** The song's folder, asked for when the song is attached (recordings land there). */
    std::function<juce::File()> songFolder;
    /** The song got a folder (Save As) or moved. */
    virtual void songFolderChanged() {}

    virtual void play() = 0;
    virtual void stop() = 0;
    virtual bool isPlaying() const = 0;

    /** Ctrl+Space (Spec 8, R1). The engine decides which tracks record (armed ones). */
    virtual void record() = 0;
    virtual bool isRecording() const = 0;
    /** Record with a range (selection or punch markers, samples): pre-roll, punch over it,
        post-roll (Spec 4). Without one, the same as record(). */
    virtual void recordRange (std::optional<std::pair<juce::int64, juce::int64>> rangeSamples) { juce::ignoreUnused (rangeSamples); record(); }
    /** Pre- and post-roll lengths from the transport bar (0 = off; Ctrl+K). */
    virtual void setPrePostRoll (double /*preBars*/, double /*postBars*/) {}
    /** Alt+L: each loop cycle becomes a take (Spec 4). */
    virtual void setLoopRecord (bool) {}
    /** Ctrl+Period: stops and keeps the pass as an unused take (Spec 8). */
    virtual void discardPass() {}
    /** Plays a planned pass without recording audio (a MIDI pass): from its start, after its
        count-in, straight through a loop that would cut it. */
    virtual void playRoll (const RollPlan& planSamples) { setPositionSamples (planSamples.start); play(); }
    /** Which part of the roll around an audio recording is playing now (none while punched in). */
    enum class RollPhase { none, countIn, preRoll, postRoll };
    virtual RollPhase getRollPhase() const { return RollPhase::none; }
    /** True while a QuickPunch is punched in (Spec 8, R2). */
    virtual bool isPunchedIn() const { return false; }

    /** Listen (Spec 8): a vocal track plays one take whole instead of its comp; empty = comp. */
    virtual void setListenTake (const juce::String& /*trackId*/, const juce::String& /*takeId*/) {}

    // ---- The audio device, as the vocal booth panel needs it (Spec 8) ----------------------
    /** Physical input channel names (the Mic input menu). */
    virtual juce::StringArray getInputChannelNames() const { return { "Input 1", "Input 2" }; }
    /** Output pairs: 1 on a Scarlett 2i2 (no separate headphone send, Spec 8). */
    virtual int getNumOutputPairs() const { return 1; }
    virtual juce::Array<int> getBufferSizes() const { return { 32, 64, 128, 256, 512, 1024 }; }
    virtual int getBufferSize() const { return 128; }
    /** Changes the device setting for the whole app (Spec 8: Buffer size lives in the booth panel). */
    virtual void setBufferSize (int) {}
    virtual double getDeviceSampleRate() const { return 48000.0; }
    /** The round trip the singer hears, ms; 0 when there is no device. */
    virtual double getRoundTripMs() const { return 0.0; }

    virtual juce::int64 getPositionSamples() const = 0;
    virtual void setPositionSamples (juce::int64 position) = 0;

    /** Playback tool (Spec 9, Y): hear the song from a point while the mouse is held. */
    virtual void startAudition (juce::int64 fromSample) { setPositionSamples (fromSample); play(); }
    virtual void stopAudition() { stop(); }

    /** Pattern mode (Spec 6): the pattern an instrument track plays when the song is in Pattern. */
    virtual void setCurrentPattern (const juce::String& /*trackId*/, const juce::String& /*patternId*/) {}

    /** Plays one note of a grid row through its track's instrument, briefly, whether or not the
        transport runs: clicking a row name, a piano key, or drawing a note (Specs 6, 13).
        `note` is the pitch for note rows and ignored for hit rows. */
    virtual void previewNote (const juce::String& /*trackId*/, const juce::String& /*rowId*/, int /*note*/, int /*velocity*/) {}

    /** Alt+click in the piano roll (Spec 13): holds these notes of a row until the next call.
        Notes not already held start, held notes missing from the list stop; an empty list stops
        them all. `start` is the note's place in the pattern: it tells a repeated pitch from the
        same note still held. */
    struct HeldNote { int note = 60, velocity = 100; juce::int64 start = 0; };
    virtual void holdNotes (const juce::String& /*trackId*/, const juce::String& /*rowId*/, const std::vector<HeldNote>&) {}

    // ---- Sound browser preview (Spec 20) -------------------------------------------------------
    /** Plays a sound file on the preview bus: -6 dB (gainDb), straight to the main outputs after
        the master, so the master's Honor Roll never limits it. A loop asked for while the
        transport plays starts on the next bar (startOnBar). `semitones` repitches it by
        playback speed ("Preview at row note"). Returns false if the file can't be read. */
    virtual bool previewSound (const juce::File& /*file*/, bool /*startOnBar*/, double /*semitones*/ = 0.0, double /*gainDb*/ = -6.0) { return false; }
    virtual void stopPreview() {}
    virtual bool isPreviewing() const { return false; }

    // ---- MIDI keyboard (Spec 16) ------------------------------------------------------------
    /** Where the MIDI keyboard plays: an instrument track (empty = nowhere). noteChannel 1-16
        rewrites every note's channel (a Talent Show chromatic pad listens on its own); 0 keeps
        the channel played. */
    virtual void setLiveMidiTarget (const juce::String& /*trackId*/, int /*noteChannel*/) {}
    /** A message from the keyboard and the audible position (samples) when it arrived: where the
        player heard the music. Negative while a count-in plays (samples before it ends). */
    struct TimedMidi
    {
        juce::MidiMessage message;
        juce::int64 sample = 0;
        double ms = 0.0;          // when it arrived (Time::getMillisecondCounterHiRes), for capture while stopped
        bool playing = false;     // the transport was playing (Spec 19 MIDI capture)
    };
    /** While on, keyboard messages are kept for takeCapturedMidi(). */
    virtual void setMidiCapture (bool) {}
    virtual std::vector<TimedMidi> takeCapturedMidi() { return {}; }
    /** The MIDI inputs Campus listens to (every one connected). */
    virtual juce::StringArray getMidiInputNames() const { return {}; }
    /** Play after `samples` of click; the position holds still meanwhile (Pattern-mode count-in). */
    virtual void playWithCountIn (juce::int64 /*samples*/) { play(); }
    virtual bool isCountingIn() const { return false; }

    // ---- Capture (Spec 19) --------------------------------------------------------------------
    /** Ctrl+Shift+C for the armed audio inputs. Playing: the takes land in the song (one undo
        step). Stopped: the last phrase is written to `capturesFolder`. */
    struct CaptureOutcome
    {
        bool ok = false, toTimeline = false;
        juce::String message;          // why not, when !ok
        juce::Array<juce::File> files; // stopped: the WAVs written
        double seconds = 0.0;
        int takes = 0;
    };
    virtual CaptureOutcome captureAudio (const juce::File& /*capturesFolder*/) { return { false, false, "No audio engine: Capture needs the audio interface.", {}, 0.0, 0 }; }
    /** The "Capture on" light: an armed track's input is being kept. */
    virtual bool isCaptureOn() const { return false; }
    /** Preferences: "Keep a capture buffer while armed" and its length in minutes (1, 5 or 15). */
    virtual void setCaptureSettings (bool /*enabled*/, double /*minutes*/) {}
    virtual bool getCaptureEnabled() const { return true; }
    virtual double getCaptureMinutes() const { return 5.0; }
    /** MIDI capture: while on (an Instrument track is armed), keyboard messages are kept for
        `keepSeconds`. recentMidi() returns them, oldest first. */
    virtual void setMidiHistory (bool /*on*/, double /*keepSeconds*/) {}
    virtual std::vector<TimedMidi> recentMidi() const { return {}; }

    // ---- Automation (Spec 18) ----------------------------------------------------------------
    /** While `active`, a lane plays `value` (a control being held or latched) instead of its
        points; on release it glides back over glideSamples. */
    virtual void setAutomationOverride (const juce::String& /*laneId*/, bool /*active*/, float /*value*/, int /*glideSamples*/) {}
    /** Every lane back to its points at once (after a write pass is saved). */
    virtual void releaseAutomationOverrides() {}

    /** The metronome (Spec 8: one switch, plays in playback and recording when on). */
    virtual void setMetronome (bool) {}
    virtual bool getMetronome() const { return false; }

    /** Blocks that finished late (the audio fell behind) since the last call; for the slow
        plug-in hint (Spec 11). Message thread. */
    virtual uint64_t takeLateBlocks() { return 0; }

    /** Called on the message thread when recording or playback could not do what was asked, or
        stopped by itself (disk full, interface unplugged). The text is for the user. */
    std::function<void (const juce::String&)> onProblem;
    /** Called on the message thread when a recording pass has landed in the song. */
    std::function<void()> onRecordingFinished;

    /** Shown at the right of the top bar ("9.8 ms round trip", or "No audio engine yet"). */
    virtual juce::String getStatusText() const = 0;
};
} // namespace campus
