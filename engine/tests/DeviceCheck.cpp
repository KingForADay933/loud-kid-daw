// LKA Campus engine: builds the device host and lists the audio drivers it can see. AGPLv3.
// CI builds this so DeviceHost always compiles; on a PC it is a quick "what drivers are here".
#include "DeviceHost.h"
#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    campus::engine::Engine engine;
    campus::engine::DeviceHost host (engine);
    for (auto* type : host.manager().getAvailableDeviceTypes())
    {
        type->scanForDevices();
        std::printf ("%s: %s\n", type->getTypeName().toRawUTF8(), type->getDeviceNames().joinIntoString (", ").toRawUTF8());
    }
    return 0;
}
