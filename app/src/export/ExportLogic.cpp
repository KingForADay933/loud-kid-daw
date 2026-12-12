// LKA Campus: WAV export settings and helpers. AGPLv3.
#include "ExportLogic.h"

namespace campus::exporting
{
namespace
{
const char* rangeName (ExportSettings::Range r)
{
    return r == ExportSettings::Range::loop ? "loop" : r == ExportSettings::Range::selection ? "selection" : "song";
}
const char* tailName (ExportSettings::Tail t)
{
    return t == ExportSettings::Tail::off ? "off" : t == ExportSettings::Tail::fixed ? "fixed" : "auto";
}
} // namespace

juce::var ExportSettings::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("range", rangeName (range));
    o->setProperty ("what", mixOnly ? "mix" : "master");
    o->setProperty ("bits", bits);
    o->setProperty ("dither", dither);
    o->setProperty ("tail", tailName (tail));
    o->setProperty ("tailSeconds", tailSeconds);
    o->setProperty ("speed", realTime ? "realtime" : "fast");
    if (folder.isNotEmpty()) o->setProperty ("folder", folder);
    o->setProperty ("showInFolder", showInFolder);
    return juce::var (o);
}

ExportSettings ExportSettings::fromVar (const juce::var& v)
{
    ExportSettings s;
    if (! v.isObject()) return s;
    const auto r = v["range"].toString();
    s.range = r == "loop" ? Range::loop : r == "selection" ? Range::selection : Range::song;
    s.mixOnly = v["what"].toString() == "mix";
    const int b = v.hasProperty ("bits") ? (int) v["bits"] : 24;
    s.bits = b == 16 || b == 32 ? b : 24;
    s.dither = v.hasProperty ("dither") ? (bool) v["dither"] : true;
    const auto t = v["tail"].toString();
    s.tail = t == "off" ? Tail::off : t == "fixed" ? Tail::fixed : Tail::automatic;
    s.tailSeconds = juce::jlimit (0.0, 60.0, v.hasProperty ("tailSeconds") ? (double) v["tailSeconds"] : 2.0);
    s.realTime = v["speed"].toString() == "realtime";
    s.folder = v["folder"].toString();
    s.showInFolder = v.hasProperty ("showInFolder") ? (bool) v["showInFolder"] : true;
    return s;
}

juce::String safeFileName (const juce::String& name)
{
    auto s = name.trim();
    for (auto c : juce::String ("<>:\"/\\|?*"))
        s = s.replaceCharacter (c, '-');
    juce::String out;
    for (auto c : s)
        out << (c < 32 ? juce::juce_wchar ('-') : c);
    out = out.trimCharactersAtEnd (". ");
    if (out.isEmpty()) out = "Untitled";
    // Names Windows reserves for devices.
    const auto base = out.upToFirstOccurrenceOf (".", false, false).toUpperCase();
    for (auto* r : { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3" })
        if (base == r) { out = "_" + out; break; }
    return out;
}

juce::String defaultFileName (const juce::String& songName, bool mixOnly)
{
    return safeFileName (songName.isEmpty() ? juce::String ("Untitled") : songName) + (mixOnly ? " (Mix).wav" : " (Master).wav");
}

juce::File freeFile (const juce::File& wanted)
{
    if (! wanted.exists()) return wanted;
    const auto dir = wanted.getParentDirectory();
    const auto base = wanted.getFileNameWithoutExtension(), ext = wanted.getFileExtension();
    for (int n = 2;; ++n)
        if (auto f = dir.getChildFile (base + " " + juce::String (n) + ext); ! f.exists())
            return f;
}

RenderRange rangeFor (ExportSettings::Range r, juce::int64 contentEnd, RenderRange loop, RenderRange selection)
{
    if (r == ExportSettings::Range::loop) return loop;
    if (r == ExportSettings::Range::selection) return selection;
    return { 0, juce::jmax<juce::int64> (0, contentEnd) };
}

// ---- Tail -------------------------------------------------------------------------------------

TailDetector::TailDetector (double rate, ExportSettings::Tail t, double fixedSeconds)
    : mode (t),
      maxFrames (t == ExportSettings::Tail::off ? 0
                 : (juce::int64) std::llround ((t == ExportSettings::Tail::fixed ? fixedSeconds : autoTailMaxSeconds) * rate)),
      quietNeeded ((juce::int64) std::llround (autoTailQuietSeconds * rate)),
      threshold (std::pow (10.0f, (float) autoTailThresholdDb / 20.0f))
{
    done = maxFrames <= 0;
}

int TailDetector::feed (const float* const* ch, int numChannels, int n)
{
    if (done) return 0;
    int keep = (int) juce::jmin<juce::int64> (n, maxFrames - written);
    if (mode == ExportSettings::Tail::automatic)
    {
        for (int i = 0; i < keep; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < numChannels; ++c) peak = juce::jmax (peak, std::abs (ch[c][i]));
            if (peak >= threshold) quietRun = 0;
            else if (++quietRun >= quietNeeded)
            {
                // Quiet for a whole second: the tail ends here. The file is written as it
                // renders, so that quiet second stays in it (a fade to digital silence).
                keep = i + 1;
                written += keep;
                done = true;
                return keep;
            }
        }
    }
    written += keep;
    if (written >= maxFrames) done = true;
    return keep;
}

// ---- Dither -----------------------------------------------------------------------------------

Ditherer::Ditherer (int bits, juce::int64 seed)
    : lsb (bits >= 32 ? 0.0f : 1.0f / (float) (1 << (juce::jlimit (8, 24, bits) - 1))), random (seed) {}

void Ditherer::apply (float* const* ch, int numChannels, int n) noexcept
{
    if (lsb <= 0.0f) return;
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < n; ++i)
            ch[c][i] += (random.nextFloat() - random.nextFloat()) * lsb;
}

// ---- Loudness range ---------------------------------------------------------------------------

double loudnessRange (std::vector<float> st)
{
    std::erase_if (st, [] (float l) { return ! std::isfinite (l) || l < -70.0f; });
    if (st.size() < 2) return 0.0;
    double power = 0.0;
    for (auto l : st) power += std::pow (10.0, l / 10.0);
    const double gate = 10.0 * std::log10 (power / (double) st.size()) - 20.0;
    std::erase_if (st, [gate] (float l) { return l < gate; });
    if (st.size() < 2) return 0.0;
    std::sort (st.begin(), st.end());
    auto at = [&] (double p) { return (double) st[(size_t) juce::jlimit<double> (0.0, (double) st.size() - 1.0, std::round (p * ((double) st.size() - 1.0)))]; };
    return at (0.95) - at (0.10);
}

// ---- Report -----------------------------------------------------------------------------------

juce::String formatDuration (double seconds)
{
    const int total = (int) std::llround (juce::jmax (0.0, seconds));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

juce::String Report::note() const
{
    return truePeakDb > -1.0 ? "True peak is above -1 dBTP; some streaming services may turn this down with distortion"
                             : juce::String();
}

juce::String Report::toText() const
{
    auto num = [] (double v, const char* unit) { return v <= -99.0 ? juce::String ("-inf ") + unit : juce::String (v, 1) + " " + unit; };
    juce::String s;
    s << "File: " << fileName << ", " << (bits == 32 ? juce::String ("32-bit float") : juce::String (bits) + "-bit") << ", "
      << juce::String (sampleRate / 1000.0, sampleRate == 44100.0 ? 1 : 0) << " kHz, " << formatDuration (seconds) << "\n";
    s << "Integrated loudness: " << num (integratedLufs, "LUFS") << "\n";
    s << "True peak: " << num (truePeakDb, "dBTP") << "\n";
    s << "Loudness range: " << juce::String (rangeLu, 1) << " LU";
    if (note().isNotEmpty()) s << "\nNote: " << note();
    return s;
}
} // namespace campus::exporting
