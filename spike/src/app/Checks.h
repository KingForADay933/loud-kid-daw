// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "AppCore.h"
#include <map>

namespace campus
{
/** The six checks in Spec 3's spike pass table, in the order Run all uses. */
enum class CheckId { delayComp, placement, graphSwap, longPlayback, longRecording, crashSafety };
constexpr int numChecks = 6;

juce::String checkKey (CheckId id);
juce::String checkTitle (CheckId id);
juce::String checkPassRule (CheckId id);

enum class Status { notRun, running, passed, failed, needsConfirmation, aborted };
juce::String statusText (Status s);

struct CheckResult
{
    Status status = Status::notRun;
    juce::String summary;
    std::vector<std::pair<juce::String, juce::String>> metrics;
    bool fullLength = false;     // ran for the length the pass table asks for
    bool gateSettings = false;   // 48 kHz, 128-sample buffer
    juce::String when;
    double seconds = 0;
    juce::String confirmQuestion; // set while waiting for the owner's answer
    juce::String confirmAnswer;

    void metric (const juce::String& k, const juce::String& v) { metrics.emplace_back (k, v); }
};

struct DriverResults
{
    juce::String deviceName;
    double sampleRate = 0;
    int bufferSize = 0, inputLatency = 0, outputLatency = 0;
    bool haveCalibration = false;
    int calibration = 0; // L_cal, samples
    std::map<int, CheckResult> checks;
};

/** All results, per driver type (ASIO, Windows Audio (Exclusive Mode), ...). Saved as JSON
    after every change, so the crash check's result survives the crash. */
class ResultsStore
{
public:
    explicit ResultsStore (juce::File f) : file (std::move (f)) { load(); }
    void load();
    void save() const;
    std::map<juce::String, DriverResults> drivers;
private:
    juce::File file;
};

class Check;

class CheckRunner
{
public:
    explicit CheckRunner (AppCore& core);
    ~CheckRunner();

    void start (CheckId id, bool fullLength);
    void runAll (bool fullLength);   // everything but the crash check, which ends the app
    void abort (const juce::String& reason);
    void tick();                     // message thread, about 20 times a second

    bool busy() const { return active != nullptr; }
    std::optional<CheckId> currentCheck() const;
    juce::String liveText() const;

    /** Owner's answer to a check that needs one (clicks heard, take opens elsewhere). */
    void confirm (CheckId id, bool good);
    bool killAvailable() const;
    void killNow();

    /** On launch: finishes a crash check whose app was killed. */
    void checkCrashMarker();

    void deviceRestarted();
    DriverResults& driver();
    ResultsStore results;
    juce::File crashMarkerFile() const { return core.workFolder.getChildFile ("crash-test.json"); }

private:
    friend class Check;
    void finished();

    AppCore& core;
    std::unique_ptr<Check> active;
    std::vector<CheckId> queue;
    bool queueFull = false;
};
}
