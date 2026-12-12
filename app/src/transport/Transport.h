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
#include "SongDocument.h"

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

    /** The metronome (Spec 8: one switch, plays in playback and recording when on). */
    virtual void setMetronome (bool) {}
    virtual bool getMetronome() const { return false; }

    /** Called on the message thread when recording or playback could not do what was asked, or
        stopped by itself (disk full, interface unplugged). The text is for the user. */
    std::function<void (const juce::String&)> onProblem;
    /** Called on the message thread when a recording pass has landed in the song. */
    std::function<void()> onRecordingFinished;

    /** Shown at the right of the top bar ("9.8 ms round trip", or "No audio engine yet"). */
    virtual juce::String getStatusText() const = 0;
};
} // namespace campus
