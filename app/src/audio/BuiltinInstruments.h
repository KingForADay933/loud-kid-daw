// LKA Campus: the built-in processors the engine plays (Spec 7, Spec 10). AGPLv3.
//
// Talent Show as the instrument of every Kit / instrument track, loaded with the pad sounds its
// `extra` names (see StarterKit.h); VStrip, Assembly, Honor Roll and Duck as inserts
// (BuiltinInserts.h).
#pragma once
#include "Processor.h"

namespace campus
{
/** The engine's ProcessorFactory for Campus's built-ins. Message thread. */
engine::ProcessorFactory makeBuiltinFactory();
} // namespace campus
