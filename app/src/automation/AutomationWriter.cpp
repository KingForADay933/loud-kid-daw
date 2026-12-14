// LKA Campus: writing automation by moving controls (Spec 18). AGPLv3.
#include "AutomationWriter.h"
#include <cmath>

namespace campus
{
using autom::Mode;

AutomationWriter::AutomationWriter (SongDocument& d, Transport& t) : doc (&d), transport (t) {}

void AutomationWriter::setDocument (SongDocument& d)
{
    transport.releaseAutomationOverrides();
    live.clear();
    currentMove.clear();
    lastMove.clear();   // Spec 18: forgotten when the song closes
    lastTouched = {};
    doc = &d;
    wasPlaying = false;
}

double AutomationWriter::nowTick() const
{
    const auto map = doc->getSong().getTempoMap();
    return (double) transport.getPositionSamples() * map.getBpm() * (double) ticksPerQuarter / 60.0 / map.getSampleRate();
}

autom::Range AutomationWriter::range (const ParamRef& r) const
{
    if (r.insertId.isEmpty() || r.param == autom::ParamId::bypass) return autom::stripRange (r.param);
    return rangeOf ? rangeOf (r) : autom::Range {};
}

AutoLane AutomationWriter::laneFor (const ParamRef& r) const
{
    return doc->getSong().findTrack (r.trackId).findAutoLane (r.param, r.insertId);
}

bool AutomationWriter::lanePlays (const AutoLane& lane) const
{
    if (! lane.isValid() || doc->getSong().isAutomationSuspended() || doc->getSong().getPlayMode() != PlayMode::song) return false;
    const auto m = lane.getMode();
    return m != Mode::off && (lane.hasData() || m != Mode::read);
}

bool AutomationWriter::isAutomated (const ParamRef& r) const { return lanePlays (laneFor (r)); }
bool AutomationWriter::hasLaneData (const ParamRef& r) const { auto l = laneFor (r); return l.isValid() && l.hasData(); }
bool AutomationWriter::hasLastMove (const ParamRef& r) const { auto it = lastMove.find (r.key()); return it != lastMove.end() && ! it->second.empty(); }

double AutomationWriter::ownValue (const ParamRef& r) const
{
    auto song = doc->getSong();
    auto track = song.findTrack (r.trackId);
    auto finite = [] (double db) { return std::isfinite (db) ? db : autom::silenceDb; };
    if (r.param == autom::ParamId::fader) return finite (track.getStrip().getFaderDb());
    if (r.param == autom::ParamId::pan) return track.getStrip().getPan();
    if (r.param == autom::ParamId::mute) return track.isMuted() ? 1.0 : 0.0;
    if (r.param.startsWith (autom::ParamId::sendPrefix))
        for (auto& s : track.getStrip().getSends())
            if (s.getId() == r.param.fromFirstOccurrenceOf (":", false, false)) return finite (s.getLevelDb());
    auto ins = Insert (song.findById (r.insertId));
    if (r.param == autom::ParamId::bypass) return ins.isBypassed() ? 1.0 : 0.0;
    if (ins.getParams().hasProperty (r.param)) return ins.getParams()[juce::Identifier (r.param)];
    return range (r).def;
}

juce::String AutomationWriter::nameOf (const ParamRef& r) const
{
    if (r.param == autom::ParamId::fader) return "Fader";
    if (r.param == autom::ParamId::pan) return "Pan";
    if (r.param == autom::ParamId::mute) return "Mute";
    if (r.param.startsWith (autom::ParamId::sendPrefix)) return "Send";
    if (r.param == autom::ParamId::bypass) return "Bypass";
    return r.param;
}

void AutomationWriter::record (Live& l, double tick, double value)
{
    if (l.recording && ! l.passes.empty() && ! l.passes.back().values.empty() && tick < l.passes.back().values.back().first - 0.5)
        l.recording = false;   // the loop wrapped: a new segment
    if (! l.recording)
    {
        l.passes.push_back ({ tick, tick, {} });
        l.recording = true;
    }
    auto& p = l.passes.back();
    if (! p.values.empty() && std::abs (p.values.back().first - tick) < 0.5) p.values.back().second = value;
    else p.values.push_back ({ tick, value });
    p.to = juce::jmax (p.to, tick);
}

void AutomationWriter::closeSegment (Live& l) { l.recording = false; }

bool AutomationWriter::grab (const ParamRef& r, double value)
{
    if (! r.isValid()) return false;
    lastTouched = r;
    const bool playing = transport.isPlaying();
    const double t = playing ? nowTick() : 0.0;
    auto& mv = currentMove[r.key()];
    mv.clear();
    const auto lane = laneFor (r);
    if (! lanePlays (lane))
    {
        if (playing) mv.push_back ({ t, value });
        return false;
    }
    auto& l = live[r.key()];
    l.ref = r;
    l.laneId = lane.getId();
    l.mode = lane.getMode();
    l.value = value;
    l.held = true;
    transport.setAutomationOverride (l.laneId, true, (float) value, 0);
    if (playing && l.mode != Mode::read)
    {
        record (l, t, value);
        if (l.mode == Mode::latch || l.mode == Mode::write) l.latched = true;
        message = "Writing " + nameOf (r) + " (" + autom::modeName (l.mode) + ")";
    }
    else if (playing)
        mv.push_back ({ t, value });   // Read: nothing written, but Keep last move can
    return true;
}

bool AutomationWriter::move (const ParamRef& r, double value)
{
    const bool playing = transport.isPlaying();
    const double t = playing ? nowTick() : 0.0;
    auto it = live.find (r.key());
    const bool writing = it != live.end() && playing && it->second.mode != Mode::read;
    if (playing && ! writing)
        currentMove[r.key()].push_back ({ t, value });
    if (it == live.end() || ! (it->second.held || it->second.latched)) return false;
    auto& l = it->second;
    l.value = value;
    transport.setAutomationOverride (l.laneId, true, (float) value, 0);
    if (writing) record (l, t, value);
    return true;
}

void AutomationWriter::release (const ParamRef& r)
{
    const bool playing = transport.isPlaying();
    if (auto mv = currentMove.find (r.key()); mv != currentMove.end())
    {
        if (playing && ! mv->second.empty()) lastMove[r.key()] = mv->second;
        currentMove.erase (mv);
    }
    auto it = live.find (r.key());
    if (it == live.end()) return;
    auto& l = it->second;
    l.held = false;
    const auto map = doc->getSong().getTempoMap();
    if (playing && l.mode == Mode::touch)
    {
        // Glide back to the lane over 250 ms (Spec 18), and write that glide.
        const auto rg = range (r);
        const double t = nowTick();
        const double glideTicks = rg.isToggle() ? 1.0 : touchGlideMs * 0.001 * map.getBpm() * (double) ticksPerQuarter / 60.0;
        record (l, t, l.value);
        const double back = autom::valueAt (laneFor (r).read (rg), t + glideTicks);
        if (! std::isnan (back)) record (l, t + glideTicks, back);
        closeSegment (l);
        transport.setAutomationOverride (l.laneId, false, (float) l.value,
                                         rg.isToggle() ? 0 : (int) std::llround (touchGlideMs * 0.001 * map.getSampleRate()));
        return;
    }
    if (playing && l.latched) return;   // Latch, Write: keeps its value until stop
    transport.setAutomationOverride (l.laneId, false, (float) l.value, 0);
    if (l.passes.empty()) live.erase (it);
}

bool AutomationWriter::set (const ParamRef& r, double value)
{
    if (! grab (r, value)) return false;
    release (r);
    return true;
}

double AutomationWriter::displayValue (const ParamRef& r, double own) const
{
    if (auto it = live.find (r.key()); it != live.end() && (it->second.held || it->second.latched))
        return it->second.value;
    const auto lane = laneFor (r);
    if (lanePlays (lane) && lane.hasData())
    {
        const double v = autom::valueAt (lane.read (range (r)), nowTick());
        if (! std::isnan (v)) return v;
    }
    return own;
}

void AutomationWriter::startWriteLanes()
{
    // Write mode writes the whole time the transport runs, touched or not (Spec 18).
    const double t = nowTick();
    for (auto& track : doc->getSong().getTracks())
        for (auto& lane : track.getAutomation())
        {
            if (lane.getMode() != Mode::write || ! lanePlays (lane)) continue;
            ParamRef r { track.getId(), lane.getParam(), lane.getInsertId() };
            auto& l = live[r.key()];
            l.ref = r;
            l.laneId = lane.getId();
            l.mode = Mode::write;
            if (! l.held)
            {
                const double v = autom::valueAt (lane.read (range (r)), t);
                l.value = std::isnan (v) ? ownValue (r) : v;
            }
            l.latched = true;
            transport.setAutomationOverride (l.laneId, true, (float) l.value, 0);
            record (l, t, l.value);
        }
}

void AutomationWriter::commit()
{
    int written = 0;
    for (auto& [key, l] : live)
    {
        if (l.passes.empty()) continue;
        AutoLane lane (doc->getSong().findById (l.laneId));
        if (! lane.isValid()) continue;
        const auto rg = range (l.ref);
        auto pts = lane.getPoints();
        for (auto& p : l.passes)
            if (! p.values.empty())
                autom::writePass (pts, p.from, p.to, p.values, rg);
        // One undo step per lane (Spec 18): the points, and Write dropping to Latch.
        doc->beginGesture ("Write " + nameOf (l.ref) + " automation");
        SongEditor ed (*doc);
        ed.setAutoPoints (l.laneId, pts, "Write automation");
        if (l.mode == Mode::write) ed.setAutoMode (l.laneId, Mode::latch);
        doc->endGesture();
        ++written;
    }
    transport.releaseAutomationOverrides();
    live.clear();
    if (written > 0) message = written == 1 ? "Automation written (Ctrl+Z undoes it)." : juce::String (written) + " automation lanes written (Ctrl+Z undoes each).";
}

void AutomationWriter::tick()
{
    const bool playing = transport.isPlaying();
    if (playing && ! wasPlaying)
    {
        lastTick = nowTick();
        startWriteLanes();
    }
    if (! playing && wasPlaying)
        commit();
    if (playing)
    {
        const double t = nowTick();
        for (auto& [key, l] : live)
            if (l.mode != Mode::read && (l.held || l.latched))
                record (l, t, l.value);
        lastTick = t;
    }
    wasPlaying = playing;
}

bool AutomationWriter::keepLastMove (const ParamRef& r)
{
    auto it = lastMove.find (r.key());
    if (it == lastMove.end() || it->second.empty() || doc->isReadOnly()) return false;
    const auto moves = it->second;
    const auto rg = range (r);
    doc->beginGesture ("Keep last move");
    SongEditor ed (*doc);
    auto lane = laneFor (r);
    const auto laneId = lane.isValid() ? lane.getId() : ed.addAutoLane (r.trackId, r.param, r.insertId);
    bool ok = laneId.isNotEmpty();
    if (ok)
    {
        auto pts = AutoLane (doc->getSong().findById (laneId)).getPoints();
        autom::writePass (pts, moves.front().first, moves.back().first, moves, rg);
        ed.setAutoPoints (laneId, pts, "Keep last move");
    }
    doc->endGesture();
    if (ok) lastMove.erase (it);
    return ok;
}
} // namespace campus
