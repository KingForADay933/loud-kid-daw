// LKA Campus: what the app window needs from the audio engine. AGPLv3.
//
// The window talks to playback only through this interface. Until the real engine library
// lands, the app uses StubTransport (silent: it moves the playhead on a clock). The engine
// provides its own implementation; the window code does not change.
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

    /** Shown at the right of the top bar ("9.8 ms round trip", or "No audio engine yet"). */
    virtual juce::String getStatusText() const = 0;
};
} // namespace campus
