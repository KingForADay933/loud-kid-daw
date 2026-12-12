// CampusScan: loads one VST3 file and reports what is inside (Spec 11, "Helper process"). AGPLv3.
//
//   CampusScan --scan <plug-in file> --out <result.json>
//
// Campus runs this once per plug-in file, so a plug-in that crashes while being scanned takes
// down this helper, not Campus. Exit code 0 = the result file was written (it may list nothing).
// Test-only flags: --test-crash and --test-hang behave like a broken plug-in would.
#include "PluginCatalog.h"

int main (int argc, char* argv[])
{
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
    const auto outcome = campus::plugins::scanHere (args[scanAt + 1]);
    const int code = campus::plugins::writeScanResult (juce::File (args[outAt + 1]), outcome.found).wasOk() ? 0 : 3;
    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();
    return code;
}
