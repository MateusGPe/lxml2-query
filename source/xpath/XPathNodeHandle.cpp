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

NodeHandle NodeHandle::fromNode(xmlNodePtr n) noexcept
{
    if (n == nullptr)
    {
        return {};
    }
    NodeHandle h;
    switch (n->type)
    {
    case XML_DOCUMENT_NODE:
    case XML_HTML_DOCUMENT_NODE:
        h.kind = Kind::Document;
        h.node = n;
        break;
    case XML_ELEMENT_NODE:
        h.kind = Kind::Element;
        h.node = n;
        break;
    case XML_ATTRIBUTE_NODE:
        h.kind = Kind::Attribute;
        h.attr = reinterpret_cast<xmlAttrPtr>(n);
        h.node = n->parent;
        break;
    case XML_TEXT_NODE:
    case XML_CDATA_SECTION_NODE:
        h.kind = Kind::Text;
        h.node = n;
        break;
    case XML_COMMENT_NODE:
        h.kind = Kind::Comment;
        h.node = n;
        break;
    case XML_PI_NODE:
        h.kind = Kind::ProcessingInstruction;
        h.node = n;
        break;
    case XML_NAMESPACE_DECL:
        h.kind = Kind::Namespace;
        h.ns = reinterpret_cast<xmlNsPtr>(n);
        break;
    default:
        break;
    }
    return h;
}

NodeHandle NodeHandle::fromDoc(xmlDocPtr d) noexcept
{
    if (d == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Document;
    h.node = reinterpret_cast<xmlNodePtr>(d);
    return h;
}

NodeHandle NodeHandle::fromAttr(xmlAttrPtr a) noexcept
{
    if (a == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Attribute;
    h.attr = a;
    h.node = a->parent;
    return h;
}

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

bool NodeHandle::isHtml() const noexcept
{
    xmlDocPtr d = ownerDocument();
    return isHtmlDocument(d);
}

std::string NodeHandle::localName() const
{
    switch (kind)
    {
    case Kind::Element:
    case Kind::ProcessingInstruction:
        return (node != nullptr && node->name != nullptr) ? reinterpret_cast<const char *>(node->name) : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->name != nullptr) ? reinterpret_cast<const char *>(attr->name) : "";
    case Kind::Namespace:
        return (ns != nullptr && ns->prefix != nullptr) ? reinterpret_cast<const char *>(ns->prefix) : "";
    default:
        return "";
    }
}

std::string NodeHandle::namespaceUri() const
{
    switch (kind)
    {
    case Kind::Element:
        return (node != nullptr && node->ns != nullptr && node->ns->href != nullptr)
                   ? reinterpret_cast<const char *>(node->ns->href)
                   : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->ns != nullptr && attr->ns->href != nullptr)
                   ? reinterpret_cast<const char *>(attr->ns->href)
                   : "";
    default:
        return "";
    }
}

std::string NodeHandle::prefix() const
{
    switch (kind)
    {
    case Kind::Element:
        return (node != nullptr && node->ns != nullptr && node->ns->prefix != nullptr)
                   ? reinterpret_cast<const char *>(node->ns->prefix)
                   : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->ns != nullptr && attr->ns->prefix != nullptr)
                   ? reinterpret_cast<const char *>(attr->ns->prefix)
                   : "";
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
        return (ns != nullptr && ns->href != nullptr) ? reinterpret_cast<const char *>(ns->href) : "";
    case Kind::Attribute:
    {
        if (attr == nullptr)
        {
            return "";
        }
        xmlChar *val = xmlNodeListGetString(attr->doc, attr->children, 1);
        if (val == nullptr)
        {
            return "";
        }
        std::string res(reinterpret_cast<const char *>(val));
        xmlFree(val);
        return res;
    }
    case Kind::Document:
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
    {
        if (node == nullptr)
        {
            return "";
        }
        xmlChar *val = xmlNodeGetContent(node);
        if (val == nullptr)
        {
            return "";
        }
        std::string res(reinterpret_cast<const char *>(val));
        xmlFree(val);
        return res;
    }
    }
    return "";
}

xmlDocPtr NodeHandle::ownerDocument() const noexcept
{
    if (kind == Kind::Attribute && attr != nullptr)
    {
        return attr->doc;
    }
    if (node != nullptr)
    {
        if (node->type == XML_DOCUMENT_NODE || node->type == XML_HTML_DOCUMENT_NODE)
        {
            return reinterpret_cast<xmlDocPtr>(node);
        }
        return node->doc;
    }
    return nullptr;
}

NodeHandle NodeHandle::parent() const noexcept
{
    switch (kind)
    {
    case Kind::Attribute:
        return (attr != nullptr && attr->parent != nullptr) ? fromNode(attr->parent) : NodeHandle{};
    case Kind::Namespace:
        return (node != nullptr) ? fromNode(node) : NodeHandle{};
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
        return (node != nullptr && node->parent != nullptr) ? fromNode(node->parent) : NodeHandle{};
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
    }
    default:
        return node == other.node;
    }
}


} // namespace lxml2::xpath
