// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
// Kept apart from JUCE headers so <windows.h> can be included plainly.
#include "SystemInfo.h"
#include <cstdlib>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <psapi.h>
#else
 #include <csignal>
 #include <cstdio>
 #include <unistd.h>
#endif

namespace campus::sys
{
int64_t privateMemoryBytes()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&pmc), sizeof (pmc)))
        return (int64_t) pmc.PrivateUsage;
    return 0;
#else
    long pages = 0, resident = 0;
    if (FILE* f = std::fopen ("/proc/self/statm", "r"))
    {
        if (std::fscanf (f, "%ld %ld", &pages, &resident) != 2) resident = 0;
        std::fclose (f);
    }
    return (int64_t) resident * (int64_t) sysconf (_SC_PAGESIZE);
#endif
}

void killProcessNow()
{
#if defined(_WIN32)
    TerminateProcess (GetCurrentProcess(), 99);
#else
    std::raise (SIGKILL);
#endif
    std::_Exit (99);
}
}
