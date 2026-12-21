// LKA Campus session model: the saved shape of every object (Spec 2, with Specs 1, 6, 8, 9, 10). AGPLv3.
//
// Changing anything here changes the file format: bump currentFormatVersion, add a migration
// step (Migration.cpp) and a fixture file for the old version (model/tests/fixtures).
#include "Schema.h"
#include <map>

namespace campus
{
bool P::isRuntimeOnly (const juce::Identifier& p)
{
    return p == missing || p == vst3State;
}

namespace
{
using K = FieldKind;
namespace N = NodeType;

std::map<juce::String, std::vector<Field>> buildTable()
{
    std::map<juce::String, std::vector<Field>> t;

    t[N::Song.toString()] = {
        { P::id, K::string },
        { P::name, K::string },
        { P::sampleRate, K::integer },
        { P::tempo, K::list, N::TempoPoint },
        { P::timeSignature, K::list, N::TimeSig },
        { P::key, K::child, N::Key },
        { P::loop, K::child, N::Loop },
        { P::punch, K::child, N::Punch },
        { P::markers, K::list, N::Marker },
        { P::patternLink, K::boolean },
        { P::playMode, K::string },
        { P::passCount, K::integer },
        // format 7 (Spec 19): one entry per pass that made takes; a take's colour comes from here
        // unless the take was recoloured on its own (Alt).
        { P::passes, K::list, N::Pass },
        { P::audioPool, K::list, N::AudioFile },
        { P::patterns, K::list, N::Pattern },
        { P::tracks, K::list, N::Track },
        // format 6 (Spec 18), each only when not the default: "Automation follows edits" off,
        // and the transport bar's Automation switch off (suspended).
        { P::automationFollowsEdits, K::boolean },
        { P::automationSuspended, K::boolean },
        { P::exportSettings, K::object },
    };
    t[N::TempoPoint.toString()] = { { P::bar, K::integer }, { P::bpm, K::number } };
    t[N::TimeSig.toString()] = { { P::bar, K::integer }, { P::numerator, K::integer }, { P::denominator, K::integer } };
    t[N::Key.toString()] = { { P::root, K::string }, { P::scale, K::string } };
    t[N::Loop.toString()] = { { P::enabled, K::boolean }, { P::start, K::integer }, { P::end, K::integer } };
    t[N::Punch.toString()] = t[N::Loop.toString()]; // format 2: punch markers (Spec 8), ticks
    t[N::Marker.toString()] = { { P::id, K::string }, { P::number, K::integer }, { P::name, K::string }, { P::tick, K::integer } };

    t[N::Pass.toString()] = { { P::id, K::string }, { P::number, K::integer }, { P::color, K::string } };

    t[N::AudioFile.toString()] = {
        { P::id, K::string }, { P::file, K::string }, { P::hash, K::string },
        { P::sampleRate, K::integer }, { P::channels, K::integer }, { P::length, K::integer },
    };

    t[N::Pattern.toString()] = {
        { P::id, K::string }, { P::name, K::string }, { P::track, K::string }, { P::color, K::string },
        { P::lengthTicks, K::integer }, { P::stepTicks, K::integer }, { P::swing, K::number },
        { P::notes, K::list, N::Note },
    };
    t[N::Note.toString()] = {
        { P::row, K::string }, { P::tick, K::integer }, { P::lengthTicks, K::integer },
        { P::velocity, K::integer }, { P::note, K::integer }, { P::slide, K::boolean },
        { P::rollTicks, K::integer }, { P::rollVelocity, K::integer }, { P::rollPitch, K::integer },
        { P::muted, K::boolean },
    };

    t[N::Track.toString()] = {
        { P::id, K::string }, { P::type, K::string }, { P::name, K::string }, { P::color, K::string },
        { P::group, K::string }, { P::busKind, K::string }, { P::sendsPreFader, K::boolean },
        { P::input, K::string }, { P::output, K::string },
        { P::armed, K::boolean }, { P::monitor, K::string }, { P::mute, K::boolean }, { P::solo, K::boolean },
        { P::instrument, K::child, N::Instrument },
        { P::rows, K::list, N::Row },
        { P::lanes, K::list, N::Lane },
        { P::takes, K::list, N::Take },
        { P::comp, K::list, N::CompSegment },
        { P::clipFx, K::list, N::FxRange }, // format 5 (Spec 17): Vocal tracks, FX on comp ranges
        { P::automation, K::list, N::AutoLane }, // format 6 (Spec 18)
        { P::strip, K::child, N::Strip },
        // Spec 21: optional, on a track made by Render in place. Older format-7 readers keep it
        // as an unknown key, so it needs no new format version.
        { P::renderedFrom, K::object },
    };
    // An automation lane (Spec 18): which parameter (a strip control, or an insert's parameter
    // with the insert's id), its write mode, its points [tick, value(, curve(, shape))] and its
    // automation clips.
    t[N::AutoLane.toString()] = {
        { P::id, K::string }, { P::param, K::string }, { P::insert, K::string }, { P::mode, K::string },
        { P::points, K::points }, { P::clips, K::list, N::AutoClip },
    };
    // An automation clip: ticks; its shape's points start at 0. Linked copies share `link`.
    t[N::AutoClip.toString()] = {
        { P::id, K::string }, { P::start, K::integer }, { P::length, K::integer }, { P::link, K::string },
        { P::points, K::points }, { P::lfo, K::object },
    };
    // A stretch of a Vocal track's comp lane with its own clip FX (Spec 17: effects follow the
    // timeline, so swiping another take in keeps them). Samples.
    t[N::FxRange.toString()] = {
        { P::id, K::string }, { P::start, K::integer }, { P::length, K::integer }, { P::cutTail, K::boolean },
        { P::inserts, K::list, N::Insert },
    };
    t[N::Row.toString()] = {
        { P::id, K::string }, { P::name, K::string }, { P::kind, K::string }, { P::target, K::string },
        { P::root, K::integer }, { P::color, K::string }, { P::mute, K::boolean }, { P::solo, K::boolean },
        { P::output, K::string }, // format 9: the row's own mixer channel (a bus id); only when set
    };
    t[N::Lane.toString()] = { { P::id, K::string }, { P::clips, K::list, N::Clip } };
    t[N::Clip.toString()] = {
        { P::id, K::string }, { P::kind, K::string }, { P::lock, K::string },
        { P::start, K::integer }, { P::length, K::integer }, { P::source, K::string }, { P::offset, K::integer },
        { P::name, K::string }, { P::color, K::string }, { P::gain, K::level }, { P::muted, K::boolean },
        { P::fadeIn, K::child, N::FadeIn }, { P::fadeOut, K::child, N::FadeOut },
        { P::pitch, K::object }, // format 4 (Spec 14): inline tuning edits, only when the clip has some
        // format 5 (Spec 17), each only when the clip has one: the gain line as [file sample, dB]
        // or [file sample, dB, curve] points, and up to 4 clip FX inserts with their tail switch.
        { P::gainLine, K::points },
        { P::clipFx, K::list, N::Insert },
        { P::cutTail, K::boolean },
    };
    const std::vector<Field> fade { { P::length, K::integer }, { P::curve, K::number },
                                    { P::crossover, K::number }, { P::manual, K::boolean } };
    t[N::FadeIn.toString()] = fade;
    t[N::FadeOut.toString()] = fade;

    // Format 3: a take is a take lane holding ordinary audio clips (format 2 kept one file range
    // on the take itself: audio, start, offset, length; migration 2 -> 3 turns it into one clip).
    t[N::Take.toString()] = {
        { P::id, K::string }, { P::name, K::string }, { P::pass, K::string },
        { P::rating, K::integer }, { P::color, K::string }, { P::created, K::string },
        { P::clips, K::list, N::Clip },
    };
    t[N::CompSegment.toString()] = { { P::start, K::integer }, { P::length, K::integer }, { P::take, K::string },
                                                   { P::fade, K::integer } }; // fade: format 2

    t[N::Strip.toString()] = {
        { P::fader, K::level }, { P::pan, K::pan },
        { P::inserts, K::list, N::Insert }, { P::sends, K::list, N::Send },
    };
    const std::vector<Field> insert {
        { P::id, K::string }, { P::slot, K::integer }, { P::type, K::string },
        { P::bypass, K::boolean }, { P::enabled, K::boolean },
        { P::classId, K::string }, { P::vendor, K::string }, { P::name, K::string }, { P::version, K::string },
        { P::stateFile, K::string },
        { P::stateVersion, K::integer }, { P::params, K::object }, { P::extra, K::object },
    };
    t[N::Insert.toString()] = insert;
    t[N::Instrument.toString()] = insert;
    t[N::Send.toString()] = {
        { P::id, K::string }, { P::target, K::string }, { P::level, K::level },
        { P::preFader, K::boolean }, { P::sidechainOnly, K::boolean },
    };
    return t;
}
} // namespace

const std::vector<Field>* fieldsFor (const juce::Identifier& nodeType)
{
    static const auto table = buildTable();
    auto it = table.find (nodeType.toString());
    return it == table.end() ? nullptr : &it->second;
}
} // namespace campus
