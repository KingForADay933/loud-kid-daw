// LKA Campus: lists what is inside a VST3 file, quickly enough for shells (Spec 11). AGPLv3.
//
// JUCE's own listing starts up every plug-in in the file just to count its channels. That is fine
// for a file with one plug-in, but a shell such as Waves' WaveShell holds hundreds, and starting
// each one takes minutes. For those, the names, ids and categories are read from the file's own
// table of contents and nothing is started. Only CampusScan (the helper) uses this.
#pragma once
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

namespace campus::plugins
{
/** A file with more plug-ins than this, or one named WaveShell, is a shell. Smaller files are still started once while
    scanning, so a plug-in that crashes on start is caught in the helper and not in Campus. */
constexpr int shellThreshold = 8;

std::vector<juce::PluginDescription> listVst3 (const juce::String& file);
} // namespace campus::plugins
