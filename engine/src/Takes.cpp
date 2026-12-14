// LKA Campus engine: pass -> takes. AGPLv3.
#include "Takes.h"

namespace campus::engine
{
std::vector<TakeRange> computeTakeRanges (const PassResult& pass)
{
    // Pieces of the file that run straight along the timeline, broken at every jump (loop wrap
    // or locate).
    struct Piece { juce::int64 frame, timeline; };
    std::vector<Piece> pieces { { 0, pass.startTimeline } };
    for (auto& m : pass.marks)
        if (m.kind == PassMark::Kind::jump)
            pieces.push_back ({ m.frame, m.timeline });

    // Punched spans, in file frames.
    std::vector<std::pair<juce::int64, juce::int64>> spans;
    juce::int64 in = -1;
    for (auto& m : pass.marks)
    {
        if (m.kind == PassMark::Kind::punchIn && in < 0) in = m.frame;
        else if (m.kind == PassMark::Kind::punchOut && in >= 0) { spans.push_back ({ in, m.frame }); in = -1; }
    }
    if (in >= 0) spans.push_back ({ in, pass.frames });

    std::vector<TakeRange> full, partial;
    for (auto [a, b] : spans)
    {
        for (size_t p = 0; p < pieces.size(); ++p)
        {
            const auto pieceStart = pieces[p].frame;
            const auto pieceEnd = p + 1 < pieces.size() ? pieces[p + 1].frame : pass.frames;
            const auto from = juce::jmax (a, pieceStart), to = juce::jmin (b, pieceEnd);
            if (to <= from) continue;

            TakeRange r;
            r.start = pieces[p].timeline + (from - pieceStart);
            r.offset = from + pass.shift;
            r.length = juce::jmin (to - from, pass.frames - r.offset); // the shift eats the last few frames
            if (r.length <= 0) continue;

            // A loop cycle that ran to its wrap is full; one cut off by stop is not (Spec 4).
            const bool endedAtWrap = p + 1 < pieces.size() && to == pieceEnd;
            if (pass.loopRecord && ! endedAtWrap && ! full.empty())
                partial.push_back (r);
            else
                full.push_back (r);
        }
    }
    partial.insert (partial.end(), full.begin(), full.end());
    return partial;
}

CommitResult commitPass (SongDocument& doc, const SongFolder& folder, const PassResult& pass, const juce::String& undoName)
{
    CommitResult result;
    if (pass.deleted)
        return result;
    if (pass.gapCount > 0)
        result.problems.add ("The take has " + juce::String (pass.gapCount) + " gap(s): the disk could not keep up ("
                             + juce::String (pass.gapFrames) + " samples of silence).");
    if (pass.writeFailed)
        result.problems.add ("Recording stopped early: the disk is full or could not be written. Everything up to that point is kept.");

    const auto ranges = computeTakeRanges (pass);
    SongEditor editor (doc);
    ScopedCommand cmd (doc, undoName.isNotEmpty() ? undoName : pass.discarded ? juce::String ("Discard pass") : juce::String ("Record"));
    for (size_t i = 0; i < pass.tracks.size(); ++i)
    {
        const auto& t = pass.tracks[i];
        RecordedFile file;
        file.file = folder.relativePathOf (t.file);
        file.hash = i < (size_t) pass.hashes.size() ? pass.hashes[(int) i] : juce::String();
        file.channels = t.numChannels;
        file.length = pass.frames;
        if (pass.discarded)
            result.audioIds.add (editor.addAudioFile (file));
        else if (! ranges.empty())
            result.takesByTrack[t.trackId] = editor.recordPass (t.trackId, file, ranges, pass.passId);
    }
    return result;
}
} // namespace campus::engine
