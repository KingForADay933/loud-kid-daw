// LKA Campus undo journal. AGPLv3.
#include "UndoJournal.h"
#include "SongFolder.h"
#include <cmath>

namespace campus::journal
{
namespace
{
const juce::Identifier idKey { "id" };

juce::ValueTree nthOfType (const juce::ValueTree& parent, const juce::Identifier& type, int n)
{
    int seen = 0;
    for (int i = 0; i < parent.getNumChildren(); ++i)
    {
        auto c = parent.getChild (i);
        if (c.hasType (type) && seen++ == n) return c;
    }
    return {};
}

/** Where a child of `type` that is `rel`-th among its type goes: before the one now in that place,
    else just after the last of its type, else at the end. */
int insertIndexFor (const juce::ValueTree& parent, const juce::Identifier& type, int rel)
{
    int seen = 0, lastOfType = -1;
    for (int i = 0; i < parent.getNumChildren(); ++i)
    {
        if (! parent.getChild (i).hasType (type)) continue;
        if (seen++ == rel) return i;
        lastOfType = i;
    }
    return lastOfType >= 0 ? lastOfType + 1 : parent.getNumChildren();
}

// ---- Values as JSON (numbers that JSON can't hold, binary data and objects survive) ----------

juce::var encode (const juce::var& v)
{
    if (v.isDouble() && ! std::isfinite ((double) v))
    {
        auto* o = new juce::DynamicObject();
        const double d = v;
        o->setProperty ("$num", std::isnan (d) ? "nan" : (d > 0 ? "inf" : "-inf"));
        return juce::var (o);
    }
    if (v.isBinaryData())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("$b64", v.getBinaryData()->toBase64Encoding());
        return juce::var (o);
    }
    if (auto* a = v.getArray())
    {
        juce::Array<juce::var> out;
        for (auto& e : *a) out.add (encode (e));
        return out;
    }
    if (auto* obj = v.getDynamicObject())
    {
        auto* inner = new juce::DynamicObject();
        for (auto& p : obj->getProperties()) inner->setProperty (p.name, encode (p.value));
        auto* o = new juce::DynamicObject();
        o->setProperty ("$obj", juce::var (inner));
        return juce::var (o);
    }
    return v;
}

juce::var decode (const juce::var& v)
{
    if (auto* a = v.getArray())
    {
        juce::Array<juce::var> out;
        for (auto& e : *a) out.add (decode (e));
        return out;
    }
    if (auto* o = v.getDynamicObject())
    {
        if (o->hasProperty ("$num"))
        {
            const auto s = o->getProperty ("$num").toString();
            return s == "nan" ? std::numeric_limits<double>::quiet_NaN()
                              : (s == "inf" ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity());
        }
        if (o->hasProperty ("$b64"))
        {
            juce::MemoryBlock mb;
            mb.fromBase64Encoding (o->getProperty ("$b64").toString());
            return juce::var (mb);
        }
        auto* out = new juce::DynamicObject();
        if (auto* inner = o->getProperty ("$obj").getDynamicObject())
            for (auto& p : inner->getProperties()) out->setProperty (p.name, decode (p.value));
        return juce::var (out);
    }
    return v;
}

juce::var encodeTree (const juce::ValueTree& t)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("t", t.getType().toString());
    juce::Array<juce::var> props, children;
    for (int i = 0; i < t.getNumProperties(); ++i)
    {
        const auto name = t.getPropertyName (i);
        props.add (juce::Array<juce::var> { name.toString(), encode (t[name]) });
    }
    for (int i = 0; i < t.getNumChildren(); ++i) children.add (encodeTree (t.getChild (i)));
    o->setProperty ("p", props);
    o->setProperty ("c", children);
    return juce::var (o);
}

juce::ValueTree decodeTree (const juce::var& v)
{
    const auto type = v.getProperty ("t", {}).toString();
    if (type.isEmpty()) return {};
    juce::ValueTree t { juce::Identifier (type) };
    if (auto* props = v.getProperty ("p", {}).getArray())
        for (auto& p : *props)
            if (auto* pair = p.getArray(); pair != nullptr && pair->size() == 2 && (*pair)[0].toString().isNotEmpty())
                t.setProperty (juce::Identifier ((*pair)[0].toString()), decode ((*pair)[1]), nullptr);
    if (auto* children = v.getProperty ("c", {}).getArray())
        for (auto& c : *children)
        {
            auto child = decodeTree (c);
            if (! child.isValid()) return {};
            t.appendChild (child, nullptr);
        }
    return t;
}

juce::var encodePath (const Path& path)
{
    juce::Array<juce::var> out;
    for (auto& e : path)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("t", e.type.toString());
        if (e.id.isNotEmpty()) o->setProperty ("id", e.id);
        else o->setProperty ("i", e.index);
        out.add (juce::var (o));
    }
    return out;
}

bool decodePath (const juce::var& v, Path& path)
{
    auto* a = v.getArray();
    if (a == nullptr) return false;
    for (auto& e : *a)
    {
        const auto type = e.getProperty ("t", {}).toString();
        if (type.isEmpty()) return false;
        path.push_back ({ juce::Identifier (type), e.getProperty ("id", {}).toString(), (int) e.getProperty ("i", 0) });
    }
    return true;
}

const char* kindName (Op::Kind k)
{
    switch (k)
    {
        case Op::Kind::set:    return "set";
        case Op::Kind::add:    return "add";
        case Op::Kind::remove: return "remove";
        case Op::Kind::move:   return "move";
    }
    return "set";
}

/** Is the property as expected? An absent property and a void one count as the same. */
bool holds (const juce::ValueTree& node, const juce::Identifier& name, bool present, const juce::var& value)
{
    const bool has = node.hasProperty (name) && ! node[name].isVoid();
    const bool want = present && ! value.isVoid();
    if (has != want) return false;
    return ! has || sameValue (node[name], value);
}

bool sameTree (const juce::ValueTree& a, const juce::ValueTree& b)
{
    // Runtime-only keys ("__missing", "__vst3State") are not part of the song's saved state.
    const auto runtime = [] (const juce::Identifier& n) { return n.toString().startsWith ("__"); };
    if (a.getType() != b.getType() || a.getNumChildren() != b.getNumChildren()) return false;
    for (int i = 0; i < a.getNumProperties(); ++i)
        if (const auto n = a.getPropertyName (i); ! runtime (n) && ! holds (b, n, true, a[n])) return false;
    for (int i = 0; i < b.getNumProperties(); ++i)
        if (const auto n = b.getPropertyName (i); ! runtime (n) && ! holds (a, n, true, b[n])) return false;
    // Children by type, as the session file groups them.
    for (int i = 0; i < a.getNumChildren(); ++i)
    {
        const auto c = a.getChild (i);
        if (! sameTree (c, nthOfType (b, c.getType(), indexAmongType (a, i)))) return false;
    }
    return true;
}

bool applyOp (const juce::ValueTree& root, const Op& op, bool forward, bool check)
{
    auto at = resolve (root, op.at);
    if (! at.isValid()) return false;
    switch (op.kind)
    {
        case Op::Kind::set:
        {
            const bool wasThere = forward ? op.hadBefore : op.hasAfter;
            const auto& was = forward ? op.before : op.after;
            if (check && ! holds (at, op.name, wasThere, was)) return false;
            const bool put = forward ? op.hasAfter : op.hadBefore;
            if (put) at.setProperty (op.name, forward ? op.after : op.before, nullptr);
            else at.removeProperty (op.name, nullptr);
            return true;
        }
        case Op::Kind::add:
        case Op::Kind::remove:
        {
            const bool insert = (op.kind == Op::Kind::add) == forward;
            const auto type = op.node.getType();
            if (insert)
            {
                at.addChild (op.node.createCopy(), insertIndexFor (at, type, op.index), nullptr);
                return true;
            }
            auto child = nthOfType (at, type, op.index);
            if (! child.isValid()) return false;
            if (check && ! sameTree (child, op.node)) return false;
            at.removeChild (child, nullptr);
            return true;
        }
        case Op::Kind::move:
        {
            const int from = forward ? op.index : op.index2, to = forward ? op.index2 : op.index;
            auto child = nthOfType (at, op.type, from);
            if (! child.isValid()) return false;
            at.removeChild (child, nullptr);
            at.addChild (child, insertIndexFor (at, op.type, to), nullptr);
            return true;
        }
    }
    return false;
}
} // namespace

// ---- Paths ---------------------------------------------------------------------------------------

int indexAmongType (const juce::ValueTree& parent, int childIndex)
{
    const auto type = parent.getChild (childIndex).getType();
    int n = 0;
    for (int i = 0; i < childIndex && i < parent.getNumChildren(); ++i)
        if (parent.getChild (i).hasType (type)) ++n;
    return n;
}

int indexAmongType (const juce::ValueTree& parent, const juce::ValueTree& child)
{
    const int i = parent.indexOf (child);
    return i < 0 ? 0 : indexAmongType (parent, i);
}

Path pathOf (const juce::ValueTree& root, juce::ValueTree node)
{
    Path out;
    while (node.isValid() && node != root)
    {
        auto parent = node.getParent();
        if (! parent.isValid()) return {};
        PathElem e { node.getType(), node[idKey].toString(), 0 };
        if (e.id.isEmpty()) e.index = indexAmongType (parent, node);
        out.push_back (e);
        node = parent;
    }
    std::reverse (out.begin(), out.end());
    return out;
}

juce::ValueTree resolve (const juce::ValueTree& root, const Path& path)
{
    auto node = root;
    for (auto& e : path)
    {
        if (e.id.isNotEmpty())
        {
            juce::ValueTree found;
            for (int i = 0; i < node.getNumChildren() && ! found.isValid(); ++i)
                if (auto c = node.getChild (i); c.hasType (e.type) && c[idKey].toString() == e.id) found = c;
            node = found;
        }
        else
        {
            node = nthOfType (node, e.type, e.index);
        }
        if (! node.isValid()) return {};
    }
    return node;
}

bool apply (const juce::ValueTree& root, const Step& step, bool forward, bool check)
{
    if (forward)
    {
        for (auto& op : step.ops)
            if (! applyOp (root, op, true, check)) return false;
    }
    else
    {
        for (auto it = step.ops.rbegin(); it != step.ops.rend(); ++it)
            if (! applyOp (root, *it, false, check)) return false;
    }
    return true;
}

bool sameValue (const juce::var& a, const juce::var& b)
{
    if (a.isVoid() || b.isVoid()) return a.isVoid() && b.isVoid();
    if (a.isBinaryData() || b.isBinaryData())
        return a.isBinaryData() && b.isBinaryData() && *a.getBinaryData() == *b.getBinaryData();
    if (a.isArray() || a.isObject() || b.isArray() || b.isObject())
        return juce::JSON::toString (encode (a), true) == juce::JSON::toString (encode (b), true);
    const auto numeric = [] (const juce::var& v) { return v.isInt() || v.isInt64() || v.isDouble() || v.isBool(); };
    if (numeric (a) && numeric (b))
    {
        const double x = a, y = b;
        if (std::isnan (x) || std::isnan (y)) return std::isnan (x) && std::isnan (y);
        return juce::exactlyEqual (x, y) || std::abs (x - y) <= 1.0e-9 * juce::jmax (1.0, std::abs (x));
    }
    return a.toString() == b.toString();
}

// ---- JSON and the file ---------------------------------------------------------------------------

juce::var toJson (const std::vector<Step>& steps)
{
    juce::Array<juce::var> out;
    for (auto& s : steps)
    {
        juce::Array<juce::var> ops;
        for (auto& op : s.ops)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("k", kindName (op.kind));
            o->setProperty ("at", encodePath (op.at));
            switch (op.kind)
            {
                case Op::Kind::set:
                    o->setProperty ("n", op.name.toString());
                    if (op.hadBefore) o->setProperty ("b", encode (op.before));
                    if (op.hasAfter) o->setProperty ("a", encode (op.after));
                    break;
                case Op::Kind::add:
                case Op::Kind::remove:
                    o->setProperty ("i", op.index);
                    o->setProperty ("node", encodeTree (op.node));
                    break;
                case Op::Kind::move:
                    o->setProperty ("t", op.type.toString());
                    o->setProperty ("i", op.index);
                    o->setProperty ("to", op.index2);
                    break;
            }
            ops.add (juce::var (o));
        }
        auto* so = new juce::DynamicObject();
        so->setProperty ("name", s.name);
        so->setProperty ("ops", ops);
        out.add (juce::var (so));
    }
    return out;
}

bool fromJson (const juce::var& v, std::vector<Step>& steps)
{
    auto* a = v.getArray();
    if (a == nullptr) return false;
    for (auto& sv : *a)
    {
        Step s;
        s.name = sv.getProperty ("name", {}).toString();
        auto* ops = sv.getProperty ("ops", {}).getArray();
        if (ops == nullptr) return false;
        for (auto& ov : *ops)
        {
            Op op;
            const auto k = ov.getProperty ("k", {}).toString();
            if (! decodePath (ov.getProperty ("at", {}), op.at)) return false;
            if (k == "set")
            {
                op.kind = Op::Kind::set;
                const auto n = ov.getProperty ("n", {}).toString();
                if (n.isEmpty()) return false;
                op.name = juce::Identifier (n);
                op.hadBefore = ov.getDynamicObject()->hasProperty ("b");
                op.hasAfter = ov.getDynamicObject()->hasProperty ("a");
                op.before = decode (ov.getProperty ("b", {}));
                op.after = decode (ov.getProperty ("a", {}));
            }
            else if (k == "add" || k == "remove")
            {
                op.kind = k == "add" ? Op::Kind::add : Op::Kind::remove;
                op.index = ov.getProperty ("i", 0);
                op.node = decodeTree (ov.getProperty ("node", {}));
                if (! op.node.isValid()) return false;
            }
            else if (k == "move")
            {
                op.kind = Op::Kind::move;
                const auto t = ov.getProperty ("t", {}).toString();
                if (t.isEmpty()) return false;
                op.type = juce::Identifier (t);
                op.index = ov.getProperty ("i", 0);
                op.index2 = ov.getProperty ("to", 0);
            }
            else return false;
            s.ops.push_back (std::move (op));
        }
        steps.push_back (std::move (s));
    }
    return true;
}

juce::Result writeFile (const juce::File& file, const std::vector<Step>& steps, const juce::String& forFileHash)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", "campus-undo-journal");
    root->setProperty ("version", 1);
    root->setProperty ("forFile", forFileHash);
    root->setProperty ("steps", toJson (steps));
    const auto text = juce::JSON::toString (juce::var (root), true);

    juce::MemoryOutputStream mo;
    {
        juce::GZIPCompressorOutputStream gz (mo, 6);
        gz.writeString (text);
    }
    if (! file.getParentDirectory().createDirectory())
        return juce::Result::fail ("Could not make the Undo folder.");
    return writeFileAtomically (file, mo.getMemoryBlock());
}

juce::Result readFile (const juce::File& file, std::vector<Step>& steps, juce::String& forFileHash)
{
    steps.clear();
    juce::FileInputStream in (file);
    if (! in.openedOk()) return juce::Result::fail ("No undo journal.");
    juce::GZIPDecompressorInputStream gz (&in, false);
    const auto text = gz.readString();
    const auto v = juce::JSON::parse (text);
    if (v.getProperty ("format", {}).toString() != "campus-undo-journal" || (int) v.getProperty ("version", 0) != 1)
        return juce::Result::fail ("Not an undo journal Campus understands.");
    forFileHash = v.getProperty ("forFile", {}).toString();
    if (! fromJson (v.getProperty ("steps", {}), steps))
    {
        steps.clear();
        return juce::Result::fail ("The undo journal is damaged.");
    }
    return juce::Result::ok();
}
} // namespace campus::journal
