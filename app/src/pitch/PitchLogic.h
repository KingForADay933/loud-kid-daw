// LKA Campus: inline VPitch edits, without any drawing or audio (Spec 14). AGPLv3.
//
// A clip's pitch edits live on the clip (session format 4, Clip::getPitch()), in samples of the
// clip's audio file, so they follow the recording into and out of the comp and wherever the clip
// is moved or copied. Only edited notes are saved; the rest come from the analysis (Cache/pitch),
// so a re-analysis never loses an edit: an edit owns its stretch of the file, whatever notes the
// analysis finds there.
//
// Pitch is moved per note by
//     shift = (target - nearest) + correct * (nearest - centre) - drift * (slow - centre)
// in semitones, where centre is the note's sung (median) pitch, nearest is the semitone nearest
// to it, target is the note it was moved to (= nearest until moved) and slow is the sung pitch
// smoothed over about 120 ms (wandering, without the vibrato). So Correct 100 % puts the centre
// exactly on the target, 0 % keeps it as sung; Drift 100 % flattens slow wandering and keeps
// vibrato. Shifts glide between notes over the Transition time.
#pragma once
#include "Editor.h"
#include "PatternLogic.h"
#include <offline_analysis.h>

namespace campus::pitch
{
/** Spec 14 defaults (open questions 4 and 6). */
inline constexpr double tuneSelectedCorrect = 0.8;
inline constexpr double tuneSelectedDrift = 0.0;
/** "As recorded": the shift change between notes glides over this long (guess). */
inline constexpr double defaultTransitionMs = 30.0;
inline constexpr double maxTransitionMs = 120.0;
inline constexpr double maxFormant = 6.0;

enum class VoiceRange { low, mid, high };
juce::String toString (VoiceRange);
VoiceRange voiceRangeFrom (const juce::String&);
/** VPitch's detector settings for a voice range (the plug-in's own Low / Mid / High). */
tuner::YinConfig yinFor (VoiceRange);

/** One edited note as saved. */
struct NoteEdit
{
    juce::int64 start = 0, length = 0;    // samples of the clip's file
    double target = -1.0;                 // MIDI note, fractional = cents; < 0 = the nearest note
    double correct = 0.0, drift = 0.0;    // 0 to 1
    double formant = 0.0;                 // semitones, -6 to 6
    double transitionMs = -1.0;           // < 0 = as recorded
    bool split = false;                   // the user cut here (kept as a cut point)

    juce::int64 end() const { return start + length; }
    bool operator== (const NoteEdit&) const = default;
};

/** A clip's pitch object (Spec 14 "What is saved"). */
struct PitchEdits
{
    VoiceRange range = VoiceRange::mid;
    std::vector<NoteEdit> notes;          // sorted by start, never overlapping

    static PitchEdits fromVar (const juce::var&);
    /** Void when nothing is edited and the range is the default (the clip then has no pitch key). */
    juce::var toVar() const;
    bool operator== (const PitchEdits&) const = default;
};

/** One note as the editor shows it: found by the analysis, or an edit. */
struct Note
{
    juce::int64 start = 0, length = 0;
    float sung = 0.0f;                    // median sung pitch, MIDI
    bool edited = false;
    NoteEdit edit;                        // the saved edit, or the defaults (start/length = this note)

    juce::int64 end() const { return start + length; }
    int nearest() const { return (int) std::lround (sung); }
    double target() const { return edit.target >= 0.0 ? edit.target : (double) nearest(); }
    /** Where the note's centre ends up, MIDI. */
    double tunedCentre() const { return target() + (1.0 - edit.correct) * ((double) sung - nearest()); }
    /** How far the centre is moved, semitones. */
    double centreShift() const { return tunedCentre() - sung; }
};

/** The notes of a clip: the analysis's notes with the edits laid over them. */
std::vector<Note> notesFor (const tuner::PitchAnalysis&, const std::vector<tuner::DetectedNote>&, const PitchEdits&);

/** The shift to play, per analysis frame. */
struct Plan
{
    juce::int64 frameStart = 0;
    int hop = 48;
    std::vector<float> cents;     // pitch shift per frame
    std::vector<float> formant;   // formant shift per frame, semitones
    bool any = false;             // false = play the file untouched

    float centsAt (double sample) const;
    float ratioAt (double sample) const { return (float) std::exp2 (centsAt (sample) / 1200.0); }
    float formantAt (double sample) const;
};

Plan buildPlan (const tuner::PitchAnalysis&, const std::vector<Note>&);

// ---- Edits (each returns the clip's new edits; the caller saves them as one command) --------

/** The edits with these notes changed by fn (notes that had no edit get one). */
PitchEdits change (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices,
                   const std::function<void (NoteEdit&, const Note&)>& fn);
/** Moves notes by semitones (keepInKey: by scale steps, landing on in-key notes). */
PitchEdits moveBySteps (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices, int steps,
                        bool keepInKey, patterns::SongKey);
/** Moves notes to wherever a drag of dSemis (fractional) from the grabbed note puts them. Without
    `free`, targets land on whole notes (in key when keepInKey). */
PitchEdits dragTo (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices, double dSemis,
                   bool keepInKey, bool free, patterns::SongKey);
PitchEdits moveCents (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices, double cents);
/** Tune selected (Spec 14): these amounts on the notes, or on every note when none is given. */
PitchEdits tune (const PitchEdits&, const std::vector<Note>&, std::vector<int> indices, double correct, double drift);
/** Back to as sung: removes the edits of these notes, or every edit when none is given. */
PitchEdits reset (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices);
/** Cuts a note at a file sample; both parts keep its settings. Refused (unchanged) too close to an edge. */
PitchEdits split (const PitchEdits&, const std::vector<Note>&, int index, juce::int64 at);
/** Joins two touching (or nearly touching) notes into one, with the first one's settings. */
PitchEdits join (const PitchEdits&, const std::vector<Note>&, int first, int second);

enum class Param { correct, drift, formant, transition };
PitchEdits setParam (const PitchEdits&, const std::vector<Note>&, const std::vector<int>& indices, Param, double value);

/** "G4", "-23 c" style readouts. */
juce::String noteName (double midi);
juce::String centsText (double cents);
} // namespace campus::pitch
