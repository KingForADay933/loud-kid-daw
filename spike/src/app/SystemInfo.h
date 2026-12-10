// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <cstdint>

namespace campus::sys
{
/** Private (committed) memory of this process in bytes, or 0 if unknown. */
int64_t privateMemoryBytes();
/** Ends the process at once, the way Task Manager's End task does. No cleanup runs. */
[[noreturn]] void killProcessNow();
}
