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
// NodeHandle
// ============================================================================

NodeHandle NodeHandle::fromNativeNode(lxq::NativeNodePtr n) noexcept
{
    if (n == nullptr)
    {
        return {};
    }
    NodeHandle h;
    switch (lxq::dom::nodeType(n))
    {
    case lxq::NodeType::Document:
    case lxq::NodeType::HtmlDocument:
        h.kind = Kind::Document;
        h.node = n;
        break;
    case lxq::NodeType::Element:
        h.kind = Kind::Element;
        h.node = n;
        break;
    case lxq::NodeType::Attribute:
        h.kind = Kind::Attribute;
        h.attr = reinterpret_cast<lxq::NativeAttrPtr>(n);
        h.node = lxq::dom::attrParent(h.attr);
        break;
    case lxq::NodeType::Text:
    case lxq::NodeType::CData:
        h.kind = Kind::Text;
        h.node = n;
        break;
    case lxq::NodeType::Comment:
        h.kind = Kind::Comment;
        h.node = n;
        break;
    case lxq::NodeType::ProcessingInstruction:
        h.kind = Kind::ProcessingInstruction;
        h.node = n;
        break;
#ifdef LXQ_BACKEND_LIBXML2
    case lxq::NodeType::Namespace:
        h.kind = Kind::Namespace;
        h.ns = reinterpret_cast<xmlNsPtr>(n);
        break;
#endif
    default:
        break;
    }
    return h;
}

NodeHandle NodeHandle::fromNativeDoc(lxq::NativeDocPtr d) noexcept
{
    if (d == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Document;
    h.node = lxq::dom::docAsNode(d);
    return h;
}

NodeHandle NodeHandle::fromNativeAttr(lxq::NativeAttrPtr a) noexcept
{
    if (a == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Attribute;
    h.attr = a;
    h.node = lxq::dom::attrParent(a);
    return h;
}

#ifdef LXQ_BACKEND_LIBXML2
NodeHandle NodeHandle::fromNs(xmlNsPtr n, xmlNodePtr owner) noexcept
{
    if (n == nullptr || owner == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Namespace;
    h.ns = n;
    h.node = owner;
    return h;
}
#endif

bool NodeHandle::isHtml() const noexcept
{
    lxq::NativeDocPtr d = ownerDocument();
    return isHtmlDocument(d);
}

std::string NodeHandle::localName() const
{
    switch (kind)
    {
    case Kind::Element:
    case Kind::ProcessingInstruction:
        return std::string(lxq::dom::localName(node));
    case Kind::Attribute:
        return std::string(lxq::dom::attrLocalName(attr));
#ifdef LXQ_BACKEND_LIBXML2
    case Kind::Namespace:
        return (ns != nullptr && ns->prefix != nullptr) ? reinterpret_cast<const char *>(ns->prefix) : "";
#endif
    default:
        return "";
    }
}

std::string NodeHandle::namespaceUri() const
{
    switch (kind)
    {
    case Kind::Element:
        return std::string(lxq::dom::namespaceUri(node));
    case Kind::Attribute:
        return std::string(lxq::dom::attrNamespaceUri(attr));
    default:
        return "";
    }
}

std::string NodeHandle::prefix() const
{
    switch (kind)
    {
    case Kind::Element:
        return std::string(lxq::dom::prefix(node));
    case Kind::Attribute:
        return std::string(lxq::dom::attrPrefix(attr));
    default:
        return "";
    }
}

std::string NodeHandle::nodeName() const
{
    std::string p = prefix();
    std::string l = localName();
    if (p.empty())
    {
        return l;
    }
    return p + ":" + l;
}

std::string NodeHandle::stringValue() const
{
    switch (kind)
    {
    case Kind::Invalid:
        return "";
    case Kind::Namespace:
#ifdef LXQ_BACKEND_LIBXML2
        return (ns != nullptr && ns->href != nullptr) ? reinterpret_cast<const char *>(ns->href) : "";
#else
        return "";
#endif
    case Kind::Attribute:
        return attr != nullptr ? lxq::dom::attrValue(attr, ownerDocument()) : "";
    case Kind::Document:
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
        return node != nullptr ? lxq::dom::nodeContent(node) : "";
    }
    return "";
}

lxq::NativeDocPtr NodeHandle::ownerDocument() const noexcept
{
    if (kind == Kind::Attribute && attr != nullptr)
    {
        lxq::NativeNodePtr p = lxq::dom::attrParent(attr);
        return p != nullptr ? lxq::dom::ownerDoc(p) : nullptr;
    }
    if (node != nullptr)
    {
        const lxq::NodeType t = lxq::dom::nodeType(node);
        if (t == lxq::NodeType::Document || t == lxq::NodeType::HtmlDocument)
        {
            return reinterpret_cast<lxq::NativeDocPtr>(node);
        }
        return lxq::dom::ownerDoc(node);
    }
    return nullptr;
}

NodeHandle NodeHandle::parent() const noexcept
{
    switch (kind)
    {
    case Kind::Attribute:
        return (attr != nullptr) ? fromNativeNode(lxq::dom::attrParent(attr)) : NodeHandle{};
    case Kind::Namespace:
        return (node != nullptr) ? fromNativeNode(node) : NodeHandle{};
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
        return (node != nullptr) ? fromNativeNode(lxq::dom::parent(node)) : NodeHandle{};
    default:
        return {};
    }
}

bool NodeHandle::operator==(const NodeHandle &other) const noexcept
{
    if (kind != other.kind)
    {
        return false;
    }
    switch (kind)
    {
    case Kind::Invalid:
        return true;
    case Kind::Attribute:
        return attr == other.attr;
    case Kind::Namespace:
    {
#ifdef LXQ_BACKEND_LIBXML2
        if (node != other.node)
        {
            return false;
        }
        if (ns == other.ns)
        {
            return true;
        }
        if (ns == nullptr || other.ns == nullptr)
        {
            return false;
        }
        const char *p1 = ns->prefix ? reinterpret_cast<const char *>(ns->prefix) : "";
        const char *p2 = other.ns->prefix ? reinterpret_cast<const char *>(other.ns->prefix) : "";
        return std::strcmp(p1, p2) == 0;
#else
        return node == other.node;
#endif
    }
    default:
        return node == other.node;
    }
}


} // namespace lxml2::xpath
