// LKA Campus session file: deterministic JSON writer and schema-checked reader. AGPLv3.
#include "SessionJson.h"
#include <cmath>
#include <limits>

namespace campus::SessionJson
{
namespace
{
// ---------------------------------------------------------------------------------------------
// Writing

juce::String indent (int level) { return juce::String::repeatedString ("  ", level); }

juce::String quote (const juce::String& s)
{
    juce::String out;
    out.preallocateBytes ((size_t) s.getNumBytesAsUTF8() + 2);
    out << '"';
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        switch (c)
        {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            default:
                if (c < 0x20)
                    out << "\\u" << juce::String::toHexString ((int) c).paddedLeft ('0', 4);
                else
                    out << juce::String::charToString (c);
        }
    }
    out << '"';
    return out;
}

/** Joins "key": value entries into an object at the given level. */
juce::String object (const std::vector<std::pair<juce::String, juce::String>>& entries, int level)
{
    if (entries.empty())
        return "{}";
    juce::String s ("{\n");
    for (size_t i = 0; i < entries.size(); ++i)
        s << indent (level + 1) << quote (entries[i].first) << ": " << entries[i].second
          << (i + 1 < entries.size() ? ",\n" : "\n");
    return s << indent (level) << "}";
}

juce::String array (const juce::StringArray& items, int level)
{
    if (items.isEmpty())
        return "[]";
    juce::String s ("[\n");
    for (int i = 0; i < items.size(); ++i)
        s << indent (level + 1) << items[i] << (i + 1 < items.size() ? ",\n" : "\n");
    return s << indent (level) << "]";
}

/** Any var (unknown keys, params, extra). sortKeys = write object keys in sorted order. */
juce::String anyVar (const juce::var& v, int level, bool sortKeys)
{
    if (v.isVoid() || v.isUndefined())
        return "null";
    if (v.isBool())
        return (bool) v ? "true" : "false";
    if (v.isInt() || v.isInt64())
        return juce::String ((juce::int64) v);
    if (v.isDouble())
    {
        const double d = v;
        if (! std::isfinite (d))
            return "null";
        if (juce::exactlyEqual (d, std::floor (d)) && std::abs (d) < 1.0e15)
            return formatDecimal (d, 1);
        return juce::String (d); // shortest form that reads back the same
    }
    if (v.isString())
        return quote (v.toString());
    if (auto* arr = v.getArray())
    {
        juce::StringArray items;
        for (auto& item : *arr)
            items.add (anyVar (item, level + 1, sortKeys));
        return array (items, level);
    }
    if (auto* obj = v.getDynamicObject())
    {
        std::vector<std::pair<juce::String, juce::String>> entries;
        auto& props = obj->getProperties();
        juce::StringArray names;
        for (auto& p : props)
            names.add (p.name.toString());
        if (sortKeys)
            names.sort (false);
        for (auto& n : names)
            entries.emplace_back (n, anyVar (props[juce::Identifier (n)], level + 1, sortKeys));
        return object (entries, level);
    }
    return "null"; // binary blobs and methods are never saved in the session file
}

juce::String node (const juce::ValueTree& t, int level);

juce::String fieldValue (const juce::ValueTree& t, const Field& f, int level)
{
    const auto& v = t[f.key];
    switch (f.kind)
    {
        case FieldKind::string:  return v.isVoid() ? juce::String ("null") : quote (v.toString());
        case FieldKind::integer: return juce::String ((juce::int64) v);
        case FieldKind::boolean: return (bool) v ? "true" : "false";
        case FieldKind::number:  return formatDecimal ((double) v, 4);
        case FieldKind::pan:     return formatDecimal (juce::jlimit (-1.0, 1.0, (double) v), 2);
        case FieldKind::level:
        {
            const double d = v;
            if (std::isnan (d))
                return "\"-inf\"";
            return (! std::isfinite (d) && d < 0) ? juce::String ("\"-inf\"") : formatDecimal (d, 2);
        }
        case FieldKind::object:  return anyVar (v, level, true);
        case FieldKind::points:
        {
            // One point per line, its numbers inline: [48000, -2.5]
            juce::StringArray items;
            if (auto* arr = v.getArray())
                for (auto& pt : *arr)
                {
                    juce::StringArray nums;
                    if (auto* a = pt.getArray())
                        for (auto& x : *a)
                            nums.add (anyVar (x, 0, true));
                    items.add ("[" + nums.joinIntoString (", ") + "]");
                }
            return array (items, level);
        }
        case FieldKind::list:
        case FieldKind::child:   break;
    }
    jassertfalse;
    return "null";
}

juce::String node (const juce::ValueTree& t, int level)
{
    std::vector<std::pair<juce::String, juce::String>> entries;
    if (auto* fields = fieldsFor (t.getType()))
    {
        for (auto& f : *fields)
        {
            if (f.kind == FieldKind::list)
            {
                auto container = t.getChildWithName (f.key);
                if (! container.isValid())
                    continue;
                juce::StringArray items;
                for (auto c : container)
                    items.add (node (c, level + 2));
                entries.emplace_back (f.key.toString(), array (items, level + 1));
            }
            else if (f.kind == FieldKind::child)
            {
                auto c = t.getChildWithName (f.childType);
                if (c.isValid())
                    entries.emplace_back (f.key.toString(), node (c, level + 1));
            }
            else if (t.hasProperty (f.key))
            {
                entries.emplace_back (f.key.toString(), fieldValue (t, f, level + 1));
            }
        }
    }
    else
    {
        jassertfalse; // a node type with no schema never gets saved
    }

    if (auto* unknown = t[P::unknownKeys].getDynamicObject())
        for (auto& p : unknown->getProperties())
            entries.emplace_back (p.name.toString(), anyVar (p.value, level + 1, false));

    return object (entries, level);
}

// ---------------------------------------------------------------------------------------------
// Reading

struct Reader
{
    juce::String error;

    bool fail (const juce::String& path, const juce::String& what)
    {
        if (error.isEmpty())
            error = path + ": " + what;
        return false;
    }

    static bool isWhole (const juce::var& v)
    {
        if (v.isInt() || v.isInt64())
            return true;
        if (v.isDouble())
        {
            const double d = v;
            return std::isfinite (d) && juce::exactlyEqual (d, std::floor (d)) && std::abs (d) < 9.0e15;
        }
        return false;
    }

    static bool isNumber (const juce::var& v) { return v.isInt() || v.isInt64() || v.isDouble(); }

    bool build (const juce::var& in, const juce::Identifier& type, const juce::String& path, juce::ValueTree& out)
    {
        auto* obj = in.getDynamicObject();
        if (obj == nullptr)
            return fail (path, "expected an object");

        auto* fields = fieldsFor (type);
        jassert (fields != nullptr);
        out = juce::ValueTree (type);
        juce::DynamicObject::Ptr unknown;

        for (auto& prop : obj->getProperties())
        {
            const Field* field = nullptr;
            for (auto& f : *fields)
                if (f.key == prop.name)
                    field = &f;

            const auto here = path + "." + prop.name.toString();
            const auto& v = prop.value;

            if (field == nullptr)
            {
                if (unknown == nullptr)
                    unknown = new juce::DynamicObject();
                unknown->setProperty (prop.name, v.clone());
                continue;
            }

            switch (field->kind)
            {
                case FieldKind::string:
                    if (v.isVoid()) out.setProperty (field->key, juce::var(), nullptr);
                    else if (v.isString()) out.setProperty (field->key, v.toString(), nullptr);
                    else return fail (here, "expected text");
                    break;
                case FieldKind::integer:
                    if (! isWhole (v)) return fail (here, "expected a whole number");
                    out.setProperty (field->key, (juce::int64) v, nullptr);
                    break;
                case FieldKind::boolean:
                    if (! v.isBool()) return fail (here, "expected true or false");
                    out.setProperty (field->key, (bool) v, nullptr);
                    break;
                case FieldKind::number:
                case FieldKind::pan:
                    if (! isNumber (v)) return fail (here, "expected a number");
                    out.setProperty (field->key, (double) v, nullptr);
                    break;
                case FieldKind::level:
                    if (v.isString() && v.toString() == "-inf")
                        out.setProperty (field->key, -std::numeric_limits<double>::infinity(), nullptr);
                    else if (isNumber (v))
                        out.setProperty (field->key, (double) v, nullptr);
                    else
                        return fail (here, "expected decibels or \"-inf\"");
                    break;
                case FieldKind::object:
                    if (v.isVoid()) out.setProperty (field->key, juce::var(), nullptr);
                    else if (v.getDynamicObject() != nullptr) out.setProperty (field->key, v.clone(), nullptr);
                    else return fail (here, "expected an object");
                    break;
                case FieldKind::points:
                {
                    auto* arr = v.getArray();
                    if (arr == nullptr) return fail (here, "expected a list of points");
                    for (auto& pt : *arr)
                    {
                        auto* a = pt.getArray();
                        if (a == nullptr || a->size() < 2) return fail (here, "expected [offset, dB] points");
                        for (auto& x : *a)
                            if (! isNumber (x)) return fail (here, "expected numbers in a point");
                    }
                    out.setProperty (field->key, v.clone(), nullptr);
                    break;
                }
                case FieldKind::list:
                {
                    auto* arr = v.getArray();
                    if (arr == nullptr)
                        return fail (here, "expected a list");
                    juce::ValueTree container (field->key);
                    for (int i = 0; i < arr->size(); ++i)
                    {
                        juce::ValueTree item;
                        if (! build (arr->getReference (i), field->childType, here + "[" + juce::String (i) + "]", item))
                            return false;
                        container.appendChild (item, nullptr);
                    }
                    out.appendChild (container, nullptr);
                    break;
                }
                case FieldKind::child:
                {
                    if (v.isVoid())
                        break;
                    juce::ValueTree item;
                    if (! build (v, field->childType, here, item))
                        return false;
                    out.appendChild (item, nullptr);
                    break;
                }
            }
        }

        if (unknown != nullptr)
            out.setProperty (P::unknownKeys, juce::var (unknown.get()), nullptr);
        return true;
    }
};
} // namespace

juce::String formatDecimal (double v, int decimals)
{
    const double scale = std::pow (10.0, decimals);
    double r = std::round (v * scale) / scale;
    if (juce::exactlyEqual (r, 0.0) || ! std::isfinite (r))
        r = 0.0; // never "-0.0"
    auto s = juce::String (r, decimals);
    if (s.containsChar ('.'))
    {
        s = s.trimCharactersAtEnd ("0");
        if (s.endsWithChar ('.'))
            s << "0";
    }
    else
    {
        s << ".0";
    }
    return s;
}

juce::String write (const juce::ValueTree& song, const juce::String& savedBy)
{
    jassert (song.hasType (NodeType::Song));
    std::vector<std::pair<juce::String, juce::String>> root {
        { "format", quote (formatName) },
        { "formatVersion", juce::String (currentFormatVersion) },
        { "savedBy", quote (savedBy) },
        { "song", node (song, 1) },
    };
    if (auto* unknown = song[P::unknownRootKeys].getDynamicObject())
        for (auto& p : unknown->getProperties())
            root.emplace_back (p.name.toString(), anyVar (p.value, 1, false));

    return object (root, 0) + "\n";
}

ReadResult read (const juce::String& text, const std::vector<MigrationStep>& steps)
{
    ReadResult r;
    juce::var root;
    auto parsed = juce::JSON::parse (text, root);
    if (parsed.failed())
    {
        r.result = juce::Result::fail ("The session file is not valid JSON (" + parsed.getErrorMessage() + ").");
        return r;
    }
    auto* obj = root.getDynamicObject();
    if (obj == nullptr || obj->getProperty ("format").toString() != formatName)
    {
        r.result = juce::Result::fail ("This is not a Campus session file.");
        return r;
    }
    const auto& version = obj->getProperty ("formatVersion");
    if (! Reader::isWhole (version) || (int) version < 1)
    {
        r.result = juce::Result::fail ("The session file has no valid formatVersion.");
        return r;
    }
    r.fileVersion = (int) version;
    r.savedBy = obj->getProperty ("savedBy").toString();

    if (r.fileVersion > currentFormatVersion)
    {
        r.newerThanApp = true; // read what we know, keep the rest, never down-convert
    }
    else if (r.fileVersion < currentFormatVersion)
    {
        auto m = migrate (root, r.fileVersion, currentFormatVersion, steps);
        if (m.failed())
        {
            r.result = m;
            return r;
        }
        obj = root.getDynamicObject();
    }

    Reader reader;
    juce::ValueTree song;
    if (! reader.build (obj->getProperty ("song"), NodeType::Song, "song", song))
    {
        r.result = juce::Result::fail ("The session file is damaged at " + reader.error);
        return r;
    }

    juce::DynamicObject::Ptr unknownRoot;
    for (auto& p : obj->getProperties())
    {
        const auto n = p.name.toString();
        if (n == "format" || n == "formatVersion" || n == "savedBy" || n == "song")
            continue;
        if (unknownRoot == nullptr)
            unknownRoot = new juce::DynamicObject();
        unknownRoot->setProperty (p.name, p.value.clone());
    }
    if (unknownRoot != nullptr)
        song.setProperty (P::unknownRootKeys, juce::var (unknownRoot.get()), nullptr);

    r.song = song;
    return r;
}
} // namespace campus::SessionJson
