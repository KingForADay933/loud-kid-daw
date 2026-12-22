// LKA Campus engine: model -> snapshot. AGPLv3.
#include "Snapshot.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <set>
#include <cmath>

namespace campus::engine
{
int SessionSnapshot::indexOf (const juce::String& trackId) const
{
    for (size_t i = 0; i < tracks.size(); ++i)
        if (tracks[i].id == trackId)
            return (int) i;
    return -1;
}

std::pair<int, int> parseInput (const juce::String& s)
{
    if (! s.startsWithIgnoreCase ("in")) return { -1, 0 };
    const auto rest = s.substring (2);
    const int first = rest.upToFirstOccurrenceOf ("+", false, false).getIntValue();
    if (first < 1) return { -1, 0 };
    if (rest.contains ("+"))
    {
        const int second = rest.fromFirstOccurrenceOf ("+", false, false).getIntValue();
        return { first - 1, second == first + 1 ? 2 : 1 };
    }
    return { first - 1, 1 };
}

std::pair<int, int> parseOutput (const juce::String& s)
{
    if (! s.startsWithIgnoreCase ("out")) return { -1, 0 };
    const auto rest = s.substring (3);
    const int first = rest.upToFirstOccurrenceOf ("+", false, false).getIntValue();
    if (first < 1) return { -1, 0 };
    return { first - 1, rest.contains ("+") ? 2 : 1 };
}

int padNote (const juce::String& pad)
{
    if (pad.length() < 2) return -1;
    const auto bank = juce::CharacterFunctions::toUpperCase (pad[0]) - 'A';
    const int n = pad.substring (1).getIntValue();
    if (bank < 0 || bank > 3 || n < 1 || n > 16) return -1;
    return 36 + bank * 16 + (n - 1);
}

float fadeGain (float x, float curve) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);
    const float linear = x;
    if (curve >= 0.0f)
    {
        const float fast = std::sin (x * juce::MathConstants<float>::halfPi); // equal power
        return linear + curve * (fast - linear);
    }
    const float slow = x * x;
    return linear + (-curve) * (slow - linear);
}

namespace
{
float dbToGain (double db)
{
    return db <= -150.0 ? 0.0f : (float) juce::Decibels::decibelsToGain (db, -150.0);
}

int fileIndexFor (SessionSnapshot& snap, std::map<juce::String, int>& byId, const Song& song,
                  const juce::File& folder, const juce::String& audioId)
{
    if (auto it = byId.find (audioId); it != byId.end())
        return it->second;
    auto af = song.findAudioFile (audioId);
    if (! af.isValid())
        return -1;
    FileRef ref;
    ref.file = folder.getChildFile (af.getFile());
    ref.channels = af.getChannels();
    ref.length = af.getLength();
    ref.missing = af.isMissing() || ! ref.file.existsAsFile();
    snap.files.push_back (ref);
    const int idx = (int) snap.files.size() - 1;
    byId[audioId] = idx;
    return idx;
}

InsertInfo insertInfo (const Insert& in)
{
    InsertInfo i;
    i.id = in.getId();
    i.type = in.getType();
    i.slot = in.getSlot();
    i.bypass = in.isBypassed();
    i.params = in.getParams();
    i.extra = in.getExtra();
    if (! in.isBuiltIn())
    {
        i.classId = in.state[P::classId].toString();
        i.name = in.state[P::name].toString();
        i.vendor = in.state[P::vendor].toString();
        i.version = in.state[P::version].toString();
        if (auto* mb = in.state[P::vst3State].getBinaryData())
            i.state = std::make_shared<const juce::MemoryBlock> (*mb);
    }
    return i;
}

/** The MIDI channel a chromatic pad listens on, from Talent Show's saved `extra` (Spec 7);
    channel 2 when the instrument does not say. A VST3 instrument gets channel 1: many synths
    listen only there. */
int chromaticChannel (const std::optional<InsertInfo>& instrument, const juce::String& pad)
{
    if (instrument.has_value())
    {
        if (instrument->type == InsertType::vst3)
            return 1;
        const auto pads = instrument->extra.getProperty ("pads", {});
        const auto p = pads.getProperty (pad, {});
        const int ch = (int) p.getProperty ("midiChannel", 0);
        if (ch >= 2 && ch <= 16)
            return ch;
    }
    return 2;
}

/** Pattern notes in ticks, relative to the pattern's start, with swing applied (Spec 6:
    swing delays every second step; 100 % lands it on the triplet). */
struct TickNote { juce::int64 tick, length; int channel, note, velocity; bool slide; };

std::vector<TickNote> patternNotes (const Pattern& pattern, const Track& track, const std::optional<InsertInfo>& instrument)
{
    // Row mute and solo are the grid's own (Spec 6): a muted row, or any row while another is
    // soloed, plays nothing.
    std::map<juce::String, Row> rows;
    bool anySolo = false;
    for (auto& r : track.getRows())
        anySolo = anySolo || (bool) r.state[P::solo];
    for (auto& r : track.getRows())
        if (! (bool) r.state[P::mute] && (! anySolo || (bool) r.state[P::solo]))
            rows[r.getId()] = r;

    const auto step = juce::jmax<juce::int64> (1, pattern.getStepTicks());
    const double swing = juce::jlimit (0.0, 100.0, pattern.getSwing()) / 100.0;
    std::vector<TickNote> out;
    for (auto& n : pattern.getNotes())
    {
        if (n.isMuted()) continue;   // format 10: kept and drawn, never played
        auto it = rows.find (n.getRow());
        if (it == rows.end()) continue;
        const auto& row = it->second;
        TickNote t {};
        t.tick = n.getTick();
        t.length = juce::jmax<juce::int64> (1, n.getLengthTicks());
        t.velocity = juce::jlimit (1, 127, n.getVelocity() > 0 ? n.getVelocity() : 100);
        t.slide = n.getSlide();
        if (row.getKind() == RowKind::hit)
        {
            const int pn = padNote (row.getTarget());
            t.channel = 1;
            t.note = pn >= 0 ? pn : juce::jlimit (0, 127, row.getRoot());
        }
        else
        {
            t.channel = chromaticChannel (instrument, row.getTarget());
            t.note = juce::jlimit (0, 127, n.hasNote() ? n.getNote() : row.getRoot());
        }
        // Swing: a note that starts inside an odd step moves later by up to a third of a step.
        if (swing > 0.0 && ((t.tick / step) % 2) == 1)
            t.tick += (juce::int64) std::llround (swing * (double) step / 3.0);
        // A roll (step-grid ratchet, format 8) repeats the note every rollTicks over its length.
        // Its hits move with the note's swing as a block, ramp velocity linearly between the
        // first and last hit, and (note rows) ramp pitch to rollPitch. Only the last hit slides.
        const juce::int64 roll = rollTicksAllowed (n.getRollTicks());
        if (roll > 0 && roll < t.length)
        {
            const int hits = (int) ((t.length + roll - 1) / roll);
            const double ramp = juce::jlimit (-100, 100, n.getRollVelocity()) / 100.0;
            const int pitch = row.getKind() == RowKind::note ? juce::jlimit (-24, 24, n.getRollPitch()) : 0;
            for (int k = 0; k < hits; ++k)
            {
                const double pos = hits > 1 ? (double) k / (double) (hits - 1) : 1.0;
                // Fade out (ramp < 0): full, down to (1 + ramp). Fade in (ramp > 0): (1 - ramp) up to full.
                const double scale = ramp < 0.0 ? 1.0 + ramp * pos : 1.0 - ramp * (1.0 - pos);
                TickNote h = t;
                h.tick = t.tick + (juce::int64) k * roll;
                h.length = juce::jmin (roll, t.length - (juce::int64) k * roll);
                h.velocity = juce::jlimit (1, 127, (int) std::lround (t.velocity * scale));
                h.note = juce::jlimit (0, 127, t.note + (int) std::lround (pitch * pos));
                h.slide = t.slide && k == hits - 1;
                out.push_back (h);
            }
            continue;
        }
        out.push_back (t);
    }
    return out;
}

/** Lays a pattern into [clipStart, clipStart + length) starting `offset` ticks into the pattern,
    repeating it as often as it fits (Spec 6: a longer clip repeats the pattern). */
void placePattern (std::vector<NoteEvent>& out, const std::vector<TickNote>& notes, juce::int64 patternLength,
                   juce::int64 clipStartTick, juce::int64 clipLengthTicks, juce::int64 offsetTicks, const TempoMap& map)
{
    if (patternLength <= 0 || clipLengthTicks <= 0) return;
    const auto from = offsetTicks, to = offsetTicks + clipLengthTicks;
    const auto firstCycle = juce::jmax<juce::int64> (0, from / patternLength - 1);
    const auto lastCycle = to / patternLength + 1;
    for (auto c = firstCycle; c <= lastCycle; ++c)
        for (auto& n : notes)
        {
            const auto t = c * patternLength + n.tick;
            if (t < from || t >= to) continue;
            const auto startTick = clipStartTick + (t - from);
            const auto endTick = juce::jmin (clipStartTick + clipLengthTicks, startTick + n.length);
            NoteEvent e;
            e.time = map.ticksToSamples (startTick);
            e.length = juce::jmax<juce::int64> (1, map.ticksToSamples (endTick) - e.time);
            e.channel = n.channel;
            e.note = n.note;
            e.velocity = n.velocity;
            out.push_back (e);
            if (n.slide)
                out.back().velocity = -n.velocity; // marked; resolved after sorting
        }
}

/** Slide notes (Spec 6 note rows) hold until just after the next note on the same channel starts,
    so a mono chromatic pad glides into it (Spec 7). */
void finishNotes (std::vector<NoteEvent>& notes)
{
    std::stable_sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.time < b.time; });
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (notes[i].velocity >= 0) continue;
        notes[i].velocity = -notes[i].velocity;
        for (size_t j = i + 1; j < notes.size(); ++j)
            if (notes[j].channel == notes[i].channel && notes[j].time > notes[i].time)
            {
                notes[i].length = juce::jmax (notes[i].length, notes[j].time - notes[i].time + 1);
                break;
            }
    }
}

/** One lane's audio clips -> regions. Clips overlapping on the same lane crossfade, equal power,
    as long as the overlap, unless a manual fade is drawn there (Spec 9, X2). */
std::vector<Region> laneRegions (const std::vector<Clip>& clips, SessionSnapshot& snap, std::map<juce::String, int>& files,
                                 const Song& song, const juce::File& folder, const TempoMap& map, const SnapshotOptions& options,
                                 std::vector<Clip>* sources = nullptr)
{
    struct Placed { Region r; bool manualIn, manualOut; Clip clip; };
    std::vector<Placed> placed;
    for (auto& clip : clips)
    {
        if (clip.getKind() != ClipKind::audio || clip.isMuted()) continue;
        const int fi = fileIndexFor (snap, files, song, folder, clip.getSource());
        if (fi < 0) continue;
        Placed p {};
        p.r.file = fi;
        p.r.start = clip.getStartSamples (map);
        p.r.length = clip.getLength();
        p.r.fileOffset = clip.getOffset();
        p.r.gain = dbToGain (clip.getGainDb());
        auto fi_ = clip.getFadeIn(), fo = clip.getFadeOut();
        if (fi_.isValid() && fi_.getLength() > 0)
            p.r.fadeIn = { fi_.getLength(), (float) fi_.getCurve() };
        if (fo.isValid() && fo.getLength() > 0)
            p.r.fadeOut = { fo.getLength(), (float) fo.getCurve() };
        p.manualIn = fi_.isValid() && fi_.isManual() && fi_.getLength() > 0;
        p.manualOut = fo.isValid() && fo.isManual() && fo.getLength() > 0;
        if (options.clipProcessor && clip.hasPitch() && ! snap.files[(size_t) fi].missing)
            p.r.processor = options.clipProcessor (clip, song.findAudioFile (clip.getSource()), snap.files[(size_t) fi]);
        if (clip.hasGainLine())
            if (auto line = gain::fromVar (clip.getGainLine()); ! line.empty())
                p.r.gainLine = std::make_shared<const gain::Line> (std::move (line));
        p.clip = clip;
        if (p.r.length > 0)
            placed.push_back (p);
    }
    std::sort (placed.begin(), placed.end(), [] (auto& a, auto& b) { return a.r.start < b.r.start; });
    for (size_t i = 0; i + 1 < placed.size(); ++i)
    {
        auto& a = placed[i];
        auto& b = placed[i + 1];
        const auto overlap = a.r.end() - b.r.start;
        if (overlap <= 0) continue;
        if (! a.manualOut) a.r.fadeOut = { juce::jmin (overlap, a.r.length), 1.0f };
        if (! b.manualIn)  b.r.fadeIn  = { juce::jmin (overlap, b.r.length), 1.0f };
    }
    std::vector<Region> out;
    for (auto& p : placed)
    {
        out.push_back (p.r);
        if (sources != nullptr) sources->push_back (p.clip);
    }
    return out;
}

std::vector<InsertInfo> insertInfos (const std::vector<Insert>& inserts)
{
    std::vector<InsertInfo> out;
    for (auto& in : inserts)
        out.push_back (insertInfo (in));
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.slot < b.slot; });
    return out;
}

/** Spec 17, Vocal tracks: the comp's audio inside each FX range goes through that range's chain.
    Regions crossing a range edge are cut there with their play window, so they sound the same. */
void splitForFxRanges (TrackInfo& info, const Track& track)
{
    for (auto& range : track.getFxRanges())
    {
        if (range.getLength() <= 0 || insertsOf (range.state).empty()) continue;
        ClipFxInfo fx;
        fx.id = range.getId();
        fx.start = range.getStart();
        fx.end = range.getEnd();
        fx.cutTail = range.cutsTail();
        fx.inserts = insertInfos (insertsOf (range.state));
        std::vector<Region> rest;
        for (auto& r : info.regions)
        {
            const auto a = r.soundStart(), b = r.soundEnd();
            if (b <= fx.start || a >= fx.end) { rest.push_back (r); continue; }
            if (a < fx.start) { auto before = r; before.playTo = fx.start; rest.push_back (before); }
            auto inside = r;
            inside.playFrom = juce::jmax (a, fx.start);
            inside.playTo = juce::jmin (b, fx.end);
            fx.regions.push_back (inside);
            if (b > fx.end) { auto after = r; after.playFrom = fx.end; rest.push_back (after); }
        }
        info.regions = std::move (rest);
        if (! fx.regions.empty())
            info.clipFx.push_back (std::move (fx));
    }
}

/** Comp segments -> regions (Spec 8; format 3). Each segment plays whatever clips its take lane
    has in that range, with their own gain and fades, and an equal-power crossfade at every
    boundary between two segments: each side reaches half the fade into the other. A clip whose
    edge sits inside a crossfade reaches into its file's hidden audio there (a punch-in's handle),
    as a take did before takes held clips. */
void compRegions (std::vector<Region>& out, const Track& track, SessionSnapshot& snap, std::map<juce::String, int>& files,
                  const Song& song, const juce::File& folder, juce::int64 xfade, const juce::String& listenTake, const TempoMap& map,
                  const SnapshotOptions& options)
{
    std::map<juce::String, std::vector<Region>> lanes;
    for (auto& t : track.getTakes())
        lanes[t.getId()] = laneRegions (t.getClips(), snap, files, song, folder, map, options);

    // Listen: the whole take lane, as it is, instead of the comp.
    if (listenTake.isNotEmpty())
    {
        if (auto it = lanes.find (listenTake); it != lanes.end())
            out.insert (out.end(), it->second.begin(), it->second.end());
        return;
    }

    const auto comp = track.getComp();
    // The crossfade at the start of segment i (format 2 keeps a length per boundary, X2).
    auto fadeAt = [&] (size_t i) { return comp[i].fade >= 0 ? comp[i].fade : xfade; };
    for (size_t i = 0; i < comp.size(); ++i)
    {
        const auto& seg = comp[i];
        if (seg.take.isEmpty()) continue;
        auto it = lanes.find (seg.take);
        if (it == lanes.end()) continue;

        const bool prevSounds = i > 0 && comp[i - 1].end() == seg.start;
        const bool nextSounds = i + 1 < comp.size() && comp[i + 1].start == seg.end();
        const auto halfIn = prevSounds ? fadeAt (i) / 2 : 0;
        const auto halfOut = nextSounds ? fadeAt (i + 1) / 2 : 0;
        const auto ws = seg.start - halfIn, we = seg.end() + halfOut;          // the window this segment sounds in
        const auto inEnd = seg.start + juce::jmin (halfIn, seg.length / 2);     // where the crossfade in ends
        const auto outStart = seg.end() - juce::jmin (halfOut, seg.length / 2); // where the crossfade out starts

        for (auto r : it->second)
        {
            const auto fileLength = snap.files[(size_t) r.file].length;
            // A clip edge inside a crossfade reaches into the file's hidden audio, up to the window.
            if (halfIn > 0 && r.start > ws && r.start <= seg.start + halfIn)
            {
                const auto ext = juce::jmin (r.start - ws, r.fileOffset);
                r.start -= ext; r.fileOffset -= ext; r.length += ext;
                if (ext > 0) r.fadeIn = {};
            }
            if (halfOut > 0 && r.end() < we && r.end() >= seg.end() - halfOut)
            {
                const auto avail = fileLength > 0 ? fileLength - (r.fileOffset + r.length) : we - r.end();
                const auto ext = juce::jlimit<juce::int64> (0, we - r.end(), avail);
                r.length += ext;
                if (ext > 0) r.fadeOut = {};
            }
            const auto a = juce::jmax (ws, r.start), b = juce::jmin (we, r.end());
            if (b <= a) continue;
            Region piece = r;
            piece.start = a;
            piece.length = b - a;
            piece.fileOffset = r.fileOffset + (a - r.start);
            // Fades: the comp's crossfade where the window cuts the clip, else the clip's own.
            if (halfIn > 0 && a < inEnd)        piece.fadeIn = { inEnd - a, 1.0f };
            else if (a > r.start)               piece.fadeIn = {};
            if (halfOut > 0 && b > outStart)    piece.fadeOut = { b - outStart, 1.0f };
            else if (b < r.end())               piece.fadeOut = {};
            piece.fadeIn.length = juce::jmin (piece.fadeIn.length, piece.length);
            piece.fadeOut.length = juce::jmin (piece.fadeOut.length, piece.length);
            out.push_back (piece);
        }
    }
}

/** Audio clips on a track's own lanes -> regions. */
void clipRegions (std::vector<Region>& out, const Track& track, SessionSnapshot& snap, std::map<juce::String, int>& files,
                  const Song& song, const juce::File& folder, const TempoMap& map, const SnapshotOptions& options)
{
    for (auto& lane : track.getLanes())
    {
        auto r = laneRegions (lane.getClips(), snap, files, song, folder, map, options);
        out.insert (out.end(), r.begin(), r.end());
    }
}

/** Audio tracks (Spec 17): a clip with clip FX plays through its own chain. */
void audioClipRegions (TrackInfo& info, const Track& track, SessionSnapshot& snap, std::map<juce::String, int>& files,
                       const Song& song, const juce::File& folder, const TempoMap& map, const SnapshotOptions& options)
{
    for (auto& lane : track.getLanes())
    {
        std::vector<Clip> sources;
        auto regions = laneRegions (lane.getClips(), snap, files, song, folder, map, options, &sources);
        for (size_t i = 0; i < regions.size(); ++i)
        {
            const auto& clip = sources[i];
            if (! clip.hasClipFx())
            {
                info.regions.push_back (regions[i]);
                continue;
            }
            ClipFxInfo fx;
            fx.id = clip.getId();
            fx.start = regions[i].start;
            fx.end = regions[i].end();
            fx.cutTail = clip.cutsTail();
            fx.inserts = insertInfos (insertsOf (clip.state));
            fx.regions.push_back (regions[i]);
            info.clipFx.push_back (std::move (fx));
        }
    }
}
/** Kit sounds on their own mixer channels (format 9): moves each routed row's notes off its kit
    track onto a voice track of its own (see TrackInfo::voiceOf). Talent Show kits only. */
void addVoices (SessionSnapshot& snap, const std::vector<Track>& tracks)
{
    const size_t songTracks = snap.tracks.size();
    snap.tracks.reserve (songTracks * 2);
    for (size_t ti = 0; ti < songTracks && ti < tracks.size(); ++ti)
    {
        const auto& t = tracks[ti];
        if (snap.tracks[ti].type != TrackType::instrument || ! snap.tracks[ti].instrument.has_value()
            || snap.tracks[ti].instrument->type != InsertType::talentShow)
            continue;
        std::set<std::pair<int, int>> taken; // two rows on one pad: the first one's channel wins
        for (auto& row : t.getRows())
        {
            const int target = snap.indexOf (row.getOutput());
            if (target < 0 || target == (int) ti || ! snap.tracks[(size_t) target].isBus()
                || snap.tracks[(size_t) target].type == TrackType::master)
                continue;
            const auto& kit = snap.tracks[ti];
            int channel = 1, note = -1;
            if (row.getKind() == RowKind::hit)
            {
                note = padNote (row.getTarget());
                if (note < 0) continue;
            }
            else
            {
                if (row.getTarget().isEmpty()) continue;
                channel = chromaticChannel (kit.instrument, row.getTarget());
            }
            if (! taken.insert ({ channel, note }).second) continue;

            TrackInfo v;
            v.id = kit.id + "/" + row.getId();
            v.name = kit.name + " " + row.getName();
            v.type = TrackType::instrument;
            v.output.track = target;
            v.mute = kit.mute;
            v.voiceOf = (int) ti;
            v.voiceRow = row.getId();
            v.voiceChannel = channel;
            v.voiceNote = note;
            // Its own Talent Show with just this pad: a new sample on another pad leaves it alone.
            auto inst = *kit.instrument;
            inst.id = kit.instrument->id + "/" + row.getId();
            auto* pads = new juce::DynamicObject();
            const auto pad = kit.instrument->extra.getProperty ("pads", {}).getProperty (row.getTarget(), {});
            if (! pad.isVoid()) pads->setProperty (row.getTarget(), pad);
            auto extra = kit.instrument->extra.clone();
            if (extra.getDynamicObject() == nullptr) extra = juce::var (new juce::DynamicObject());
            extra.getDynamicObject()->setProperty ("pads", juce::var (pads));
            inst.extra = extra;
            v.instrument = inst;

            auto& kitNotes = snap.tracks[ti].notes;
            auto mine = [&] (const NoteEvent& n) { return n.channel == channel && (note < 0 || n.note == note); };
            for (auto& n : kitNotes)
                if (mine (n)) v.notes.push_back (n);
            kitNotes.erase (std::remove_if (kitNotes.begin(), kitNotes.end(), mine), kitNotes.end());
            snap.tracks.push_back (std::move (v));
        }
    }
}
} // namespace

SessionSnapshot makeSnapshot (const Song& song, const juce::File& folder, const SnapshotOptions& options)
{
    SessionSnapshot snap;
    snap.sampleRate = song.getSampleRate() > 0 ? song.getSampleRate() : 48000;
    snap.tempo = song.getTempoMap();
    snap.bpm = snap.tempo.getBpm();
    snap.beatsPerBar = (int) (snap.tempo.ticksPerBar() / ticksPerQuarter);
    snap.samplesPerBeat = snap.tempo.ticksToSamples (ticksPerQuarter);
    snap.playMode = song.getPlayMode();
    snap.ticksPerSample = snap.bpm * (double) ticksPerQuarter / 60.0 / snap.sampleRate;

    const auto loop = song.state.getChildWithName (NodeType::Loop);
    snap.loopEnabled = (bool) loop[P::enabled];
    snap.loopStart = snap.tempo.ticksToSamples ((juce::int64) loop[P::start]);
    snap.loopEnd = snap.tempo.ticksToSamples ((juce::int64) loop[P::end]);
    if (snap.loopEnd <= snap.loopStart || options.ignoreLoop)
        snap.loopEnabled = false;

    std::map<juce::String, int> files;
    const auto tracks = song.getTracks();
    const auto xfade = (juce::int64) std::llround (options.compCrossfadeMs * 0.001 * snap.sampleRate);

    // First pass: index every track so outputs and sends can point at indices.
    for (auto& t : tracks)
    {
        TrackInfo info;
        info.id = t.getId();
        info.name = t.getName();
        snap.tracks.push_back (info);
    }

    juce::int64 patternLoopTicks = 0;
    std::map<size_t, juce::int64> patternCycles; // track index -> one pattern cycle, samples
    for (size_t ti = 0; ti < tracks.size(); ++ti)
    {
        const auto& t = tracks[ti];
        auto& info = snap.tracks[ti];
        info.type = t.getType();
        info.busKind = t.getBusKind();
        info.mute = t.isMuted();
        info.solo = t.isSoloed();
        info.soloSafe = info.type == TrackType::master || info.busKind == BusKind::mix || info.busKind == BusKind::cue;

        const auto strip = t.getStrip();
        info.fader = dbToGain (strip.getFaderDb());
        info.pan = (float) juce::jlimit (-1.0, 1.0, strip.getPan());

        const auto out = t.getOutput();
        const int target = snap.indexOf (out);
        if (target >= 0 && target != (int) ti)
            info.output.track = target;
        else if (auto [first, count] = parseOutput (out); first >= 0)
        {
            info.output.firstChannel = first;
            info.output.numChannels = count;
        }
        else if (info.type == TrackType::master)
            info.output.firstChannel = 0;

        if (options.masterInserts || info.type != TrackType::master)
            for (auto& in : strip.getInserts())
                info.inserts.push_back (insertInfo (in));
        std::sort (info.inserts.begin(), info.inserts.end(), [] (auto& a, auto& b) { return a.slot < b.slot; });
        if (auto inst = t.getInstrument(); inst.isValid())
            info.instrument = insertInfo (inst);

        for (auto& s : strip.getSends())
        {
            SendInfo si;
            si.id = s.getId();
            si.target = snap.indexOf (s.getTarget());
            si.level = dbToGain (s.getLevelDb());
            si.preFader = s.isPreFader();
            si.sidechainOnly = s.isSidechainOnly();
            if (si.target >= 0 && si.target != (int) ti)
                info.sends.push_back (si);
        }

        // Automation (Spec 18): the timeline plays it in Song mode, unless suspended.
        if (snap.playMode == PlayMode::song && ! song.isAutomationSuspended())
            for (auto& l : t.getAutomation())
            {
                AutoLaneInfo a;
                a.id = l.getId();
                a.mode = l.getMode();
                if (a.mode == autom::Mode::off) continue;
                // A lane being written plays even while it is still empty (its control drives it).
                if (! l.hasData() && a.mode == autom::Mode::read) continue;
                const auto param = l.getParam();
                a.insertId = l.getInsertId();
                if (a.insertId.isNotEmpty())
                {
                    const bool onTrack = std::any_of (info.inserts.begin(), info.inserts.end(), [&] (auto& i) { return i.id == a.insertId; })
                                         || (info.instrument && info.instrument->id == a.insertId);
                    if (! onTrack) continue;
                    a.target = param == autom::ParamId::bypass ? AutoLaneInfo::Target::bypass : AutoLaneInfo::Target::param;
                    a.paramId = param;
                }
                else if (param == autom::ParamId::fader) a.target = AutoLaneInfo::Target::fader;
                else if (param == autom::ParamId::pan) a.target = AutoLaneInfo::Target::pan;
                else if (param == autom::ParamId::mute) a.target = AutoLaneInfo::Target::mute;
                else if (param.startsWith (autom::ParamId::sendPrefix))
                {
                    const auto sendId = param.fromFirstOccurrenceOf (":", false, false);
                    for (size_t i = 0; i < info.sends.size(); ++i)
                        if (info.sends[i].id == sendId) a.send = (int) i;
                    if (a.send < 0) continue;
                    a.target = AutoLaneInfo::Target::send;
                }
                else continue;
                const auto range = a.insertId.isEmpty() || a.target == AutoLaneInfo::Target::bypass
                                       ? autom::stripRange (param) : autom::Range {};
                a.lane = std::make_shared<const autom::Lane> (l.read (range));
                info.automation.push_back (std::move (a));
            }

        info.armed = t.isArmed();
        const auto mon = t.state[P::monitor].toString();
        info.monitor = mon == "on" ? Monitor::on : mon == "off" ? Monitor::off : Monitor::autoMode;
        std::tie (info.inputFirst, info.inputChannels) = parseInput (t.state[P::input].toString());

        // Content
        if (info.type == TrackType::vocal)
        {
            auto listen = options.listenTakes.find (t.getId());
            compRegions (info.regions, t, snap, files, song, folder, xfade,
                         listen != options.listenTakes.end() ? listen->second : juce::String(), snap.tempo, options);
        }
        if (info.type == TrackType::vocal)
            clipRegions (info.regions, t, snap, files, song, folder, snap.tempo, options);
        if (info.type == TrackType::audio)
            audioClipRegions (info, t, snap, files, song, folder, snap.tempo, options);
        std::sort (info.regions.begin(), info.regions.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        if (info.type == TrackType::vocal && options.listenTakes.count (t.getId()) == 0)
            splitForFxRanges (info, t);
        std::sort (info.clipFx.begin(), info.clipFx.end(), [] (auto& a, auto& b) { return a.start < b.start; });

        if (info.type == TrackType::instrument)
        {
            if (snap.playMode == PlayMode::pattern)
            {
                juce::String current;
                if (auto it = options.currentPatterns.find (info.id); it != options.currentPatterns.end())
                    current = it->second;
                Pattern pattern;
                for (auto& p : song.getPatterns())
                    if (p.getTrackId() == info.id && (current.isEmpty() || p.getId() == current))
                    {
                        pattern = p;
                        break;
                    }
                if (pattern.isValid())
                {
                    // One cycle from 0; repeated to the pattern loop once its length is known.
                    const auto len = pattern.getLengthTicks();
                    patternLoopTicks = juce::jmax (patternLoopTicks, len);
                    placePattern (info.notes, patternNotes (pattern, t, info.instrument), len, 0, len, 0, snap.tempo);
                    patternCycles[ti] = snap.tempo.ticksToSamples (len);
                }
            }
            else
            {
                std::map<juce::String, std::vector<TickNote>> cache;
                for (auto& lane : t.getLanes())
                    for (auto& clip : lane.getClips())
                    {
                        if (clip.getKind() != ClipKind::pattern || clip.isMuted()) continue;
                        auto pattern = song.findPattern (clip.getSource());
                        if (! pattern.isValid()) continue;
                        auto& notes = cache[pattern.getId()];
                        if (notes.empty())
                            notes = patternNotes (pattern, t, info.instrument);
                        const auto startTick = clip.getLock() == LockMode::beat ? clip.getStart()
                                                                                : snap.tempo.samplesToTicks (clip.getStart());
                        placePattern (info.notes, notes, pattern.getLengthTicks(), startTick, clip.getLength(),
                                      clip.getOffset(), snap.tempo);
                    }
                finishNotes (info.notes);
            }
        }

        // Pan law (Spec 10): constant power for mono tracks, balance for stereo.
        bool mono = info.inputFirst >= 0 && info.inputChannels == 1;
        if (! info.regions.empty() || ! info.clipFx.empty())
        {
            mono = true;
            for (auto& r : info.regions)
                mono = mono && snap.files[(size_t) r.file].channels == 1;
            for (auto& fx : info.clipFx)
                for (auto& r : fx.regions)
                    mono = mono && snap.files[(size_t) r.file].channels == 1;
        }
        info.monoPanLaw = ! info.isBus() && info.type != TrackType::instrument && mono;

        for (auto& r : info.regions)
            snap.contentEnd = juce::jmax (snap.contentEnd, r.end());
        for (auto& fx : info.clipFx)
            snap.contentEnd = juce::jmax (snap.contentEnd, fx.end);
        for (auto& n : info.notes)
            snap.contentEnd = juce::jmax (snap.contentEnd, n.time + n.length);
    }

    if (snap.playMode == PlayMode::pattern)
    {
        // Pattern mode loops the longest current pattern; shorter ones repeat inside it (Spec 6).
        snap.patternLoopLength = snap.tempo.ticksToSamples (juce::jmax<juce::int64> (patternLoopTicks, snap.tempo.ticksPerBar()));
        for (auto& [ti, cycle] : patternCycles)
        {
            auto& info = snap.tracks[ti];
            if (cycle <= 0) continue;
            const auto one = info.notes;
            for (juce::int64 k = 1; k * cycle < snap.patternLoopLength; ++k)
                for (auto n : one)
                {
                    n.time += k * cycle;
                    if (n.time < snap.patternLoopLength)
                        info.notes.push_back (n);
                }
            finishNotes (info.notes);
            for (auto& n : info.notes) // a note never rings past the loop point
                n.length = juce::jmax<juce::int64> (1, juce::jmin (n.length, snap.patternLoopLength - n.time));
        }
        for (auto& info : snap.tracks) // Pattern mode plays patterns only, never the timeline's audio
        {
            info.regions.clear();
            info.clipFx.clear();
        }
        snap.contentEnd = snap.patternLoopLength;
        snap.loopEnabled = true;
        snap.loopStart = 0;
        snap.loopEnd = snap.patternLoopLength;
    }
    addVoices (snap, tracks);
    return snap;
}
} // namespace campus::engine
