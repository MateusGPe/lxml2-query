#include "xpath/XPathFunctions.h"
#include "xpath/XPathContext.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <regex>
#include <unordered_map>

namespace lxml2::xpath
{

namespace
{

std::string requireSingleString(const XdmValue &v)
{
    if (v.empty()) return "";
    if (v.size() > 1) throw lxml2::XPathTypeException("Expected single string item", "XPTY0004");
    return v[0].stringValue();
}

XdmAtomicValue requireSingleAtom(const XdmValue &v)
{
    auto atoms = v.atomize();
    if (atoms.size() != 1) throw lxml2::XPathTypeException("Expected single atomic value", "XPTY0004");
    return atoms[0];
}

NodeHandle requireSingleNode(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isNode())
    {
        throw lxml2::XPathTypeException("Expected single node", "XPTY0004");
    }
    return v[0].asNode();
}

NodeHandle contextNodeOrThrow(XPathContext &ctx)
{
    if (!ctx.contextItem().has_value() || !ctx.contextItem()->isNode())
    {
        throw lxml2::XPathException("Context item is not a node", "XPDY0002");
    }
    return ctx.contextItem()->asNode();
}

using BuiltinImpl = XdmValue (*)(const std::vector<XdmValue> &, XPathContext &);

// --- Node & Context ---

XdmValue fnPosition(const std::vector<XdmValue> &, XPathContext &ctx)
{
    return XdmValue::fromInteger(static_cast<int64_t>(ctx.position()));
}

XdmValue fnLast(const std::vector<XdmValue> &, XPathContext &ctx)
{
    return XdmValue::fromInteger(static_cast<int64_t>(ctx.size()));
}

XdmValue fnName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.nodeName() : "");
}

XdmValue fnLocalName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.localName() : "");
}

XdmValue fnNamespaceUri(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.namespaceUri() : "");
}

XdmValue fnRoot(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    if (!n.isValid()) return {};
    xmlDocPtr doc = n.ownerDocument();
    return doc ? XdmValue::fromNode(NodeHandle::fromDoc(doc)) : XdmValue::fromNode(n);
}

XdmValue fnHasChildren(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    if (!n.isValid() || (n.kind != NodeHandle::Kind::Element && n.kind != NodeHandle::Kind::Document))
    {
        return XdmValue::fromBoolean(false);
    }
    return XdmValue::fromBoolean(n.node != nullptr && n.node->children != nullptr);
}

// --- Boolean ---

XdmValue fnTrue(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromBoolean(true); }
XdmValue fnFalse(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromBoolean(false); }
XdmValue fnNot(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(!args[0].effectiveBooleanValue()); }
XdmValue fnBoolean(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(args[0].effectiveBooleanValue()); }

// --- String ---

XdmValue fnString(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    if (args.empty())
    {
        if (!ctx.contextItem().has_value()) throw lxml2::XPathException("Context item absent", "XPDY0002");
        return XdmValue::fromString(ctx.contextItem()->stringValue());
    }
    return XdmValue::fromString(args[0].stringValue());
}

XdmValue fnConcat(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string out;
    for (const auto &a : args)
    {
        out += a.stringValue();
    }
    return XdmValue::fromString(std::move(out));
}

XdmValue fnStringJoin(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string sep = (args.size() > 1) ? requireSingleString(args[1]) : "";
    auto atoms = args[0].atomize();
    std::string out;
    for (std::size_t i = 0; i < atoms.size(); ++i)
    {
        if (i > 0) out += sep;
        out += atoms[i].asString();
    }
    return XdmValue::fromString(std::move(out));
}

XdmValue fnNormalizeSpace(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    std::string s = args.empty() ? fnString({}, ctx).stringValue() : requireSingleString(args[0]);
    return XdmValue::fromString(normalizeHtmlText(s));
}

XdmValue fnUpperCase(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromString(toUpper(requireSingleString(args[0])));
}

XdmValue fnLowerCase(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromString(toLower(requireSingleString(args[0])));
}

XdmValue fnStringLength(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    std::string s = args.empty() ? fnString({}, ctx).stringValue() : requireSingleString(args[0]);
    return XdmValue::fromInteger(static_cast<int64_t>(s.size()));
}

XdmValue fnSubstring(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    int64_t start = static_cast<int64_t>(std::llround(requireSingleAtom(args[1]).asDouble()));
    int64_t zeroStart = start - 1;
    if (args.size() == 2)
    {
        if (zeroStart <= 0) return XdmValue::fromString(s);
        if (static_cast<std::size_t>(zeroStart) >= s.size()) return XdmValue::fromString("");
        return XdmValue::fromString(s.substr(static_cast<std::size_t>(zeroStart)));
    }
    int64_t len = static_cast<int64_t>(std::llround(requireSingleAtom(args[2]).asDouble()));
    int64_t end = zeroStart + len;
    if (end <= 0 || zeroStart >= static_cast<int64_t>(s.size())) return XdmValue::fromString("");
    std::size_t clampedStart = zeroStart < 0 ? 0 : static_cast<std::size_t>(zeroStart);
    std::size_t clampedEnd = end > static_cast<int64_t>(s.size()) ? s.size() : static_cast<std::size_t>(end);
    if (clampedEnd <= clampedStart) return XdmValue::fromString("");
    return XdmValue::fromString(s.substr(clampedStart, clampedEnd - clampedStart));
}

XdmValue fnContains(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromBoolean(requireSingleString(args[0]).find(requireSingleString(args[1])) != std::string::npos);
}

XdmValue fnStartsWith(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string p = requireSingleString(args[1]);
    return XdmValue::fromBoolean(s.size() >= p.size() && s.compare(0, p.size(), p) == 0);
}

XdmValue fnEndsWith(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string p = requireSingleString(args[1]);
    return XdmValue::fromBoolean(s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0);
}

XdmValue fnSubstringBefore(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string sep = requireSingleString(args[1]);
    auto pos = s.find(sep);
    return XdmValue::fromString(pos == std::string::npos ? "" : s.substr(0, pos));
}

XdmValue fnSubstringAfter(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string sep = requireSingleString(args[1]);
    if (sep.empty()) return XdmValue::fromString(s);
    auto pos = s.find(sep);
    return XdmValue::fromString(pos == std::string::npos ? "" : s.substr(pos + sep.size()));
}

XdmValue fnTranslate(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string mapFrom = requireSingleString(args[1]);
    std::string mapTo = requireSingleString(args[2]);
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        auto pos = mapFrom.find(c);
        if (pos == std::string::npos)
        {
            out.push_back(c);
        }
        else if (pos < mapTo.size())
        {
            out.push_back(mapTo[pos]);
        }
    }
    return XdmValue::fromString(std::move(out));
}

XdmValue fnMatches(const std::vector<XdmValue> &args, XPathContext &)
{
    try
    {
        std::regex re(requireSingleString(args[1]));
        return XdmValue::fromBoolean(std::regex_search(requireSingleString(args[0]), re));
    }
    catch (const std::regex_error &e)
    {
        throw lxml2::XPathException(std::string("Invalid regex: ") + e.what(), "FORX0002");
    }
}

XdmValue fnReplace(const std::vector<XdmValue> &args, XPathContext &)
{
    try
    {
        std::regex re(requireSingleString(args[1]));
        return XdmValue::fromString(std::regex_replace(requireSingleString(args[0]), re, requireSingleString(args[2])));
    }
    catch (const std::regex_error &e)
    {
        throw lxml2::XPathException(std::string("Invalid regex: ") + e.what(), "FORX0002");
    }
}

XdmValue fnTokenize(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    if (s.empty()) return {};
    std::string pat = args.size() > 1 ? requireSingleString(args[1]) : "\\s+";
    try
    {
        std::regex re(pat);
        std::sregex_token_iterator it(s.begin(), s.end(), re, -1);
        std::sregex_token_iterator end;
        std::vector<XdmItem> out;
        for (; it != end; ++it)
        {
            out.emplace_back(XdmAtomicValue(it->str()));
        }
        return XdmValue(std::move(out));
    }
    catch (const std::regex_error &e)
    {
        throw lxml2::XPathException(std::string("Invalid regex: ") + e.what(), "FORX0002");
    }
}

// --- Numeric & Aggregate ---

XdmValue fnNumber(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XdmValue v = args.empty() ? fnString({}, ctx) : args[0];
    if (v.empty()) return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
    try
    {
        return XdmValue::fromDouble(requireSingleAtom(v).asDouble());
    }
    catch (...)
    {
        return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
    }
}

XdmValue fnAbs(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    if (a.type() == AtomicType::Integer) return XdmValue::fromInteger(std::abs(a.asInteger()));
    return XdmValue::fromDouble(std::abs(a.asDouble()));
}

XdmValue fnCeiling(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    return XdmValue::fromDouble(std::ceil(requireSingleAtom(args[0]).asDouble()));
}

XdmValue fnFloor(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    return XdmValue::fromDouble(std::floor(requireSingleAtom(args[0]).asDouble()));
}

XdmValue fnRound(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    double d = requireSingleAtom(args[0]).asDouble();
    return XdmValue::fromDouble(std::floor(d + 0.5));
}

XdmValue fnCount(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromInteger(static_cast<int64_t>(args[0].size()));
}

XdmValue fnSum(const std::vector<XdmValue> &args, XPathContext &)
{
    auto atoms = args[0].atomize();
    if (atoms.empty())
    {
        return args.size() > 1 ? args[1] : XdmValue::fromInteger(0);
    }
    double total = 0.0;
    for (const auto &a : atoms)
    {
        total += a.asDouble();
    }
    return XdmValue::fromDouble(total);
}

XdmValue fnAvg(const std::vector<XdmValue> &args, XPathContext &)
{
    auto atoms = args[0].atomize();
    if (atoms.empty()) return {};
    double total = 0.0;
    for (const auto &a : atoms) total += a.asDouble();
    return XdmValue::fromDouble(total / static_cast<double>(atoms.size()));
}

XdmValue fnMinMax(const std::vector<XdmValue> &args, bool isMax)
{
    auto atoms = args[0].atomize();
    if (atoms.empty()) return {};
    double best = atoms[0].asDouble();
    for (std::size_t i = 1; i < atoms.size(); ++i)
    {
        double cur = atoms[i].asDouble();
        if (isMax ? (cur > best) : (cur < best)) best = cur;
    }
    return XdmValue::fromDouble(best);
}

XdmValue fnMin(const std::vector<XdmValue> &args, XPathContext &) { return fnMinMax(args, false); }
XdmValue fnMax(const std::vector<XdmValue> &args, XPathContext &) { return fnMinMax(args, true); }

// --- Sequence ---

XdmValue fnEmpty(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(args[0].empty()); }
XdmValue fnExists(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(!args[0].empty()); }
XdmValue fnHead(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue(args[0][0]); }

XdmValue fnTail(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() <= 1) return {};
    std::vector<XdmItem> out(args[0].items().begin() + 1, args[0].items().end());
    return XdmValue(std::move(out));
}

XdmValue fnReverse(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmItem> out = args[0].items();
    std::reverse(out.begin(), out.end());
    return XdmValue(std::move(out));
}

XdmValue fnDistinctValues(const std::vector<XdmValue> &args, XPathContext &)
{
    auto atoms = args[0].atomize();
    std::vector<XdmItem> out;
    for (const auto &a : atoms)
    {
        bool seen = false;
        for (const auto &existing : out)
        {
            if (existing.asAtomic() == a) { seen = true; break; }
        }
        if (!seen) out.emplace_back(a);
    }
    return XdmValue(std::move(out));
}

XdmValue fnData(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XdmValue v = args.empty() ? XdmValue(*ctx.contextItem()) : args[0];
    auto atoms = v.atomize();
    std::vector<XdmItem> out;
    out.reserve(atoms.size());
    for (auto &a : atoms) out.emplace_back(std::move(a));
    return XdmValue(std::move(out));
}

XdmValue fnExactlyOne(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() != 1) throw lxml2::XPathTypeException("fn:exactly-one called with sequence of length != 1", "FORG0005");
    return args[0];
}

XdmValue fnZeroOrOne(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() > 1) throw lxml2::XPathTypeException("fn:zero-or-one called with sequence of length > 1", "FORG0003");
    return args[0];
}

XdmValue fnOneOrMore(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) throw lxml2::XPathTypeException("fn:one-or-more called with empty sequence", "FORG0004");
    return args[0];
}

XdmValue fnError(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string msg = args.size() > 1 ? args[1].stringValue() : "XPath fn:error() raised";
    throw lxml2::XPathException(msg, "FOER0000");
}

// --- Higher-Order ---

XdmValue fnForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = args[1].size() == 1 && args[1][0].isFunction() ? args[1][0].asFunction()
                                                            : throw lxml2::XPathTypeException("Expected function item", "XPTY0004");
    XdmValue out;
    for (const auto &item : args[0].items())
    {
        out.append(fn->call({XdmValue(item)}, ctx));
    }
    return out;
}

XdmValue fnFilter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = args[1].size() == 1 && args[1][0].isFunction() ? args[1][0].asFunction()
                                                            : throw lxml2::XPathTypeException("Expected function item", "XPTY0004");
    XdmValue out;
    for (const auto &item : args[0].items())
    {
        if (fn->call({XdmValue(item)}, ctx).effectiveBooleanValue())
        {
            out.append(item);
        }
    }
    return out;
}

XdmValue fnFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = args[2].size() == 1 && args[2][0].isFunction() ? args[2][0].asFunction()
                                                            : throw lxml2::XPathTypeException("Expected function item", "XPTY0004");
    XdmValue acc = args[1];
    for (const auto &item : args[0].items())
    {
        acc = fn->call({acc, XdmValue(item)}, ctx);
    }
    return acc;
}

// --- Map & Array ---

std::shared_ptr<const XdmMap> requireMap(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isMap()) throw lxml2::XPathTypeException("Expected map(*)", "XPTY0004");
    return v[0].asMap();
}

std::shared_ptr<const XdmArray> requireArray(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isArray()) throw lxml2::XPathTypeException("Expected array(*)", "XPTY0004");
    return v[0].asArray();
}

XdmValue mapSize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireMap(args[0])->size())); }
XdmValue mapKeys(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->keys(); }
XdmValue mapContains(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(requireMap(args[0])->contains(requireSingleAtom(args[1]))); }
XdmValue mapGet(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->get(requireSingleAtom(args[1])).value_or(XdmValue{}); }

XdmValue mapPut(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    auto entries = m->entries();
    entries.emplace_back(requireSingleAtom(args[1]), args[2]);
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapRemove(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    auto keys = args[1].atomize();
    std::vector<XdmMap::Entry> entries;
    for (const auto &e : m->entries())
    {
        if (std::find(keys.begin(), keys.end(), e.first) == keys.end())
        {
            entries.push_back(e);
        }
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue arraySize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireArray(args[0])->size())); }

XdmValue arrayGet(const std::vector<XdmValue> &args, XPathContext &)
{
    int64_t idx = requireSingleAtom(args[1]).asInteger();
    if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    return requireArray(args[0])->get(static_cast<std::size_t>(idx));
}

XdmValue arrayAppend(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    members.push_back(args[1]);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

void flattenArrayInto(const XdmValue &v, XdmValue &out)
{
    for (const auto &it : v.items())
    {
        if (it.isArray())
        {
            for (const auto &m : it.asArray()->members())
            {
                flattenArrayInto(m, out);
            }
        }
        else
        {
            out.append(it);
        }
    }
}

XdmValue arrayFlatten(const std::vector<XdmValue> &args, XPathContext &)
{
    XdmValue out;
    flattenArrayInto(args[0], out);
    return out;
}

// --- xs:* Constructors ---

XdmValue xsString(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue::fromString(requireSingleAtom(args[0]).asString()); }
XdmValue xsInteger(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue::fromInteger(requireSingleAtom(args[0]).asInteger()); }
XdmValue xsDouble(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue::fromDouble(requireSingleAtom(args[0]).asDouble()); }
XdmValue xsBoolean(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue::fromBoolean(requireSingleAtom(args[0]).asBoolean()); }

} // namespace

std::shared_ptr<const XdmFunction> findBuiltinFunction(std::string_view name, std::size_t arity)
{
    if (name.size() > 3 && name.substr(0, 3) == "fn:")
    {
        name = name.substr(3);
    }

    if (name == "concat" && arity >= 2)
    {
        return std::make_shared<XdmFunction>(std::string(name), arity, fnConcat);
    }

    struct Entry
    {
        std::string_view name;
        std::size_t arity;
        BuiltinImpl fn;
    };

    static const Entry table[] = {
        {"position", 0, fnPosition},
        {"last", 0, fnLast},
        {"name", 0, fnName},
        {"name", 1, fnName},
        {"local-name", 0, fnLocalName},
        {"local-name", 1, fnLocalName},
        {"namespace-uri", 0, fnNamespaceUri},
        {"namespace-uri", 1, fnNamespaceUri},
        {"root", 0, fnRoot},
        {"root", 1, fnRoot},
        {"has-children", 0, fnHasChildren},
        {"has-children", 1, fnHasChildren},
        {"true", 0, fnTrue},
        {"false", 0, fnFalse},
        {"not", 1, fnNot},
        {"boolean", 1, fnBoolean},
        {"string", 0, fnString},
        {"string", 1, fnString},
        {"string-join", 1, fnStringJoin},
        {"string-join", 2, fnStringJoin},
        {"normalize-space", 0, fnNormalizeSpace},
        {"normalize-space", 1, fnNormalizeSpace},
        {"upper-case", 1, fnUpperCase},
        {"lower-case", 1, fnLowerCase},
        {"string-length", 0, fnStringLength},
        {"string-length", 1, fnStringLength},
        {"substring", 2, fnSubstring},
        {"substring", 3, fnSubstring},
        {"contains", 2, fnContains},
        {"starts-with", 2, fnStartsWith},
        {"ends-with", 2, fnEndsWith},
        {"substring-before", 2, fnSubstringBefore},
        {"substring-after", 2, fnSubstringAfter},
        {"translate", 3, fnTranslate},
        {"matches", 2, fnMatches},
        {"replace", 3, fnReplace},
        {"tokenize", 1, fnTokenize},
        {"tokenize", 2, fnTokenize},
        {"number", 0, fnNumber},
        {"number", 1, fnNumber},
        {"abs", 1, fnAbs},
        {"ceiling", 1, fnCeiling},
        {"floor", 1, fnFloor},
        {"round", 1, fnRound},
        {"count", 1, fnCount},
        {"sum", 1, fnSum},
        {"sum", 2, fnSum},
        {"avg", 1, fnAvg},
        {"min", 1, fnMin},
        {"max", 1, fnMax},
        {"empty", 1, fnEmpty},
        {"exists", 1, fnExists},
        {"head", 1, fnHead},
        {"tail", 1, fnTail},
        {"reverse", 1, fnReverse},
        {"distinct-values", 1, fnDistinctValues},
        {"data", 0, fnData},
        {"data", 1, fnData},
        {"exactly-one", 1, fnExactlyOne},
        {"zero-or-one", 1, fnZeroOrOne},
        {"one-or-more", 1, fnOneOrMore},
        {"error", 0, fnError},
        {"error", 1, fnError},
        {"error", 2, fnError},
        {"for-each", 2, fnForEach},
        {"filter", 2, fnFilter},
        {"fold-left", 3, fnFoldLeft},
        {"map:size", 1, mapSize},
        {"map:keys", 1, mapKeys},
        {"map:contains", 2, mapContains},
        {"map:get", 2, mapGet},
        {"map:put", 3, mapPut},
        {"map:remove", 2, mapRemove},
        {"array:size", 1, arraySize},
        {"array:get", 2, arrayGet},
        {"array:append", 2, arrayAppend},
        {"array:flatten", 1, arrayFlatten},
        {"xs:string", 1, xsString},
        {"xs:integer", 1, xsInteger},
        {"xs:double", 1, xsDouble},
        {"xs:boolean", 1, xsBoolean}};

    for (const auto &e : table)
    {
        if (e.name == name && e.arity == arity)
        {
            return std::make_shared<XdmFunction>(std::string(name), arity, e.fn);
        }
    }
    return nullptr;
}

} // namespace lxml2::xpath
