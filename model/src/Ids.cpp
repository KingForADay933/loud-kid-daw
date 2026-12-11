// LKA Campus session model: object ids. AGPLv3.
#include "Ids.h"
#include <mutex>
#include <random>

namespace campus::Ids
{
namespace
{
    std::mutex lock;
    std::mt19937_64& engine()
    {
        static std::mt19937_64 e = []
        {
            std::random_device rd;
            std::seed_seq seq { rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd() };
            return std::mt19937_64 (seq);
        }();
        return e;
    }
}

juce::String make (const char* prefix)
{
    juce::uint64 v = 0;
    {
        const std::lock_guard<std::mutex> l (lock);
        v = engine()();
    }
    return juce::String (prefix) + "_" + juce::String::toHexString ((juce::int64) v).paddedLeft ('0', 16);
}

bool isWellFormed (const juce::String& s)
{
    if (s.length() != 20 || s[3] != '_')
        return false;
    for (int i = 0; i < 3; ++i)
        if (! juce::CharacterFunctions::isLowerCase (s[i]))
            return false;
    return s.substring (4).containsOnly ("0123456789abcdef");
}

juce::String prefixOf (const juce::String& id)
{
    return id.upToFirstOccurrenceOf ("_", false, false);
}

void seedForTests (juce::uint64 seed)
{
    const std::lock_guard<std::mutex> l (lock);
    if (seed != 0)
        engine().seed (seed);
    else
        engine().seed (std::random_device{}());
}
} // namespace campus::Ids
