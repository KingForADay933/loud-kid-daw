// LKA Campus sound browser: names to tags (Spec 20). AGPLv3.
#include "NameTags.h"
#include <map>

namespace campus::library
{
const juce::StringArray& types()
{
    static const juce::StringArray t { "kick", "snare", "clap", "hat", "open hat", "808", "perc", "cymbal",
                                       "fx", "vocal", "keys", "bass", "loop", "other" };
    return t;
}

juce::String typeLabel (const juce::String& id)
{
    if (id == "fx") return "FX";
    if (id.isEmpty()) return {};
    return id.substring (0, 1).toUpperCase() + id.substring (1);
}

bool isTonalType (const juce::String& id)
{
    return id == "808" || id == "keys" || id == "bass" || id == "loop" || id == "vocal";
}

namespace
{
/** Splits on anything but letters, digits and '#'; keeps the original case. */
juce::StringArray tokens (const juce::String& s)
{
    juce::StringArray out;
    juce::String cur;
    for (auto c : s)
    {
        if (juce::CharacterFunctions::isLetterOrDigit (c) || c == '#') cur += c;
        else if (cur.isNotEmpty()) { out.add (cur); cur.clear(); }
    }
    if (cur.isNotEmpty()) out.add (cur);
    return out;
}

/** "Kick01" -> "Kick", "01"; "SubDark" -> "Sub", "Dark". Tokens that need no split come back alone. */
juce::StringArray parts (const juce::String& t)
{
    juce::StringArray out;
    juce::String cur;
    for (int i = 0; i < t.length(); ++i)
    {
        const auto c = t[i];
        if (cur.isNotEmpty())
        {
            const auto p = cur.getLastCharacter();
            const bool digitEdge = juce::CharacterFunctions::isDigit (c) != juce::CharacterFunctions::isDigit (p);
            const bool camel = juce::CharacterFunctions::isUpperCase (c) && juce::CharacterFunctions::isLowerCase (p);
            if (digitEdge || camel) { out.add (cur); cur.clear(); }
        }
        cur += c;
    }
    if (cur.isNotEmpty()) out.add (cur);
    return out;
}

const std::map<juce::String, juce::String>& typeWords()
{
    static const std::map<juce::String, juce::String> m {
        { "kick", "kick" }, { "kicks", "kick" }, { "kik", "kick" }, { "kck", "kick" }, { "bd", "kick" }, { "bassdrum", "kick" },
        { "snare", "snare" }, { "snares", "snare" }, { "snr", "snare" }, { "sd", "snare" },
        { "clap", "clap" }, { "claps", "clap" }, { "clp", "clap" }, { "snap", "clap" }, { "snaps", "clap" },
        { "hat", "hat" }, { "hats", "hat" }, { "hh", "hat" }, { "hihat", "hat" }, { "hihats", "hat" }, { "chh", "hat" }, { "ch", "hat" },
        { "ohat", "open hat" }, { "ohh", "open hat" }, { "openhat", "open hat" },
        { "808", "808" }, { "808s", "808" },
        { "perc", "perc" }, { "percs", "perc" }, { "percussion", "perc" }, { "rim", "perc" }, { "rimshot", "perc" },
        { "shaker", "perc" }, { "tom", "perc" }, { "toms", "perc" }, { "conga", "perc" }, { "bongo", "perc" },
        { "cowbell", "perc" }, { "tamb", "perc" }, { "tambourine", "perc" }, { "clave", "perc" }, { "block", "perc" },
        { "cymbal", "cymbal" }, { "cymbals", "cymbal" }, { "crash", "cymbal" }, { "ride", "cymbal" }, { "china", "cymbal" }, { "splash", "cymbal" },
        { "fx", "fx" }, { "sfx", "fx" }, { "riser", "fx" }, { "uplifter", "fx" }, { "downlifter", "fx" }, { "sweep", "fx" },
        { "impact", "fx" }, { "whoosh", "fx" }, { "transition", "fx" }, { "reverse", "fx" },
        { "vocal", "vocal" }, { "vocals", "vocal" }, { "vox", "vocal" }, { "voice", "vocal" }, { "chant", "vocal" },
        { "adlib", "vocal" }, { "adlibs", "vocal" }, { "acapella", "vocal" }, { "acappella", "vocal" },
        { "keys", "keys" }, { "piano", "keys" }, { "rhodes", "keys" }, { "ep", "keys" }, { "organ", "keys" }, { "pad", "keys" },
        { "pads", "keys" }, { "pluck", "keys" }, { "plucks", "keys" }, { "chord", "keys" }, { "chords", "keys" },
        { "lead", "keys" }, { "synth", "keys" }, { "bells", "keys" },
        { "bass", "bass" }, { "reese", "bass" }, { "subbass", "bass" },
        { "loop", "loop" }, { "loops", "loop" },
    };
    return m;
}

/** The type named by one name's words. Two-word names first; a kick named "808 kick" is a kick. */
juce::String typeOf (const juce::StringArray& lower)
{
    for (int i = 0; i + 1 < lower.size(); ++i)
    {
        const auto a = lower[i], b = lower[i + 1];
        if (a == "open" && (b == "hat" || b == "hihat" || b == "hh")) return "open hat";
        if ((a == "hi" || a == "high" || a == "closed") && b == "hat") return "hat";
        if (a == "bass" && b == "drum") return "kick";
    }
    juce::String found;
    for (auto& w : lower)
    {
        auto it = typeWords().find (w);
        if (it == typeWords().end()) continue;
        if (it->second == "loop") return "loop";   // "Kick loop" is a loop
        if (found.isEmpty() || (found == "808" && it->second == "kick")) found = it->second;
    }
    return found;
}

double bpmOf (const juce::StringArray& lower, bool loop)
{
    for (int i = 0; i < lower.size(); ++i)
    {
        const auto& w = lower[i];
        if (w.endsWith ("bpm") && w.length() > 3 && w.dropLastCharacters (3).containsOnly ("0123456789."))
            return w.dropLastCharacters (3).getDoubleValue();
        if (w == "bpm" && i > 0 && lower[i - 1].containsOnly ("0123456789."))
            return lower[i - 1].getDoubleValue();
    }
    if (loop)
        for (auto& w : lower)
            if (w.containsOnly ("0123456789") && w.length() >= 2 && w.length() <= 3)
                if (const int v = w.getIntValue(); v >= 60 && v <= 200) return v;
    return 0;
}
} // namespace

std::optional<std::pair<int, bool>> parseKey (const juce::String& key)
{
    if (key.isEmpty()) return std::nullopt;
    static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
    const auto c = juce::CharacterFunctions::toLowerCase (key[0]);
    if (c < 'a' || c > 'g') return std::nullopt;
    int pc = base[c - 'a'];
    auto rest = key.substring (1);
    if (rest.startsWith ("#")) { ++pc; rest = rest.substring (1); }
    else if (rest.startsWith ("b") && rest != "b") { --pc; rest = rest.substring (1); }
    const bool minor = rest == "m";
    if (rest.isNotEmpty() && ! minor) return std::nullopt;
    return std::make_pair ((pc + 12) % 12, minor);
}

juce::String keyName (int pc, bool minor)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((pc % 12) + 12) % 12]) + (minor ? "m" : "");
}

juce::String keyFromWords (const juce::StringArray& toks)
{
    static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };
    for (int i = 0; i < toks.size(); ++i)
    {
        const auto t = toks[i];
        const auto low = t.toLowerCase();
        if (low.isEmpty()) continue;
        const auto c = low[0];
        if (c < 'a' || c > 'g') continue;
        int pc = base[c - 'a'];
        auto rest = low.substring (1);
        bool accidental = false;
        if (rest.startsWith ("#")) { ++pc; rest = rest.substring (1); accidental = true; }
        else if (rest.startsWith ("sharp")) { ++pc; rest = rest.substring (5); accidental = true; }
        else if (rest.startsWith ("flat")) { --pc; rest = rest.substring (4); accidental = true; }
        else if (rest.startsWith ("b") && rest != "") { --pc; rest = rest.substring (1); accidental = true; }

        int mode = -1;   // -1 unknown, 0 major, 1 minor
        if (rest == "m" || rest == "min" || rest == "minor") mode = 1;
        else if (rest == "maj" || rest == "major") mode = 0;
        else if (rest.isNotEmpty()) continue;   // "bass", "dark", "eb7x"
        if (mode < 0 && i + 1 < toks.size())
        {
            const auto n = toks[i + 1].toLowerCase();
            if (n == "minor" || n == "min" || n == "m") mode = 1;
            else if (n == "major" || n == "maj") mode = 0;
        }
        // A lone letter only counts written as a capital ("808 F", "in A"), not "a" or "e".
        const bool lone = rest.isEmpty() && ! accidental && mode < 0;
        if (lone && ! juce::CharacterFunctions::isUpperCase (t[0])) continue;
        if (lone && t.length() != 1) continue;
        return keyName ((pc + 12) % 12, mode == 1);
    }
    return {};
}

NameInfo readNames (const juce::String& fileStem, const juce::StringArray& folders)
{
    NameInfo info;
    auto addWords = [&] (const juce::StringArray& toks)
    {
        for (auto& t : toks)
        {
            info.words.addIfNotAlreadyThere (t.toLowerCase());
            for (auto& p : parts (t))
                if (p.length() > 1 || juce::CharacterFunctions::isLetter (p[0]))
                    info.words.addIfNotAlreadyThere (p.toLowerCase());
        }
    };
    auto lowerParts = [] (const juce::StringArray& toks)
    {
        juce::StringArray out;
        for (auto& t : toks)
        {
            out.add (t.toLowerCase());
            const auto ps = parts (t);
            if (ps.size() > 1)
                for (auto& p : ps) out.add (p.toLowerCase());
        }
        return out;
    };

    const auto fileToks = tokens (fileStem);
    for (auto& f : folders) addWords (tokens (f));
    addWords (fileToks);

    const auto fileLower = lowerParts (fileToks);
    info.type = typeOf (fileLower);
    info.saysLoop = fileLower.contains ("loop") || fileLower.contains ("loops");
    for (int i = folders.size(); --i >= 0;)
    {
        const auto fl = lowerParts (tokens (folders[i]));
        if (fl.contains ("loop") || fl.contains ("loops")) info.saysLoop = true;
        if (info.type.isEmpty()) info.type = typeOf (fl);
    }
    if (info.saysLoop) info.type = "loop";

    info.key = keyFromWords (fileToks);
    info.bpm = bpmOf (fileLower, info.saysLoop);
    if (info.bpm < 40 || info.bpm > 300) info.bpm = 0;
    return info;
}
} // namespace campus::library
