// LKA Campus session model: what a new song contains (Specs 1, 6, 7, 10). AGPLv3.
#pragma once
#include "SongDocument.h"

namespace campus
{
struct NewSongOptions
{
    juce::String name = "Untitled";
    int sampleRate = 48000;      // 44.1 or 48 kHz at MVP (Spec 1)
    bool withLkaChain = true;    // Assembly on the mix bus, Honor Roll on the master (Spec 10 preference)
    bool withKit = true;         // the "Kit" instrument track and "Beat 1" (Spec 6)
    bool withEffectBuses = true; // A Reverb and B Delay (Spec 25), part of the LKA chain: not without it
};

/** A new song, "finished by default": 140 BPM, 4/4, C major, Pattern mode, link toggle off,
    a Kit track (Talent Show, eight rows), an empty one-bar "Beat 1", FX buses A Reverb and B Delay,
    a mix bus with Assembly and a master with Honor Roll. Its undo history is empty and it is not marked unsaved. */
std::unique_ptr<SongDocument> createNewSong (const NewSongOptions& = {});

/** The eight starting rows of a new Kit (Spec 6): name, kind, Talent Show pad, root note. */
struct StartingRow { const char* name; RowKind kind; const char* pad; int root; };
const std::vector<StartingRow>& startingKitRows();
} // namespace campus
