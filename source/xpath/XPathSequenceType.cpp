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
namespace {
std::vector<std::string_view> splitTopLevelComma(std::string_view s)
{
    std::vector<std::string_view> parts;
    int depth = 0;
    bool inQuote = false;
    char quoteChar = '\0';
    std::size_t start = 0;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        if (inQuote)
        {
            if (c == quoteChar)
            {
                inQuote = false;
            }
            continue;
        }
        if (c == '"' || c == '\'')
        {
            inQuote = true;
            quoteChar = c;
        }
        else if (c == '(' || c == '{' || c == '[')
        {
            ++depth;
        }
        else if (c == ')' || c == '}' || c == ']')
        {
            if (depth > 0) --depth;
        }
        else if (c == ',' && depth == 0)
        {
            parts.push_back(trimAscii(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    std::string_view tail = trimAscii(s.substr(start));
    if (!tail.empty() || !parts.empty())
    {
        parts.push_back(tail);
    }
    return parts;
}

std::size_t findMatchingParen(std::string_view s, std::size_t openPos) noexcept
{
    int depth = 0;
    bool inQuote = false;
    char quoteChar = '\0';
    for (std::size_t i = openPos; i < s.size(); ++i)
    {
        char c = s[i];
        if (inQuote)
        {
            if (c == quoteChar) inQuote = false;
            continue;
        }
        if (c == '"' || c == '\'')
        {
            inQuote = true;
            quoteChar = c;
        }
        else if (c == '(')
        {
            ++depth;
        }
        else if (c == ')')
        {
            --depth;
            if (depth == 0)
            {
                return i;
            }
        }
    }
    return std::string_view::npos;
}

bool matchNodeQName(
    const NodeHandle &nh,
    std::string_view expectedName,
    std::string_view expectedUri,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    if (expectedName.empty() || expectedName == "*")
    {
        return true;
    }
    if (!expectedUri.empty())
    {
        return nh.localName() == expectedName && nh.namespaceUri() == expectedUri;
    }
    auto colon = expectedName.find(':');
    if (colon != std::string_view::npos)
    {
        std::string_view prefix = expectedName.substr(0, colon);
        std::string_view local = expectedName.substr(colon + 1);
        if (nsBindings != nullptr)
        {
            auto it = nsBindings->find(std::string(prefix));
            if (it != nsBindings->end())
            {
                return nh.localName() == local && nh.namespaceUri() == it->second;
            }
        }
        return nh.prefix() == prefix && nh.localName() == local;
    }
    if (nh.isHtml())
    {
        const std::string uri = nh.namespaceUri();
        return asciiEqualCaseInsensitive(nh.localName(), expectedName) &&
               (uri.empty() || uri == "http://www.w3.org/1999/xhtml");
    }
    return nh.localName() == expectedName && nh.namespaceUri().empty();
}

} // namespace

// ============================================================================
// SequenceType
// ============================================================================

SequenceType SequenceType::parse(std::string_view spec, bool allowEmptyFallback)
{
    std::string_view s = trimAscii(spec);
    if (s.empty())
    {
        throw lxml2::ParseException("Empty SequenceType", 0);
    }

    SequenceType st;
    if (s == "empty-sequence()")
    {
        st.itemKind = ItemKind::EmptySequence;
        st.occurrence = Occurrence::ZeroOrOne;
        return st;
    }

    // Extract trailing occurrence indicator outside parentheses (unless it belongs to a function's `as ReturnType`)
    bool isFunctionWithAs = false;
    if (s.rfind("function(", 0) == 0)
    {
        std::size_t closeParen = findMatchingParen(s, 8);
        if (closeParen != std::string_view::npos)
        {
            std::string_view afterParen = trimAscii(s.substr(closeParen + 1));
            if (afterParen.size() >= 2 && afterParen.substr(0, 2) == "as" &&
                (afterParen.size() == 2 || isAsciiSpace(afterParen[2]) || afterParen[2] == '('))
            {
                isFunctionWithAs = true;
            }
        }
    }

    char last = s.back();
    if (!isFunctionWithAs && (last == '?' || last == '*' || last == '+'))
    {
        std::string_view prefix = trimAscii(s.substr(0, s.size() - 1));
        if (prefix == "empty-sequence()")
        {
            throw lxml2::ParseException("Occurrence indicator not allowed on empty-sequence()", 0);
        }
        if (last == '?') st.occurrence = Occurrence::ZeroOrOne;
        else if (last == '*') st.occurrence = Occurrence::ZeroOrMore;
        else st.occurrence = Occurrence::OneOrMore;
        s = prefix;
    }
    else if (allowEmptyFallback)
    {
        st.occurrence = Occurrence::ZeroOrOne;
    }

    if (s == "item()")
    {
        st.itemKind = ItemKind::AnyItem;
        return st;
    }
    if (s == "node()")
    {
        st.itemKind = ItemKind::Node;
        return st;
    }
    if (s == "text()")
    {
        st.itemKind = ItemKind::Text;
        return st;
    }
    if (s == "comment()")
    {
        st.itemKind = ItemKind::Comment;
        return st;
    }
    if (s == "namespace-node()")
    {
        st.itemKind = ItemKind::NamespaceNode;
        return st;
    }

    auto parseKindTestArgs = [&](std::string_view prefix, ItemKind kind) -> bool {
        if (s.size() > prefix.size() && s.substr(0, prefix.size()) == prefix && s.back() == ')')
        {
            std::string_view inner = trimAscii(s.substr(prefix.size(), s.size() - prefix.size() - 1));
            st.itemKind = kind;
            if (kind == ItemKind::ProcessingInstruction)
            {
                if (!inner.empty())
                {
                    if ((inner.front() == '"' && inner.back() == '"') ||
                        (inner.front() == '\'' && inner.back() == '\''))
                    {
                        inner = trimAscii(inner.substr(1, inner.size() - 2));
                    }
                    st.nodeName = std::string(inner);
                }
                return true;
            }
            if (kind == ItemKind::Document)
            {
                if (!inner.empty())
                {
                    st.innerNodeTest = std::make_shared<const SequenceType>(SequenceType::parse(inner));
                }
                return true;
            }
            if (!inner.empty())
            {
                auto args = splitTopLevelComma(inner);
                if (!args.empty())
                {
                    if (args[0] == "*")
                    {
                        st.wildcardName = true;
                    }
                    else
                    {
                        st.nodeName = std::string(args[0]);
                    }
                }
                if (args.size() >= 2)
                {
                    std::string_view ta = args[1];
                    if (!ta.empty() && ta.back() == '?')
                    {
                        st.nillable = true;
                        ta = trimAscii(ta.substr(0, ta.size() - 1));
                    }
                    st.typeAnnotation = std::string(ta);
                }
            }
            return true;
        }
        return false;
    };

    if (parseKindTestArgs("processing-instruction(", ItemKind::ProcessingInstruction) ||
        parseKindTestArgs("document-node(", ItemKind::Document) ||
        parseKindTestArgs("element(", ItemKind::Element) ||
        parseKindTestArgs("attribute(", ItemKind::Attribute) ||
        parseKindTestArgs("schema-element(", ItemKind::SchemaElement) ||
        parseKindTestArgs("schema-attribute(", ItemKind::SchemaAttribute))
    {
        return st;
    }

    if (s.size() >= 4 && s.substr(0, 4) == "map(" && s.back() == ')')
    {
        st.itemKind = ItemKind::Map;
        std::string_view inner = trimAscii(s.substr(4, s.size() - 5));
        if (inner == "*")
        {
            st.anyMap = true;
            return st;
        }
        auto args = splitTopLevelComma(inner);
        if (args.size() != 2)
        {
            throw lxml2::ParseException("Expected map(K, V) with 2 type arguments", 0);
        }
        st.anyMap = false;
        st.keyType = std::make_shared<const SequenceType>(SequenceType::parse(args[0]));
        st.valueType = std::make_shared<const SequenceType>(SequenceType::parse(args[1]));
        return st;
    }

    if (s.size() >= 6 && s.substr(0, 6) == "array(" && s.back() == ')')
    {
        st.itemKind = ItemKind::Array;
        std::string_view inner = trimAscii(s.substr(6, s.size() - 7));
        if (inner == "*")
        {
            st.anyArray = true;
            return st;
        }
        st.anyArray = false;
        st.memberType = std::make_shared<const SequenceType>(SequenceType::parse(inner));
        return st;
    }

    if (s.size() >= 9 && s.substr(0, 9) == "function(")
    {
        std::size_t closeParen = findMatchingParen(s, 8);
        if (closeParen == std::string_view::npos)
        {
            throw lxml2::ParseException("Unterminated function(...) SequenceType", 0);
        }
        st.itemKind = ItemKind::Function;
        std::string_view paramsInner = trimAscii(s.substr(9, closeParen - 9));
        std::string_view rest = trimAscii(s.substr(closeParen + 1));
        if (paramsInner == "*" && rest.empty())
        {
            st.anyFunction = true;
            return st;
        }
        st.anyFunction = false;
        if (!paramsInner.empty())
        {
            auto params = splitTopLevelComma(paramsInner);
            for (auto p : params)
            {
                st.paramTypes.push_back(std::make_shared<const SequenceType>(SequenceType::parse(p)));
            }
        }
        if (rest.size() >= 2 && rest.substr(0, 2) == "as")
        {
            std::string_view retSpec = trimAscii(rest.substr(2));
            st.returnType = std::make_shared<const SequenceType>(SequenceType::parse(retSpec));
        }
        else if (rest.empty())
        {
            st.returnType = std::make_shared<const SequenceType>(SequenceType::parse("item()*"));
        }
        else
        {
            throw lxml2::ParseException("Invalid function(...) SequenceType suffix", 0);
        }
        return st;
    }

    // Atomic or synthetic union (xs:numeric, xs:anyAtomicType)
    st.itemKind = ItemKind::Atomic;
    std::string normScratch;
    std::string_view norm = normalizePrefixXsd(s, normScratch);
    st.atomicTypeName = std::string(norm);
    st.atomicType = parseAtomicTypeName(norm);
    return st;
}

bool SequenceType::matches(
    const XdmValue &val,
    const std::unordered_map<std::string, std::string> *nsBindings) const
{
    if (itemKind == ItemKind::EmptySequence)
    {
        return val.empty();
    }
    switch (occurrence)
    {
    case Occurrence::ExactlyOne:
        if (val.size() != 1) return false;
        break;
    case Occurrence::ZeroOrOne:
        if (val.size() > 1) return false;
        break;
    case Occurrence::OneOrMore:
        if (val.empty()) return false;
        break;
    case Occurrence::ZeroOrMore:
        break;
    }
    for (const auto &item : val.items())
    {
        if (!matchesItem(item, nsBindings))
        {
            return false;
        }
    }
    return true;
}

bool SequenceType::matchesItem(
    const XdmItem &item,
    const std::unordered_map<std::string, std::string> *nsBindings) const
{
    switch (itemKind)
    {
    case ItemKind::EmptySequence:
        return false;
    case ItemKind::AnyItem:
        return true;
    case ItemKind::Atomic:
        if (!item.isAtomic()) return false;
        return matchesAtomicType(item.asAtomic(), atomicTypeName);
    case ItemKind::Node:
        return item.isNode();
    case ItemKind::Text:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Text;
    case ItemKind::Comment:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Comment;
    case ItemKind::NamespaceNode:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Namespace;
    case ItemKind::ProcessingInstruction:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::ProcessingInstruction)
        {
            return false;
        }
        if (nodeName.empty())
        {
            return true;
        }
        return item.asNode().localName() == nodeName;
    case ItemKind::Document:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Document)
        {
            return false;
        }
        if (!innerNodeTest)
        {
            return true;
        }
        {
            lxq::NativeNodePtr docNode = item.asNode().node;
            if (docNode == nullptr) return false;
            lxq::NativeNodePtr singleElem = nullptr;
            int elemCount = 0;
            for (lxq::NativeNodePtr ch = lxq::dom::firstChild(docNode); ch != nullptr; ch = lxq::dom::nextSibling(ch))
            {
                if (lxq::dom::nodeType(ch) == lxq::NodeType::Element)
                {
                    singleElem = ch;
                    ++elemCount;
                }
            }
            if (elemCount != 1)
            {
                return false;
            }
            return innerNodeTest->matchesItem(XdmItem(NodeHandle::fromNativeNode(singleElem)), nsBindings);
        }
    case ItemKind::Element:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Element)
        {
            return false;
        }
        if (!wildcardName && !nodeName.empty() && !matchNodeQName(item.asNode(), nodeName, nodeNsUri, nsBindings))
        {
            return false;
        }
        if (!typeAnnotation.empty())
        {
            std::string scratch;
            std::string_view ta = normalizePrefixXsd(typeAnnotation, scratch);
            if (ta != "xs:anyType" && ta != "xs:untyped")
            {
                return false;
            }
        }
        return true;
    case ItemKind::Attribute:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Attribute)
        {
            return false;
        }
        if (!wildcardName && !nodeName.empty() && !matchNodeQName(item.asNode(), nodeName, nodeNsUri, nsBindings))
        {
            return false;
        }
        if (!typeAnnotation.empty())
        {
            std::string scratch;
            std::string_view ta = normalizePrefixXsd(typeAnnotation, scratch);
            if (ta != "xs:anySimpleType" && ta != "xs:anyAtomicType" && ta != "xs:untypedAtomic" && ta != "xs:anyType")
            {
                return false;
            }
        }
        return true;
    case ItemKind::SchemaElement:
    case ItemKind::SchemaAttribute:
        return false; // Non-schema-aware baseline
    case ItemKind::Map:
        if (!item.isMap()) return false;
        if (anyMap) return true;
        for (const auto &entry : item.asMap()->entries())
        {
            if (keyType && !keyType->matchesItem(XdmItem(entry.first), nsBindings))
            {
                return false;
            }
            if (valueType && !valueType->matches(entry.second, nsBindings))
            {
                return false;
            }
        }
        return true;
    case ItemKind::Array:
        if (!item.isArray()) return false;
        if (anyArray) return true;
        for (const auto &member : item.asArray()->members())
        {
            if (memberType && !memberType->matches(member, nsBindings))
            {
                return false;
            }
        }
        return true;
    case ItemKind::Function:
        if (anyFunction)
        {
            return item.isFunction() || item.isMap() || item.isArray();
        }
        if (item.isFunction())
        {
            const auto &fn = item.asFunction();
            if (fn->arity() != paramTypes.size())
            {
                return false;
            }
            if (!fn->paramTypes().empty())
            {
                if (fn->paramTypes().size() != paramTypes.size())
                {
                    return false;
                }
                for (std::size_t i = 0; i < paramTypes.size(); ++i)
                {
                    // Contravariant in parameters: testParam <: fnParam
                    if (!paramTypes[i]->isSubtypeOf(*fn->paramTypes()[i]))
                    {
                        return false;
                    }
                }
            }
            if (fn->returnType() && returnType)
            {
                // Covariant in return type: fnReturn <: testReturn
                if (!fn->returnType()->isSubtypeOf(*returnType))
                {
                    return false;
                }
            }
            return true;
        }
        if (item.isMap())
        {
            if (paramTypes.size() != 1 || !returnType) return false;
            if (returnType->itemKind != ItemKind::EmptySequence &&
                returnType->occurrence != Occurrence::ZeroOrOne &&
                returnType->occurrence != Occurrence::ZeroOrMore)
            {
                return false; // Missing key yields ()
            }
            for (const auto &entry : item.asMap()->entries())
            {
                if (paramTypes[0]->matchesItem(XdmItem(entry.first), nsBindings))
                {
                    if (!returnType->matches(entry.second, nsBindings))
                    {
                        return false;
                    }
                }
            }
            return true;
        }
        if (item.isArray())
        {
            if (paramTypes.size() != 1 || !returnType) return false;
            auto stInt = SequenceType::parse("xs:integer");
            if (!paramTypes[0]->isSubtypeOf(stInt))
            {
                return false;
            }
            for (const auto &member : item.asArray()->members())
            {
                if (!returnType->matches(member, nsBindings))
                {
                    return false;
                }
            }
            return true;
        }
        return false;
    }
    return false;
}

namespace
{

bool occurrenceIsSubtype(Occurrence a, Occurrence b) noexcept
{
    switch (b)
    {
    case Occurrence::ZeroOrMore: return true;
    case Occurrence::OneOrMore: return a == Occurrence::ExactlyOne || a == Occurrence::OneOrMore;
    case Occurrence::ZeroOrOne: return a == Occurrence::ExactlyOne || a == Occurrence::ZeroOrOne;
    case Occurrence::ExactlyOne: return a == Occurrence::ExactlyOne;
    }
    return false;
}

bool isNodeKind(SequenceType::ItemKind k) noexcept
{
    return k == SequenceType::ItemKind::Node || k == SequenceType::ItemKind::Text ||
           k == SequenceType::ItemKind::Comment || k == SequenceType::ItemKind::NamespaceNode ||
           k == SequenceType::ItemKind::ProcessingInstruction || k == SequenceType::ItemKind::Document ||
           k == SequenceType::ItemKind::Element || k == SequenceType::ItemKind::Attribute ||
           k == SequenceType::ItemKind::SchemaElement || k == SequenceType::ItemKind::SchemaAttribute;
}

bool itemTypeIsSubtype(const SequenceType &a, const SequenceType &b)
{
    if (b.itemKind == SequenceType::ItemKind::AnyItem)
    {
        return true;
    }
    if (a.itemKind == SequenceType::ItemKind::AnyItem)
    {
        return false;
    }
    if (b.itemKind == SequenceType::ItemKind::Node)
    {
        return isNodeKind(a.itemKind);
    }
    if (a.itemKind == SequenceType::ItemKind::Atomic && b.itemKind == SequenceType::ItemKind::Atomic)
    {
        if (b.atomicTypeName == "xs:anyAtomicType" || b.atomicTypeName == "xs:anySimpleType" || b.atomicTypeName == "xs:anyType")
        {
            return true;
        }
        if (b.atomicTypeName == "xs:numeric")
        {
            return a.atomicTypeName == "xs:numeric" ||
                   (a.atomicType.has_value() && isNumericType(*a.atomicType));
        }
        if (a.atomicType.has_value() && b.atomicType.has_value())
        {
            return isAtomicSubtypeOf(*a.atomicType, *b.atomicType);
        }
        return a.atomicTypeName == b.atomicTypeName;
    }
    if (b.itemKind == SequenceType::ItemKind::Function)
    {
        if (b.anyFunction)
        {
            return a.itemKind == SequenceType::ItemKind::Function ||
                   a.itemKind == SequenceType::ItemKind::Map ||
                   a.itemKind == SequenceType::ItemKind::Array;
        }
        if (a.itemKind == SequenceType::ItemKind::Function && !a.anyFunction)
        {
            if (a.paramTypes.size() != b.paramTypes.size())
            {
                return false;
            }
            for (std::size_t i = 0; i < a.paramTypes.size(); ++i)
            {
                // Contravariant parameters: b.param <: a.param
                if (!b.paramTypes[i]->isSubtypeOf(*a.paramTypes[i]))
                {
                    return false;
                }
            }
            if (a.returnType && b.returnType)
            {
                return a.returnType->isSubtypeOf(*b.returnType);
            }
            return true;
        }
        return false;
    }
    if (a.itemKind == SequenceType::ItemKind::Map && b.itemKind == SequenceType::ItemKind::Map)
    {
        if (b.anyMap) return true;
        if (a.anyMap) return false;
        return a.keyType && b.keyType && a.valueType && b.valueType &&
               a.keyType->isSubtypeOf(*b.keyType) &&
               a.valueType->isSubtypeOf(*b.valueType);
    }
    if (a.itemKind == SequenceType::ItemKind::Array && b.itemKind == SequenceType::ItemKind::Array)
    {
        if (b.anyArray) return true;
        if (a.anyArray) return false;
        return a.memberType && b.memberType && a.memberType->isSubtypeOf(*b.memberType);
    }
    if (a.itemKind != b.itemKind)
    {
        return false;
    }
    if (a.itemKind == SequenceType::ItemKind::Element || a.itemKind == SequenceType::ItemKind::Attribute)
    {
        if (!b.wildcardName && !b.nodeName.empty() && a.nodeName != b.nodeName)
        {
            return false;
        }
        if (!b.typeAnnotation.empty() && a.typeAnnotation != b.typeAnnotation)
        {
            return false;
        }
        return true;
    }
    if (a.itemKind == SequenceType::ItemKind::Document)
    {
        if (!b.innerNodeTest) return true;
        if (!a.innerNodeTest) return false;
        return a.innerNodeTest->isSubtypeOf(*b.innerNodeTest);
    }
    if (a.itemKind == SequenceType::ItemKind::ProcessingInstruction)
    {
        return b.nodeName.empty() || a.nodeName == b.nodeName;
    }
    return true;
}

} // namespace

bool SequenceType::isSubtypeOf(const SequenceType &other) const
{
    if (itemKind == ItemKind::EmptySequence)
    {
        return other.itemKind == ItemKind::EmptySequence ||
               other.occurrence == Occurrence::ZeroOrOne ||
               other.occurrence == Occurrence::ZeroOrMore;
    }
    if (other.itemKind == ItemKind::EmptySequence)
    {
        return false;
    }
    if (!occurrenceIsSubtype(occurrence, other.occurrence))
    {
        return false;
    }
    return itemTypeIsSubtype(*this, other);
}

bool matchesSequenceType(
    const XdmValue &val,
    const SequenceType &st,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    return st.matches(val, nsBindings);
}

bool matchesSequenceType(
    const XdmValue &val,
    std::string_view typeName,
    bool allowEmpty,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    SequenceType st = SequenceType::parse(typeName, allowEmpty);
    return st.matches(val, nsBindings);
}

// ============================================================================
// deepEqual (XdmItem / XdmValue)
// ============================================================================

bool deepEqual(const XdmItem &a, const XdmItem &b, int implicitTzMins)
{
    if (a.isAtomic() && b.isAtomic())
    {
        return a.asAtomic().deepEqual(b.asAtomic(), implicitTzMins);
    }
    if (a.isNode() && b.isNode())
    {
        const NodeHandle &na = a.asNode();
        const NodeHandle &nb = b.asNode();
        if (na == nb)
        {
            return true;
        }
        if (na.kind != nb.kind)
        {
            return false;
        }
        if (na.kind == NodeHandle::Kind::Text || na.kind == NodeHandle::Kind::Comment)
        {
            return na.stringValue() == nb.stringValue();
        }
        if (na.kind == NodeHandle::Kind::ProcessingInstruction || na.kind == NodeHandle::Kind::Namespace)
        {
            return na.localName() == nb.localName() && na.stringValue() == nb.stringValue();
        }
        if (na.kind == NodeHandle::Kind::Attribute)
        {
            return na.localName() == nb.localName() &&
                   na.namespaceUri() == nb.namespaceUri() &&
                   na.stringValue() == nb.stringValue();
        }
        return na.stringValue() == nb.stringValue() &&
               na.localName() == nb.localName() &&
               na.namespaceUri() == nb.namespaceUri();
    }
    if (a.isMap() && b.isMap())
    {
        const auto &ma = a.asMap();
        const auto &mb = b.asMap();
        if (ma->size() != mb->size())
        {
            return false;
        }
        for (const auto &entry : ma->entries())
        {
            auto otherVal = mb->get(entry.first);
            if (!otherVal.has_value() || !deepEqual(entry.second, *otherVal, implicitTzMins))
            {
                return false;
            }
        }
        return true;
    }
    if (a.isArray() && b.isArray())
    {
        const auto &aa = a.asArray();
        const auto &ab = b.asArray();
        if (aa->size() != ab->size())
        {
            return false;
        }
        for (std::size_t i = 0; i < aa->size(); ++i)
        {
            if (!deepEqual(aa->members()[i], ab->members()[i], implicitTzMins))
            {
                return false;
            }
        }
        return true;
    }
    if (a.isFunction() && b.isFunction())
    {
        throw lxml2::XPathTypeException("Cannot compare function items with fn:deep-equal", "FOTY0015");
    }
    return false;
}

bool deepEqual(const XdmValue &a, const XdmValue &b, int implicitTzMins)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!deepEqual(a[i], b[i], implicitTzMins))
        {
            return false;
        }
    }
    return true;
}


} // namespace lxml2::xpath
