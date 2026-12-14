// LKA Campus sound browser: grid row sound swapping (Spec 20). AGPLv3.
#include "SoundSwap.h"

namespace campus::library
{
SwapResult swapSound (const LibraryIndex& index, SwapChain& chain, const juce::String& currentPath, int dir, int chainLength)
{
    SwapResult r;
    auto pos = std::find (chain.paths.begin(), chain.paths.end(), currentPath);
    if (chain.paths.empty() || pos == chain.paths.end())
    {
        const auto anchor = index.findByPath (currentPath);
        if (! anchor.has_value())
        {
            r.message = "This row's sound isn't in the sound library yet, so Campus can't find sounds like it.";
            return r;
        }
        if (anchor->fingerprint.empty())
        {
            r.message = "This row's sound hasn't been measured yet. Try again when the library scan is done.";
            return r;
        }
        chain.anchor = currentPath;
        chain.paths = { currentPath };
        for (auto& [s, d] : index.similar (*anchor, false, chainLength))
            chain.paths.push_back (s.path);
        pos = chain.paths.begin();
    }
    const auto at = (int) (pos - chain.paths.begin());
    const int to = at + (dir >= 0 ? 1 : -1);
    if (to < 0)
    {
        r.message = "This is the sound you started from. Alt+Down tries sounds like it.";
        return r;
    }
    if (to >= (int) chain.paths.size())
    {
        r.message = chain.paths.size() <= 1 ? "No other sounds of this type in the library yet."
                                            : "That's the last of the " + juce::String ((int) chain.paths.size() - 1) + " closest sounds. Alt+Up goes back.";
        return r;
    }
    r.path = chain.paths[(size_t) to];
    r.position = to;
    r.message = to == 0 ? "Back to the sound you started from."
                        : "Sound-alike " + juce::String (to) + " of " + juce::String ((int) chain.paths.size() - 1) + ": "
                              + juce::File (r.path).getFileNameWithoutExtension() + " (Alt+Up / Alt+Down for more)";
    return r;
}
} // namespace campus::library
