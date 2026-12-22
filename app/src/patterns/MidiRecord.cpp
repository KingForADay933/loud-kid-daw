// LKA Campus: recording a MIDI keyboard into patterns. AGPLv3.
#include "MidiRecord.h"
#include <algorithm>
#include <set>

namespace campus::patterns
{
// ---- NoteAssembler -----------------------------------------------------------------------------

void NoteAssembler::end (size_t i, juce::int64 tick)
{
    auto h = held[i];
    held.erase (held.begin() + (std::ptrdiff_t) i);
    if (h.taken) return;
    h.p.end = juce::jmax (h.p.start + 1, tick);
    done.push_back (h.p);
}

void NoteAssembler::noteOn (juce::int64 tick, int note, int velocity, const juce::String& row)
{
    // The same key struck again while it still sounds (held, or on the pedal) ends the first.
    for (size_t i = held.size(); i-- > 0;)
        if (held[i].p.note == note) end (i, tick);
    Held h;
    h.p = { tick, tick, note, juce::jlimit (1, 127, velocity), row };
    held.push_back (h);
}

void NoteAssembler::noteOff (juce::int64 tick, int note)
{
    for (size_t i = 0; i < held.size(); ++i)
    {
        if (held[i].p.note != note || ! held[i].keyDown) continue;
        if (pedalDown) held[i].keyDown = false;   // the pedal holds it
        else end (i, tick);
        return;
    }
}

void NoteAssembler::pedal (juce::int64 tick, bool down)
{
    pedalDown = down;
    if (down) return;
    for (size_t i = held.size(); i-- > 0;)
        if (! held[i].keyDown) end (i, tick);
}

std::vector<NoteAssembler::Played> NoteAssembler::takeStartedBefore (juce::int64 boundary)
{
    std::vector<Played> out;
    for (auto it = done.begin(); it != done.end();)
    {
        if (it->start < boundary) { out.push_back (*it); it = done.erase (it); }
        else ++it;
    }
    for (auto& h : held)
        if (! h.taken && h.p.start < boundary)
        {
            auto p = h.p;
            p.end = boundary;
            out.push_back (p);
            h.taken = true;
        }
    std::sort (out.begin(), out.end(), [] (const Played& a, const Played& b) { return a.start < b.start; });
    return out;
}

void NoteAssembler::closeHeld (juce::int64 tick)
{
    while (! held.empty()) end (held.size() - 1, tick);
}

std::vector<NoteAssembler::Played> NoteAssembler::takeAll (juce::int64 tick)
{
    while (! held.empty()) end (held.size() - 1, tick);
    auto out = done;
    done.clear();
    std::sort (out.begin(), out.end(), [] (const Played& a, const Played& b) { return a.start < b.start; });
    return out;
}

// ---- Rows --------------------------------------------------------------------------------------

namespace
{
bool isTalentShow (const Track& t) { return t.getInstrument().getType() == InsertType::talentShow; }

juce::String padName (int note)
{
    if (note < 36 || note > 99) return {};
    return juce::String::charToString ((juce::juce_wchar) ('A' + (note - 36) / 16)) + juce::String ((note - 36) % 16 + 1);
}

Row findRow (const Track& t, const juce::String& id)
{
    for (auto& r : t.getRows()) if (r.getId() == id) return r;
    return {};
}
} // namespace

juce::String chosenNoteRow (const Track& t, const juce::String& chosen)
{
    if (auto r = findRow (t, chosen); r.isValid() && r.getKind() == RowKind::note) return r.getId();
    for (auto& r : t.getRows()) if (r.getKind() == RowKind::note) return r.getId();
    return {};
}

juce::String rowForNote (const Track& t, const juce::String& chosen, int note)
{
    const auto picked = findRow (t, chosen);
    if (picked.isValid() && picked.getKind() == RowKind::note) return picked.getId();
    if (isTalentShow (t))
    {
        // A key on a pad's note plays that pad: its hit row, or a new one.
        if (const auto pad = padName (note); pad.isNotEmpty())
        {
            for (auto& r : t.getRows())
                if (r.getKind() == RowKind::hit && r.getTarget().equalsIgnoreCase (pad)) return r.getId();
            return "pad:" + pad;
        }
        return chosenNoteRow (t, {});
    }
    const auto row = chosenNoteRow (t, chosen);
    return row.isNotEmpty() ? row : juce::String ("new-note");
}

int liveChannelFor (const Track& t, const juce::String& chosen)
{
    if (! isTalentShow (t)) return 0;
    const auto r = findRow (t, chosen);
    if (! r.isValid() || r.getKind() != RowKind::note) return 0;
    const auto pad = t.getInstrument().getExtra().getProperty ("pads", {}).getProperty (r.getTarget(), {});
    const int ch = (int) pad.getProperty ("midiChannel", 0);
    return ch >= 2 && ch <= 16 ? ch : 2;
}

std::vector<std::pair<juce::int64, int>> songChunks (juce::int64 from, juce::int64 to, juce::int64 ticksPerBar, int maxBars)
{
    std::vector<std::pair<juce::int64, int>> out;
    if (ticksPerBar <= 0) return out;
    from = (from / ticksPerBar) * ticksPerBar;
    to = ((to + ticksPerBar - 1) / ticksPerBar) * ticksPerBar;
    for (auto t = from; t < to; t += (juce::int64) maxBars * ticksPerBar)
        out.push_back ({ t, (int) juce::jmin<juce::int64> (maxBars, (to - t) / ticksPerBar) });
    return out;
}

// ---- Session -----------------------------------------------------------------------------------

std::unique_ptr<MidiRecordSession> MidiRecordSession::forPattern (SongDocument& d, const juce::String& track, const juce::String& pattern, Options o)
{
    auto p = d.getSong().findPattern (pattern);
    if (! p.isValid()) return nullptr;
    std::unique_ptr<MidiRecordSession> s (new MidiRecordSession (d));
    s->trackId = track;
    s->patternId = pattern;
    s->patternMode = true;
    s->options = o;
    s->length = juce::jmax<juce::int64> (1, p.getLengthTicks());
    return s;
}

std::unique_ptr<MidiRecordSession> MidiRecordSession::forSong (SongDocument& d, const juce::String& track, juce::int64 from,
                                                               std::optional<std::pair<juce::int64, juce::int64>> r, Options o)
{
    std::unique_ptr<MidiRecordSession> s (new MidiRecordSession (d));
    s->trackId = track;
    s->patternMode = false;
    s->options = o;
    s->fromTick = juce::jmax<juce::int64> (0, from);
    s->range = r;
    return s;
}

juce::int64 MidiRecordSession::unwrap (juce::int64 raw)
{
    if (! patternMode) return raw;
    if (raw < 0) return raw;   // the count-in
    // The transport jumped back to the loop start: what follows is a new pass of the pattern.
    if (raw + length / 2 < lastRaw)
        offset += ((lastRaw + length - 1) / length) * length;
    lastRaw = raw;
    return offset + raw;
}

void MidiRecordSession::add (const juce::MidiMessage& m, juce::int64 rawTick, const juce::String& chosenRow)
{
    if (finished) return;
    auto tick = unwrap (rawTick);
    if (tick < 0)
    {
        // Played during the count-in: a pickup in its last beat lands on the downbeat; earlier
        // notes are dropped (guess, PR body).
        if (m.isNoteOn() && tick < -ticksPerQuarter) return;
        tick = 0;
    }
    const auto track = doc.getSong().findTrack (trackId);
    if (m.isNoteOn())
    {
        const auto row = rowForNote (track, chosenRow, m.getNoteNumber());
        if (row.isNotEmpty()) notes.noteOn (tick, m.getNoteNumber(), m.getVelocity(), row);
    }
    else if (m.isNoteOff())
        notes.noteOff (tick, m.getNoteNumber());
    else if (m.isSustainPedalOn())
        notes.pedal (tick, true);
    else if (m.isSustainPedalOff())
        notes.pedal (tick, false);
    // Pitch bend, mod wheel and other controllers play live only (Spec 16).
}

juce::String MidiRecordSession::resolveRow (const juce::String& choice)
{
    if (! choice.startsWith ("pad:") && choice != "new-note") return choice;
    if (auto it = madeRows.find (choice); it != madeRows.end()) return it->second;
    SongEditor ed (doc);
    const auto track = doc.getSong().findTrack (trackId);
    juce::String id;
    if (choice == "new-note")
    {
        id = chosenNoteRow (track, {});
        if (id.isEmpty()) id = ed.addRow (trackId, "Keys", RowKind::note, {}, 60);
    }
    else
    {
        const auto pad = choice.fromFirstOccurrenceOf ("pad:", false, false);
        const auto entry = track.getInstrument().getExtra().getProperty ("pads", {}).getProperty (pad, {});
        const auto name = entry.getProperty ("name", {}).toString();
        id = ed.addRow (trackId, name.isNotEmpty() ? name : "Pad " + pad, RowKind::hit, pad, 36 + (pad[0] - 'A') * 16 + pad.substring (1).getIntValue() - 1);
    }
    madeRows[choice] = id;
    return id;
}

void MidiRecordSession::commitCycle (int cycle)
{
    const auto cycleStart = (juce::int64) cycle * length, cycleEnd = cycleStart + length;
    auto played = notes.takeStartedBefore (cycleEnd);
    if (played.empty()) return;
    if (! doc.getSong().findPattern (patternId).isValid()) return;   // deleted mid-pass

    ScopedCommand cmd (doc, "Record cycle " + juce::String (cycle + 1));
    SongEditor ed (doc);
    std::vector<NoteData> data;
    std::set<juce::String> rows;
    for (auto& p : played)
    {
        const auto row = resolveRow (p.row);
        if (row.isEmpty()) continue;
        auto start = juce::jmax (cycleStart, p.start) - cycleStart;
        auto end = juce::jmin (cycleEnd, p.end) - cycleStart;
        if (options.quantize && options.quantizeTicks > 0)
        {
            const auto q = roundToGrid (start, options.quantizeTicks);
            end = juce::jmax (q + 1, end + (q - start));
            start = q;
            if (start >= length) { end -= start; start = 0; }   // quantized onto the loop point: the next downbeat is this cycle's start
            end = juce::jmin (end, length);
        }
        rows.insert (row);
        const bool isNoteRow = Row (doc.getSong().findTrack (trackId).state.getChildWithName (P::rows).getChildWithProperty (P::id, row)).getKind() == RowKind::note;
        data.push_back ({ row, start, juce::jmax<juce::int64> (1, end - start), p.velocity, isNoteRow ? p.note : -1, false });
    }
    if (options.replace)
    {
        std::vector<int> old;
        auto pat = doc.getSong().findPattern (patternId);
        for (auto& row : rows)
            for (auto& rn : rowNotes (pat, row)) old.push_back (rn.index);
        if (! old.empty()) ed.removeNotes (patternId, old);
    }
    if (data.empty()) return;
    ed.addNotes (patternId, data);
    added += (int) data.size();
    ++undoSteps;
}

void MidiRecordSession::advance (juce::int64 nowTick)
{
    if (! patternMode || finished) return;
    const auto now = unwrap (nowTick);
    // A short grace period after the loop point so a note played just before it is in.
    const auto grace = ticksPerQuarter / 8;
    while ((juce::int64) (nextCycle + 1) * length + grace <= now)
        commitCycle (nextCycle++);
}

juce::String MidiRecordSession::finish (juce::int64 stopTick)
{
    if (finished) return {};
    if (patternMode)
    {
        const auto stop = juce::jmax<juce::int64> (unwrap (stopTick), 0);
        notes.closeHeld (stop);   // keys still down at stop end there
        for (int guard = 0; ! notes.empty() && guard < 100000; ++guard)
            commitCycle (nextCycle++);
        finished = true;
        if (added == 0) return "Nothing was played.";
        return juce::String (added) + (added == 1 ? " note" : " notes") + " recorded in " + juce::String (undoSteps)
               + (undoSteps == 1 ? " cycle" : " cycles") + ". Ctrl+Z takes off the last one.";
    }

    finished = true;
    auto played = notes.takeAll (juce::jmax (stopTick, fromTick + 1));
    if (range.has_value())
    {
        std::vector<NoteAssembler::Played> kept;
        for (auto p : played)
        {
            if (p.start < range->first || p.start >= range->second) continue;
            p.end = juce::jmin (p.end, range->second);
            kept.push_back (p);
        }
        played = kept;
    }
    else
    {
        // Pre-roll before the playhead: a pickup in its last beat lands on the first beat recorded;
        // earlier notes were played along with the pre-roll and are dropped, as in a count-in.
        std::vector<NoteAssembler::Played> kept;
        for (auto p : played)
        {
            if (p.start < fromTick - ticksPerQuarter) continue;
            p.start = juce::jmax (p.start, fromTick);
            p.end = juce::jmax (p.end, p.start + 1);
            kept.push_back (p);
        }
        played = kept;
    }
    if (played.empty()) return "Nothing was played.";

    auto song = doc.getSong();
    const auto map = song.getTempoMap();
    const auto bar = map.ticksPerBar();
    juce::int64 from = range.has_value() ? range->first : fromTick, to = range.has_value() ? range->second : stopTick;
    for (auto& p : played) { from = juce::jmin (from, p.start); if (! range.has_value()) to = juce::jmax (to, p.end); }
    const auto chunks = songChunks (from, to, bar);
    auto track = song.findTrack (trackId);
    if (! track.isValid() || track.getLanes().empty()) return "The track is gone.";
    const auto laneId = track.getLanes().front().getId();

    ScopedCommand cmd (doc, "Record MIDI");
    SongEditor ed (doc);
    const auto base = track.getName() + " rec ";
    int number = 1;
    for (auto& p : song.getPatterns())
        if (p.getName().startsWith (base)) number = juce::jmax (number, p.getName().fromLastOccurrenceOf (" ", false, false).getIntValue() + 1);
    int made = 0;
    for (auto& [start, bars] : chunks)
    {
        const auto end = start + (juce::int64) bars * bar;
        std::vector<NoteData> data;
        for (auto& p : played)
        {
            if (p.start < start || p.start >= end) continue;
            const auto row = resolveRow (p.row);
            if (row.isEmpty()) continue;
            auto s = p.start - start, e = juce::jmin (p.end, end) - start;
            if (options.quantize && options.quantizeTicks > 0)
            {
                const auto q = juce::jmin (roundToGrid (s, options.quantizeTicks), end - start - 1);
                e = juce::jmax (q + 1, e + (q - s));
                s = q;
            }
            const bool isNoteRow = Row (doc.getSong().findTrack (trackId).state.getChildWithName (P::rows).getChildWithProperty (P::id, row)).getKind() == RowKind::note;
            data.push_back ({ row, s, juce::jmax<juce::int64> (1, e - s), p.velocity, isNoteRow ? p.note : -1, false });
        }
        if (data.empty()) continue;
        const auto pid = ed.addPattern (trackId, base + juce::String (number++));
        ed.setPatternBars (pid, bars);
        ed.addNotes (pid, data);
        ed.addPatternClip (laneId, pid, start);
        patternId = pid;
        added += (int) data.size();
        ++made;
    }
    undoSteps = made > 0 ? 1 : 0;
    if (made == 0) return "Nothing was played.";
    return juce::String (added) + (added == 1 ? " note" : " notes") + " recorded into " + juce::String (made)
           + (made == 1 ? " new pattern." : " new patterns.");
}

void MidiRecordSession::discard()
{
    if (! finished) finish (lastRaw);
    for (int i = 0; i < undoSteps; ++i) doc.undoLast();
    undoSteps = 0;
    added = 0;
}
} // namespace campus::patterns
