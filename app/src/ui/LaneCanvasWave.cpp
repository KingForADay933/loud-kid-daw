// LKA Campus arrangement lanes: audio waveforms. AGPLv3.
//
// Every audio clip and comp segment is drawn here, from the peaks WaveformCache builds:
//   - one column per real screen pixel (two per point on a 200% display), so the shape stays
//     sharp on high-resolution screens;
//   - the peaks (lowest to highest sample) in a light shade, and the loudness (RMS) inside
//     them in a solid shade, so a vocal's words and an 808's body read at a glance;
//   - left and right drawn apart when a stereo clip is tall enough (stereoSplitHeight);
//   - with the clip's gain and gain line applied, so a levelled vocal looks level (Spec 17);
//   - stretched or squashed by the track's waveform height (WaveZoom.h), cut off at the clip's
//     edges when it is taller than the clip.
#include "LaneCanvas.h"
#include <cmath>

namespace campus
{
namespace
{
/** A clip body this tall or taller shows a stereo file as two waveforms, left over right. */
constexpr float stereoSplitHeight = 80.0f;

struct Col
{
    float x, top, bottom, rmsTop, rmsBottom;
};

void addBand (juce::Path& p, const std::vector<Col>& cols, float step, bool rms)
{
    if (cols.empty()) return;
    const auto top = [rms] (const Col& c) { return rms ? c.rmsTop : c.top; };
    const auto bottom = [rms] (const Col& c) { return rms ? c.rmsBottom : c.bottom; };
    p.startNewSubPath (cols.front().x, top (cols.front()));
    for (auto& c : cols) p.lineTo (c.x + step * 0.5f, top (c));
    p.lineTo (cols.back().x + step, top (cols.back()));
    p.lineTo (cols.back().x + step, bottom (cols.back()));
    for (auto it = cols.rbegin(); it != cols.rend(); ++it) p.lineTo (it->x + step * 0.5f, bottom (*it));
    p.lineTo (cols.front().x, bottom (cols.front()));
    p.closeSubPath();
}
} // namespace

double LaneCanvas::samplesAtTick (const TempoMap& map, double tick)
{
    const auto t0 = (juce::int64) std::floor (tick);
    const auto s0 = (double) map.ticksToSamples (t0);
    const auto s1 = (double) map.ticksToSamples (t0 + 1);
    return s0 + (s1 - s0) * (tick - (double) t0);
}

void LaneCanvas::paintWave (juce::Graphics& g, const wave::Peaks& peaks, juce::Rectangle<float> body, float x0, float x1,
                            const std::function<double (double)>& fileSampleAt, const std::function<float (double)>& gainAt,
                            juce::Colour colour, float heightScale)
{
    const auto visible = g.getClipBounds().toFloat();
    x0 = juce::jmax (x0, visible.getX());
    x1 = juce::jmin (x1, visible.getRight());
    if (peaks.isEmpty() || x1 <= x0 || body.getHeight() < 2.0f) return;
    const float scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float step = 1.0f / scale;
    const bool split = peaks.numChannels() > 1 && body.getHeight() >= stereoSplitHeight;
    const int lanes = split ? 2 : 1;

    // The file positions under each column edge are the same for both lanes.
    std::vector<double> edges;
    std::vector<float> gains;
    const int count = (int) std::ceil ((x1 - x0) / step);
    edges.reserve ((size_t) count + 1);
    gains.reserve ((size_t) count);
    for (int i = 0; i <= count; ++i) edges.push_back (fileSampleAt ((double) (x0 + (float) i * step)));
    for (int i = 0; i < count; ++i) gains.push_back (gainAt ((double) (x0 + (float) i * step)));

    for (int lane = 0; lane < lanes; ++lane)
    {
        auto r = body;
        if (split)
            r = lane == 0 ? body.withHeight (body.getHeight() * 0.5f - 0.5f) : body.withTrimmedTop (body.getHeight() * 0.5f + 0.5f);
        const float mid = r.getCentreY(), half = r.getHeight() * 0.47f;

        g.setColour (colour.withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float> (x0, mid - step * 0.5f, x1 - x0, step));

        juce::Path peakPath, rmsPath;
        std::vector<Col> run;
        run.reserve ((size_t) count);
        const auto flush = [&]
        {
            addBand (peakPath, run, step, false);
            addBand (rmsPath, run, step, true);
            run.clear();
        };
        for (int i = 0; i < count; ++i)
        {
            const auto col = peaks.get (split ? lane : -1, edges[(size_t) i], edges[(size_t) i + 1]);
            const float k = gains[(size_t) i] * heightScale;
            if (! col.valid || k <= 0.0f) { flush(); continue; }
            const float hi = juce::jlimit (-1.0f, 1.0f, col.hi * k), lo = juce::jlimit (-1.0f, 1.0f, col.lo * k);
            const float rms = juce::jmin (1.0f, col.rms * k);
            float top = mid - hi * half, bottom = mid - lo * half;
            if (bottom - top < step) // never thinner than one real pixel
            {
                const float c = (top + bottom) * 0.5f;
                top = c - step * 0.5f;
                bottom = c + step * 0.5f;
            }
            const float rmsTop = juce::jlimit (top, bottom, mid - rms * half);
            const float rmsBottom = juce::jlimit (rmsTop, bottom, mid + rms * half);
            run.push_back ({ x0 + (float) i * step, top, bottom, rmsTop, rmsBottom });
        }
        flush();
        g.setColour (colour.withAlpha (0.42f));
        g.fillPath (peakPath);
        g.setColour (colour.withAlpha (0.78f));
        g.fillPath (rmsPath);
    }
    if (split)
    {
        g.setColour (colour.withAlpha (0.12f));
        g.fillRect (juce::Rectangle<float> (x0, body.getCentreY() - step * 0.5f, x1 - x0, step));
    }
}

void LaneCanvas::drawWaveform (juce::Graphics& g, const Clip& c, juce::Rectangle<float> r, juce::int64 start, juce::int64 end,
                               juce::Colour colour, float heightScale)
{
    if (! resolveAudio) return;
    auto song = state.getDocument().getSong();
    auto peaks = waveforms.getPeaks (resolveAudio (song.findAudioFile (c.getSource())));
    if (peaks == nullptr || peaks->isEmpty()) return;
    const auto map = state.map();
    const double fileToSong = peaks->sampleRate / juce::jmax (1.0, (double) song.getSampleRate());
    const auto startSamples = (double) map.ticksToSamples (start);
    // While trimming the left edge, the audio under the clip stays where it is on the timeline.
    const auto spanStart = spanOf (c, map).start;
    const bool trimmingLeft = drag == Drag::trimStart && previews.count (c.getId()) > 0;
    const auto offset = (double) c.getOffset() + (trimmingLeft ? (double) (map.ticksToSamples (start) - map.ticksToSamples (spanStart)) : 0.0);
    const auto line = gain::fromVar (c.getGainLine());
    const double clipDb = c.getGainDb();
    const auto gainOf = [] (double db) { return db <= gain::minDb ? 0.0f : (float) std::pow (10.0, db / 20.0); };
    const float flatGain = gainOf (clipDb + gain::valueAt (line, 0.0));   // with no gain line, every column's
    const auto clipSample = [&] (double x) { return samplesAtTick (map, state.view.xToTick (x)) - startSamples + offset; };
    const float x0 = juce::jmax (0.0f, r.getX());
    const float x1 = juce::jmin ((float) getWidth(), r.getRight(), (float) state.view.tickToX ((double) end));
    paintWave (g, *peaks, r, x0, x1,
               [&] (double x) { return clipSample (x) * fileToSong; },
               [&] (double x) { return line.empty() ? flatGain : gainOf (clipDb + gain::valueAt (line, clipSample (x))); },
               colour, heightScale);
}

void LaneCanvas::drawAudioWaveform (juce::Graphics& g, const juce::String& audioId, juce::Rectangle<float> r,
                                    juce::int64 fileStartOnTimeline, juce::Colour colour, float heightScale, const Clip* withGain)
{
    if (! resolveAudio) return;
    auto song = state.getDocument().getSong();
    auto peaks = waveforms.getPeaks (resolveAudio (song.findAudioFile (audioId)));
    if (peaks == nullptr || peaks->isEmpty()) return;
    // Spec 17: with the clip's gain and gain line applied when a clip is given.
    const auto line = withGain != nullptr ? gain::fromVar (withGain->getGainLine()) : gain::Line {};
    const double clipDb = withGain != nullptr ? withGain->getGainDb() : 0.0;
    const double fileToSong = peaks->sampleRate / juce::jmax (1.0, (double) song.getSampleRate());
    const auto map = state.map();   // once: reading it from the song for every column is slow
    const auto gainOf = [] (double db) { return db <= gain::minDb ? 0.0f : (float) std::pow (10.0, db / 20.0); };
    const float flatGain = gainOf (clipDb + gain::valueAt (line, 0.0));   // with no gain line, every column's
    const auto fileSample = [&] (double x) { return samplesAtTick (map, state.view.xToTick (x)) - (double) fileStartOnTimeline; };
    const float x0 = juce::jmax (0.0f, r.getX()), x1 = juce::jmin ((float) getWidth(), r.getRight());
    paintWave (g, *peaks, r, x0, x1,
               [&] (double x) { return fileSample (x) * fileToSong; },
               [&] (double x) { return line.empty() ? flatGain : gainOf (clipDb + gain::valueAt (line, fileSample (x))); },
               colour, heightScale);
}
} // namespace campus
