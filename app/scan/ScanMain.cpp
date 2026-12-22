// CampusScan: loads one VST3 file and reports what is inside (Spec 11, "Helper process"). AGPLv3.
//
//   CampusScan --scan <plug-in file> --out <result.json>
//
// Campus runs this once per plug-in file, so a plug-in that crashes while being scanned takes
// down this helper, not Campus. Exit code 0 = the result file was written (it may list nothing).
// Test-only flags: --test-crash and --test-hang behave like a broken plug-in would.
#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif
#include "PluginCatalog.h"
#include "Vst3Listing.h"

int main (int argc, char* argv[])
{
   #if defined (_WIN32)
    // Nobody sees this process's windows, so Windows must never stop it with an error box: a file
    // that is not a real DLL (or needs a missing DLL) would otherwise wait on a hidden "Bad Image"
    // dialog until Campus times the scan out.
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
   #endif
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (juce::String::fromUTF8 (argv[i]));
    if (args.contains ("--test-crash")) std::abort();
    if (args.contains ("--test-hang")) for (;;) juce::Thread::sleep (1000);

    const int scanAt = args.indexOf ("--scan"), outAt = args.indexOf ("--out");
    if (scanAt < 0 || outAt < 0 || scanAt + 1 >= args.size() || outAt + 1 >= args.size())
    {
        std::printf ("usage: CampusScan --scan <plug-in file> --out <result.json>\n");
        return 2;
    }
    juce::MessageManager::getInstance();   // VST3 plug-ins expect a message thread
    const auto found = campus::plugins::listVst3 (args[scanAt + 1]);
    const int code = campus::plugins::writeScanResult (juce::File (args[outAt + 1]), found).wasOk() ? 0 : 3;
    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();
    return code;
}
