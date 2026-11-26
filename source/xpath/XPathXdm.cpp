#include "xpath/XPathTypes.h"
#include "xpath/detail/XPathTypesInternal.h"
#include "QueryResult.h"
#include "Helpers.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <locale>
#include <sstream>

namespace lxml2::xpath
{
using namespace detail;
// ============================================================================
// XdmItem, XdmValue, XdmArray, XdmMap, XdmFunction
// ============================================================================

const XdmAtomicValue &XdmItem::asAtomic() const
{
    if (!isAtomic())
    {
        throw lxml2::XPathTypeException("Expected atomic value");
    }
    return std::get<XdmAtomicValue>(value_);
}

const NodeHandle &XdmItem::asNode() const
{
    if (!isNode())
    {
        throw lxml2::XPathTypeException("Expected node");
    }
    return std::get<NodeHandle>(value_);
}

const std::shared_ptr<const XdmArray> &XdmItem::asArray() const
{
    if (!isArray())
    {
        throw lxml2::XPathTypeException("Expected array");
    }
    return std::get<std::shared_ptr<const XdmArray>>(value_);
}

const std::shared_ptr<const XdmMap> &XdmItem::asMap() const
{
    if (!isMap())
    {
        throw lxml2::XPathTypeException("Expected map");
    }
    return std::get<std::shared_ptr<const XdmMap>>(value_);
}

const std::shared_ptr<const XdmFunction> &XdmItem::asFunction() const
{
    if (!isFunction())
    {
        throw lxml2::XPathTypeException("Expected function item");
    }
    return std::get<std::shared_ptr<const XdmFunction>>(value_);
}

std::string XdmItem::stringValue() const
{
    if (isAtomic())
    {
        return asAtomic().asString();
    }
    if (isNode())
    {
        return asNode().stringValue();
    }
    throw lxml2::XPathTypeException("Cannot convert map, array, or function item to string", "FOTY0014");
}

bool XdmValue::effectiveBooleanValue() const
{
    if (items_.empty())
    {
        return false;
    }
    if (items_[0].isNode())
    {
        return true;
    }
    if (items_.size() > 1)
    {
        throw lxml2::XPathTypeException("Effective boolean value is not defined for a sequence of two or more items starting with an atomic value", "FORG0006");
    }
    if (items_[0].isAtomic())
    {
        return items_[0].asAtomic().asBoolean();
    }
    throw lxml2::XPathTypeException("Effective boolean value is not defined for maps, arrays, or functions", "FORG0006");
}

std::vector<XdmAtomicValue> XdmValue::atomize() const
{
    std::vector<XdmAtomicValue> out;
    out.reserve(items_.size());
    for (const auto &item : items_)
    {
        if (item.isAtomic())
        {
            out.push_back(item.asAtomic());
        }
        else if (item.isNode())
        {
            out.push_back(XdmAtomicValue::untyped(item.asNode().stringValue()));
        }
        else if (item.isArray())
        {
            for (const auto &member : item.asArray()->members())
            {
                auto sub = member.atomize();
                out.insert(out.end(), sub.begin(), sub.end());
            }
        }
        else
        {
            throw lxml2::XPathTypeException("Cannot atomize map or function item", "FOTY0013");
        }
    }
    return out;
}

std::string XdmValue::stringValue() const
{
    if (items_.empty())
    {
        return "";
    }
    if (items_.size() > 1)
    {
        throw lxml2::XPathTypeException("A sequence of more than one item is not allowed as string value");
    }
    return items_[0].stringValue();
}

QueryResult XdmValue::toQueryResult() const
{
    QueryResult::NodeList list;
    list.reserve(items_.size());
    for (const auto &item : items_)
    {
        if (!item.isNode())
        {
            throw lxml2::XPathTypeException("FindXPath requires element nodes, but expression returned a non-node item");
        }
        const NodeHandle &nh = item.asNode();
        if (!nh.isElement())
        {
            throw lxml2::XPathTypeException("FindXPath requires element nodes, but expression returned a non-element node");
        }
        list.push_back(nh.node);
    }
    return QueryResult(list);
}

const XdmValue &XdmArray::get(std::size_t oneBasedIndex) const
{
    if (oneBasedIndex == 0 || oneBasedIndex > members_.size())
    {
        throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    }
    return members_[oneBasedIndex - 1];
}

XdmMap::XdmMap(std::vector<Entry> entries)
{
    for (auto &entry : entries)
    {
        bool replaced = false;
        for (auto &existing : entries_)
        {
            if (existing.first.sameKey(entry.first))
            {
                existing.second = std::move(entry.second);
                replaced = true;
                break;
            }
        }
        if (!replaced)
        {
            entries_.push_back(std::move(entry));
        }
    }
}

bool XdmMap::contains(const XdmAtomicValue &key) const
{
    for (const auto &e : entries_)
    {
        if (e.first.sameKey(key))
        {
            return true;
        }
    }
    return false;
}

std::optional<XdmValue> XdmMap::get(const XdmAtomicValue &key) const
{
    for (const auto &e : entries_)
    {
        if (e.first.sameKey(key))
        {
            return e.second;
        }
    }
    return std::nullopt;
}

XdmValue XdmMap::keys() const
{
    std::vector<XdmItem> out;
    out.reserve(entries_.size());
    for (const auto &e : entries_)
    {
        out.emplace_back(e.first);
    }
    return XdmValue(std::move(out));
}

XdmValue XdmFunction::call(const std::vector<XdmValue> &args, XPathContext &ctx) const
{
    if (args.size() != arity_)
    {
        throw lxml2::XPathTypeException("Function arity mismatch", "XPTY0004");
    }
    return fn_(args, ctx);
}

} // namespace lxml2::xpath
