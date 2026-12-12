// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Report.h"

namespace campus
{
static juce::String cell (juce::String s) { return s.replace ("|", "/").replace ("\n", " "); }

juce::String buildReport (const ResultsStore& store)
{
    juce::String md;
    md << "# LKA Campus engine spike results\n\n";
    md << "Saved " << juce::Time::getCurrentTime().toString (true, true, false, true) << " by build " << CAMPUS_GIT_COMMIT << ".\n\n";
    // No PC name or CPU model: the report is meant to be committed to a public repo.
    md << "- Computer: " << juce::SystemStats::getOperatingSystemName() << ", " << juce::SystemStats::getNumPhysicalCpus()
       << " cores\n";
    md << "- Processors are stand-ins for the LoudKidCore EQ/comp, Assembly and Honor Roll, with the same latencies (0, 77, 857 samples).\n";
    md << "- Pass criteria: Spec 3, \"Engine spike\" (docs/specs/03-engine-threading.md).\n\n";

    for (auto& [driverName, d] : store.drivers)
    {
        if (d.checks.empty()) continue;
        int gatePasses = 0;
        for (auto& [i, c] : d.checks)
            if (c.status == Status::passed && c.fullLength && c.gateSettings)
                ++gatePasses;

        md << "## " << driverName << "\n\n";
        md << "Device: " << d.deviceName << ", " << juce::String (d.sampleRate, 0) << " Hz, " << d.bufferSize
           << "-sample buffer. Driver-reported latency: in " << d.inputLatency << ", out " << d.outputLatency << " samples.";
        if (d.haveCalibration)
            md << " Loopback correction (L_cal): " << d.calibration << " samples.";
        md << "\n\n**Gate: " << gatePasses << " of " << numChecks << " checks passed at full length and gate settings"
           << (gatePasses == numChecks ? " — GATE MET for this driver.**" : ".**") << "\n\n";

        md << "| Check | Result | Length | Summary |\n| --- | --- | --- | --- |\n";
        for (int i = 0; i < numChecks; ++i)
        {
            auto it = d.checks.find (i);
            if (it == d.checks.end())
            {
                md << "| " << checkTitle ((CheckId) i) << " | Not run | | |\n";
                continue;
            }
            const auto& c = it->second;
            md << "| " << checkTitle ((CheckId) i) << " | " << statusText (c.status) << " | "
               << (c.fullLength ? "Full" : "Quick") << (c.gateSettings ? "" : ", not gate settings") << " | " << cell (c.summary) << " |\n";
        }
        md << "\n";

        for (auto& [i, c] : d.checks)
        {
            if (c.status == Status::notRun) continue;
            md << "### " << checkTitle ((CheckId) i) << ": " << statusText (c.status) << "\n\n";
            md << "Pass when: " << checkPassRule ((CheckId) i) << ". Run " << c.when
               << (c.seconds > 0 ? ", took " + juce::String (c.seconds / 60.0, 1) + " min" : juce::String()) << ".\n\n";
            for (auto& [k, v] : c.metrics)
                md << "- " << k.trim() << ": " << v << "\n";
            if (c.confirmQuestion.isNotEmpty()) md << "- Waiting for answer: " << c.confirmQuestion << "\n";
            if (c.confirmAnswer.isNotEmpty())   md << "- Owner's answer: " << c.confirmAnswer << "\n";
            md << "\n";
        }
    }
    // Keep the Windows username out of committed reports: show paths under the home folder as %USERPROFILE%.
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    if (home.isNotEmpty())
        md = md.replace (home, "%USERPROFILE%", true);
    return md;
}

juce::File saveReport (const ResultsStore& store, const juce::File& folder)
{
    folder.createDirectory();
    auto f = folder.getChildFile ("campus-spike-results.md");
    f.replaceWithText (buildReport (store));
    return f;
}
}
