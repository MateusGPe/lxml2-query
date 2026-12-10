#include "xpath/detail/XPathFunctionsInternal.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace lxml2::xpath::detail
{
// --- math:* ---

XdmValue mathPi(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromDouble(3.14159265358979323846); }
XdmValue mathExp(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::exp(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathExp10(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::pow(10.0, requireSingleAtom(a[0]).asDouble())); }
XdmValue mathLog(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::log(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathLog10(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::log10(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathSqrt(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::sqrt(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathSin(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::sin(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathCos(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::cos(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathTan(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::tan(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAsin(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::asin(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAcos(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::acos(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAtan(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::atan(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathPow(const std::vector<XdmValue> &a, XPathContext &)
{
    if (a[0].empty()) return {};
    return XdmValue::fromDouble(std::pow(requireSingleAtom(a[0]).asDouble(), requireSingleAtom(a[1]).asDouble()));
}
XdmValue mathAtan2(const std::vector<XdmValue> &a, XPathContext &)
{
    return XdmValue::fromDouble(std::atan2(requireSingleAtom(a[0]).asDouble(), requireSingleAtom(a[1]).asDouble()));
}


// --- map:* ---

XdmValue mapSize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireMap(args[0])->size())); }
XdmValue mapKeys(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->keys(); }
XdmValue mapContains(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(requireMap(args[0])->contains(requireSingleAtom(args[1]))); }
XdmValue mapGet(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->get(requireSingleAtom(args[1])).value_or(XdmValue{}); }

XdmValue mapEntry(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmMap::Entry> entries;
    entries.emplace_back(requireSingleAtom(args[0]), args[1]);
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapPut(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    XdmAtomicValue key = requireSingleAtom(args[1]);
    std::vector<XdmMap::Entry> entries;
    for (const auto &e : m->entries())
    {
        if (!e.first.sameKey(key)) entries.push_back(e);
    }
    entries.emplace_back(std::move(key), args[2]);
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapRemove(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    auto keys = args[1].atomize();
    std::vector<XdmMap::Entry> entries;
    for (const auto &e : m->entries())
    {
        bool drop = false;
        for (const auto &k : keys)
        {
            if (e.first.sameKey(k)) { drop = true; break; }
        }
        if (!drop) entries.push_back(e);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapMerge(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string policy = "use-first";
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto dup = opts->get(XdmAtomicValue("duplicates")))
        {
            policy = requireSingleString(*dup);
            if (policy != "use-first" && policy != "use-any" && policy != "use-last" &&
                policy != "combine" && policy != "reject")
            {
                throw lxml2::XPathException("Invalid 'duplicates' option in map:merge: " + policy, "FOJS0005");
            }
        }
    }
    std::vector<XdmMap::Entry> merged;
    for (const auto &it : args[0].items())
    {
        if (!it.isMap()) throw lxml2::XPathTypeException("map:merge requires sequence of maps", "XPTY0004");
        for (const auto &entry : it.asMap()->entries())
        {
            const auto &k = entry.first;
            const auto &v = entry.second;
            auto existing = std::find_if(merged.begin(), merged.end(), [&k](const XdmMap::Entry &e) { return e.first.sameKey(k); });
            if (existing == merged.end())
            {
                merged.emplace_back(k, v);
            }
            else if (policy == "reject")
            {
                throw lxml2::XPathException("Duplicate key in map:merge", "FOJS0003");
            }
            else if (policy == "use-last" || policy == "use-any")
            {
                existing->second = v;
            }
            else if (policy == "combine")
            {
                existing->second.append(v);
            }
        }
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(merged))));
}

XdmValue mapForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto m = requireMap(args[0]);
    auto fn = requireFunction(args[1]);
    XdmValue out;
    for (const auto &[k, v] : m->entries())
    {
        out.append(fn->call({XdmValue(XdmItem(k)), v}, ctx));
    }
    return out;
}

static void mapFindRec(const XdmValue &v, const XdmAtomicValue &key, std::vector<XdmValue> &out)
{
    for (const auto &it : v.items())
    {
        if (it.isMap())
        {
            if (auto found = it.asMap()->get(key)) out.push_back(*found);
            for (const auto &e : it.asMap()->entries()) mapFindRec(e.second, key, out);
        }
        else if (it.isArray())
        {
            for (const auto &m : it.asArray()->members()) mapFindRec(m, key, out);
        }
    }
}

XdmValue mapFind(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmValue> found;
    mapFindRec(args[0], requireSingleAtom(args[1]), found);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(found))));
}

// --- array:* ---

XdmValue arraySize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireArray(args[0])->size())); }

XdmValue arrayGet(const std::vector<XdmValue> &args, XPathContext &)
{
    int64_t idx = requireSingleAtom(args[1]).asInteger();
    if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    return requireArray(args[0])->get(static_cast<std::size_t>(idx));
}

XdmValue arrayPut(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    int64_t idx = requireSingleAtom(args[1]).asInteger();
    if (idx < 1 || static_cast<std::size_t>(idx) > members.size()) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    members[static_cast<std::size_t>(idx - 1)] = args[2];
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayAppend(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    members.push_back(args[1]);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arraySubarray(const std::vector<XdmValue> &args, XPathContext &)
{
    const auto &members = requireArray(args[0])->members();
    int64_t start = requireSingleAtom(args[1]).asInteger();
    if (start < 1 || static_cast<std::size_t>(start) > members.size() + 1)
    {
        throw lxml2::XPathException("array:subarray start out of bounds", "FOAY0001");
    }
    std::size_t zeroStart = static_cast<std::size_t>(start - 1);
    std::size_t len = members.size() - zeroStart;
    if (args.size() > 2)
    {
        int64_t reqLen = requireSingleAtom(args[2]).asInteger();
        if (reqLen < 0) throw lxml2::XPathException("array:subarray negative length", "FOAY0002");
        if (zeroStart + static_cast<std::size_t>(reqLen) > members.size())
        {
            throw lxml2::XPathException("array:subarray length out of bounds", "FOAY0001");
        }
        len = static_cast<std::size_t>(reqLen);
    }
    using Diff = std::vector<XdmValue>::difference_type;
    std::vector<XdmValue> sub(
        members.begin() + static_cast<Diff>(zeroStart),
        members.begin() + static_cast<Diff>(zeroStart + len));
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(sub))));
}

XdmValue arrayRemove(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    std::vector<std::size_t> toRemove;
    for (const auto &a : args[1].atomize())
    {
        int64_t idx = a.asInteger();
        if (idx < 1 || static_cast<std::size_t>(idx) > members.size()) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
        toRemove.push_back(static_cast<std::size_t>(idx - 1));
    }
    std::vector<XdmValue> out;
    for (std::size_t i = 0; i < members.size(); ++i)
    {
        if (std::find(toRemove.begin(), toRemove.end(), i) == toRemove.end()) out.push_back(members[i]);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayInsertBefore(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    int64_t pos = requireSingleAtom(args[1]).asInteger();
    if (pos < 1 || static_cast<std::size_t>(pos) > members.size() + 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    members.insert(members.begin() + static_cast<std::ptrdiff_t>(pos - 1), args[2]);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayHead(const std::vector<XdmValue> &args, XPathContext &)
{
    auto arr = requireArray(args[0]);
    if (arr->size() == 0) throw lxml2::XPathException("array:head on empty array", "FOAY0001");
    return arr->get(1);
}

XdmValue arrayTail(const std::vector<XdmValue> &args, XPathContext &)
{
    const auto &members = requireArray(args[0])->members();
    if (members.empty()) throw lxml2::XPathException("array:tail on empty array", "FOAY0001");
    std::vector<XdmValue> sub(members.begin() + 1, members.end());
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(sub))));
}

XdmValue arrayReverse(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    std::reverse(members.begin(), members.end());
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayJoin(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmValue> out;
    for (const auto &it : args[0].items())
    {
        if (!it.isArray()) throw lxml2::XPathTypeException("array:join requires sequence of arrays", "XPTY0004");
        const auto &m = it.asArray()->members();
        out.insert(out.end(), m.begin(), m.end());
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

static void flattenArrayInto(const XdmValue &v, XdmValue &out)
{
    for (const auto &it : v.items())
    {
        if (it.isArray())
        {
            for (const auto &m : it.asArray()->members()) flattenArrayInto(m, out);
        }
        else out.append(it);
    }
}

XdmValue arrayFlatten(const std::vector<XdmValue> &args, XPathContext &)
{
    XdmValue out;
    flattenArrayInto(args[0], out);
    return out;
}

XdmValue arrayFilter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[1]);
    std::vector<XdmValue> out;
    for (const auto &m : arr->members())
    {
        if (fn->call({m}, ctx).effectiveBooleanValue()) out.push_back(m);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    for (const auto &m : arr->members()) acc = fn->call({acc, m}, ctx);
    return acc;
}

XdmValue arrayFoldRight(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    const auto &members = arr->members();
    for (auto it = members.rbegin(); it != members.rend(); ++it) acc = fn->call({*it, acc}, ctx);
    return acc;
}

XdmValue arrayForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[1]);
    std::vector<XdmValue> out;
    out.reserve(arr->size());
    for (const auto &m : arr->members()) out.push_back(fn->call({m}, ctx));
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayForEachPair(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto a1 = requireArray(args[0]);
    auto a2 = requireArray(args[1]);
    auto fn = requireFunction(args[2]);
    std::size_t n = std::min(a1->size(), a2->size());
    std::vector<XdmValue> out;
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        out.push_back(fn->call({a1->members()[i], a2->members()[i]}, ctx));
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arraySort(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    XPathCollation col = (args.size() > 1 && !args[1].empty())
                             ? XPathCollation::fromUri(requireSingleString(args[1]))
                             : XPathCollation::fromUri(ctx.defaultCollation());
    std::shared_ptr<const XdmFunction> keyFn = (args.size() > 2) ? requireFunction(args[2]) : nullptr;

    struct Entry { XdmValue val; std::vector<XdmAtomicValue> key; };
    std::vector<Entry> entries;
    entries.reserve(arr->size());
    for (const auto &m : arr->members())
    {
        XdmValue kv = keyFn ? keyFn->call({m}, ctx) : m;
        entries.push_back({m, kv.atomize()});
    }
    std::stable_sort(entries.begin(), entries.end(), [&col](const Entry &a, const Entry &b) {
        return compareSortKeys(a.key, b.key, col) < 0;
    });
    std::vector<XdmValue> out;
    out.reserve(entries.size());
    for (auto &e : entries) out.push_back(std::move(e.val));
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}


} // namespace lxml2::xpath::detail
