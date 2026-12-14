// LKA Campus: MIDI capture (Spec 19). AGPLv3.
#include "MidiCapture.h"

namespace campus::patterns
{
std::vector<TimedMidi> playedSince (const std::vector<TimedMidi>& history, double playStartMs)
{
    std::vector<TimedMidi> out;
    for (auto& e : history)
        if (e.playing && e.ms >= playStartMs - 1.0)
            out.push_back (e);
    return out;
}

std::vector<TimedMidi> lastPhrase (const std::vector<TimedMidi>& history, double gapMs)
{
    // Walk forward counting what sounds (keys down, the pedal); a note-on after `gapMs` of
    // nothing sounding starts a new phrase.
    size_t start = history.size();
    int held = 0;
    bool pedal = false, any = false;
    double quietSince = -1.0e12;
    for (size_t i = 0; i < history.size(); ++i)
    {
        const auto& m = history[i].message;
        const auto ms = history[i].ms;
        if (m.isNoteOn())
        {
            if (held == 0 && ! pedal && (! any || ms - quietSince >= gapMs))
                start = i;
            any = true;
            ++held;
        }
        else if (m.isNoteOff())
        {
            held = juce::jmax (0, held - 1);
            if (held == 0 && ! pedal) quietSince = ms;
        }
        else if (m.isSustainPedalOn()) pedal = true;
        else if (m.isSustainPedalOff())
        {
            pedal = false;
            if (held == 0) quietSince = ms;
        }
    }
    if (start >= history.size()) return {};
    return { history.begin() + (std::ptrdiff_t) start, history.end() };
}

namespace
{
bool hasNoteOn (const std::vector<TimedMidi>& v)
{
    return std::any_of (v.begin(), v.end(), [] (const TimedMidi& e) { return e.message.isNoteOn(); });
}
} // namespace

CaptureMidiResult capturePlayed (SongDocument& doc, const juce::String& trackId, const std::vector<TimedMidi>& played,
                                 bool patternMode, const juce::String& patternId, juce::int64 fromTick, juce::int64 nowTick,
                                 const juce::String& chosenRow)
{
    CaptureMidiResult r;
    if (! hasNoteOn (played)) { r.message = "Nothing was played on the keyboard since play started."; return r; }
    const auto map = doc.getSong().getTempoMap();
    auto toTicks = [&] (juce::int64 s) { return s >= 0 ? map.samplesToTicks (s) : -map.samplesToTicks (-s); };
    MidiRecordSession::Options options;   // overdub, as played (Spec 19: "exactly as a pass would have")
    ScopedCommand cmd (doc, "Capture MIDI");
    auto session = patternMode ? MidiRecordSession::forPattern (doc, trackId, patternId, options)
                               : MidiRecordSession::forSong (doc, trackId, fromTick, std::nullopt, options);
    if (session == nullptr) { r.message = "There is no pattern to capture into."; return r; }
    juce::int64 last = fromTick;
    for (auto& e : played)
    {
        const auto tick = toTicks (e.sample);
        session->add (e.message, tick, chosenRow);
        last = tick;
    }
    if (patternMode) session->advance (last);
    session->finish (juce::jmax (last, nowTick));
    r.notes = session->notesAdded();
    r.patternId = session->getPatternId();
    r.ok = r.notes > 0;
    r.message = r.ok ? "Captured " + juce::String (r.notes) + (r.notes == 1 ? " note" : " notes") + " played since play started. Ctrl+Z takes it off."
                     : juce::String ("Nothing to capture: the notes played had nowhere to go on this track.");
    return r;
}

CaptureMidiResult capturePhrase (SongDocument& doc, const juce::String& trackId, const std::vector<TimedMidi>& phrase,
                                 const juce::String& chosenRow, int maxBars)
{
    CaptureMidiResult r;
    if (! hasNoteOn (phrase)) { r.message = "Nothing to capture: no notes were played."; return r; }
    auto song = doc.getSong();
    const auto map = song.getTempoMap();
    const double t0 = std::find_if (phrase.begin(), phrase.end(), [] (const TimedMidi& e) { return e.message.isNoteOn(); })->ms;
    // At the song's tempo, from the first note (beat 1). Phase 2 never guesses the tempo.
    const double ticksPerMs = song.getBpm() / 60.0 * (double) ticksPerQuarter / 1000.0;
    auto toTicks = [&] (double ms) { return (juce::int64) std::llround (juce::jmax (0.0, ms - t0) * ticksPerMs); };
    const auto bar = map.ticksPerBar();
    juce::int64 lastTick = 0;
    for (auto& e : phrase)
        if (e.ms >= t0) lastTick = juce::jmax (lastTick, toTicks (e.ms));
    const int bars = (int) juce::jlimit<juce::int64> (1, maxBars, lastTick / bar + 1);
    const auto length = (juce::int64) bars * bar;

    ScopedCommand cmd (doc, "Capture MIDI");
    SongEditor ed (doc);
    const auto id = ed.addPattern (trackId);
    if (id.isEmpty()) { r.message = "Capture MIDI needs an instrument track."; return r; }
    ed.setPatternBars (id, bars);
    auto session = MidiRecordSession::forPattern (doc, trackId, id, {});
    if (session == nullptr) return r;
    for (auto& e : phrase)
    {
        if (e.ms < t0) continue;   // a pedal pressed before the first note
        const auto tick = toTicks (e.ms);
        if (e.message.isNoteOn() && tick >= length) continue;   // past the last whole bar kept
        session->add (e.message, juce::jmin (tick, length - 1), chosenRow);
    }
    session->finish (length - 1);
    r.notes = session->notesAdded();
    r.patternId = id;
    r.ok = r.notes > 0;
    auto p = doc.getSong().findPattern (id);
    r.message = r.ok ? "Captured the last phrase as " + p.getName() + " (" + juce::String (bars) + (bars == 1 ? " bar, " : " bars, ")
                           + juce::String (r.notes) + (r.notes == 1 ? " note" : " notes") + "), at the song's tempo."
                     : juce::String ("Nothing to capture: the notes played had nowhere to go on this track.");
    if (! r.ok) ed.deletePattern (id);
    return r;
}
} // namespace campus::patterns
