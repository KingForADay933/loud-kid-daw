// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "DeviceHost.h"
#include "Scene.h"
#include "TestMedia.h"

namespace campus
{
/** Everything the spike runs on. Member order is destruction order in reverse:
    the device goes first so no callback runs while the rest is torn down. */
struct AppCore
{
    static juce::File findWorkFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("CampusSpike");
    }

    /** The repo's spike-results folder when run from a build inside the repo, else Documents. */
    static juce::File findResultsFolder()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        for (int i = 0; i < 10 && dir.exists(); ++i, dir = dir.getParentDirectory())
            if (dir.getChildFile ("docs").getChildFile ("specs").isDirectory() && dir.getChildFile ("spike").isDirectory())
                return dir.getChildFile ("spike-results");
        return findWorkFolder().getChildFile ("results");
    }

    AppCore()
    {
        workFolder.createDirectory();
        resultsFolder.createDirectory();
        formats.registerBasicFormats();
        disk.start();
        builder.start();
        device = std::make_unique<DeviceHost> (engine);
    }

    ~AppCore()
    {
        device.reset();
        scene.clear();
    }

    juce::File workFolder { findWorkFolder() };
    juce::File resultsFolder { findResultsFolder() };
    juce::AudioFormatManager formats;
    EngineCore engine;
    DiskStreamer disk;
    GraphBuilder builder { engine, disk };
    Scene scene { engine, builder, disk, formats };
    TestMedia media { workFolder };
    std::unique_ptr<DeviceHost> device;
};
}
