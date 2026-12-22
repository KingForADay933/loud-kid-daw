// LKA Campus: Duck's settings and their defaults. AGPLv3.
//
// Apart from Ducker so the headless mixer logic can tell an untouched Duck without the engine.
#pragma once
#include <array>

namespace campus
{
struct DuckParam { const char* id; const char* name; double min, max, def; const char* unit; };

/** threshold (dB), ratio (:1), attack (ms), release (ms), depth (max reduction, dB). */
inline constexpr std::array<DuckParam, 5> duckParams { {
    { "threshold", "Threshold", -60.0, 0.0, -24.0, "dB" },
    { "ratio",     "Ratio",       1.0, 20.0,  4.0, ":1" },
    { "attack",    "Attack",      0.1, 50.0,  2.0, "ms" },
    { "release",   "Release",    10.0, 1000.0, 120.0, "ms" },
    { "depth",     "Depth",     -48.0, 0.0, -24.0, "dB" },
} };
} // namespace campus
