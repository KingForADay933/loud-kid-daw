// LKA Campus: the built-in processors the engine plays (Spec 7, Spec 10). AGPLv3.
//
// So far: Talent Show as the instrument of every Kit / instrument track, loaded with the pad
// sounds its `extra` names (see StarterKit.h). VStrip, Assembly and Honor Roll come with the
// mixer piece; until then the engine passes their audio through unchanged.
#pragma once
#include "Processor.h"

namespace campus
{
/** The engine's ProcessorFactory for Campus's built-ins. Message thread. */
engine::ProcessorFactory makeBuiltinFactory();
} // namespace campus
