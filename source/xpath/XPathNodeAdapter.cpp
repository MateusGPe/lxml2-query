#include "xpath/XPathNodeAdapter.h"
#include "Helpers.h"

#include <libxml/xpathInternals.h>

#include <algorithm>

namespace lxml2::xpath
{

namespace
{

const xmlNs &getImplicitXmlNs() noexcept
{
    static const xmlNs xmlNamespace = {
        nullptr,
        XML_NAMESPACE_DECL,
        reinterpret_cast<const xmlChar *>("http://www.w3.org/XML/1998/namespace"),
        reinterpret_cast<const xmlChar *>("xml"),
        nullptr,
        nullptr};
    return xmlNamespace;
}

void collectDescendants(xmlNodePtr parent, std::vector<NodeHandle> &out)
{
    if (parent == nullptr)
    {
        return;
    }
    std::vector<xmlNodePtr> stack;
    for (xmlNodePtr child = parent->last; child != nullptr; child = child->prev)
    {
        stack.push_back(child);
    }
    while (!stack.empty())
    {
        xmlNodePtr cur = stack.back();
        stack.pop_back();
        NodeHandle h = NodeHandle::fromNode(cur);
        if (h.isValid())
        {
            out.push_back(h);
        }
        if (cur->type == XML_ELEMENT_NODE)
        {
            for (xmlNodePtr child = cur->last; child != nullptr; child = child->prev)
            {
                stack.push_back(child);
            }
        }
    }
}

void collectDescendantsReverse(xmlNodePtr parent, std::vector<NodeHandle> &out)
{
    if (parent == nullptr)
    {
        return;
    }
    struct Frame
    {
        xmlNodePtr node;
        bool expanded;
    };
    std::vector<Frame> stack;
    for (xmlNodePtr child = parent->children; child != nullptr; child = child->next)
    {
        stack.push_back({child, false});
    }
    while (!stack.empty())
    {
        Frame frame = stack.back();
        stack.pop_back();
        if (frame.expanded || frame.node->type != XML_ELEMENT_NODE)
        {
            NodeHandle h = NodeHandle::fromNode(frame.node);
            if (h.isValid())
            {
                out.push_back(h);
            }
        }
        else
        {
            stack.push_back({frame.node, true});
            for (xmlNodePtr child = frame.node->children; child != nullptr; child = child->next)
            {
                stack.push_back({child, false});
            }
        }
    }
}

bool isAncestor(xmlNodePtr ancestor, xmlNodePtr node) noexcept
{
    for (xmlNodePtr cur = node ? node->parent : nullptr; cur != nullptr; cur = cur->parent)
    {
        if (cur == ancestor)
        {
            return true;
        }
    }
    return false;
}

int intraElementRank(const NodeHandle &h) noexcept
{
    switch (h.kind)
    {
    case NodeHandle::Kind::Namespace:
        return 1;
    case NodeHandle::Kind::Attribute:
        return 2;
    default:
        return 0;
    }
}

xmlNodePtr anchorNode(const NodeHandle &h) noexcept
{
    return h.node;
}

xmlNodePtr rootOf(xmlNodePtr node) noexcept
{
    xmlNodePtr cur = node;
    while (cur != nullptr && cur->parent != nullptr)
    {
        cur = cur->parent;
    }
    return cur;
}

bool namesEqual(std::string_view a, std::string_view b, bool isHtml)
{
    if (!isHtml)
    {
        return a == b;
    }
    return asciiEqualCaseInsensitive(a, b);
}

bool matchesKindQName(
    const NodeHandle &node,
    const NodeTest &test,
    Axis axis,
    const std::unordered_map<std::string, std::string> &nsBindings)
{
    if (test.local.empty() || test.local == "*")
    {
        if (!test.nsUri.empty())
        {
            return node.namespaceUri() == test.nsUri;
        }
        if (!test.prefix.empty())
        {
            auto it = nsBindings.find(test.prefix);
            return (it != nsBindings.end()) ? (node.namespaceUri() == it->second)
                                            : (node.prefix() == test.prefix);
        }
        return true;
    }

    if (!namesEqual(node.localName(), test.local, node.isHtml()))
    {
        return false;
    }

    if (!test.nsUri.empty())
    {
        return node.namespaceUri() == test.nsUri;
    }
    if (!test.prefix.empty())
    {
        auto it = nsBindings.find(test.prefix);
        return (it != nsBindings.end()) ? (node.namespaceUri() == it->second)
                                        : (node.prefix() == test.prefix);
    }
    if (axis == Axis::Attribute)
    {
        return node.namespaceUri().empty();
    }
    auto it = nsBindings.find("");
    if (it != nsBindings.end())
    {
        return node.namespaceUri() == it->second;
    }
    return node.namespaceUri().empty();
}

bool matchesTypeAnnotation(std::string_view typeName, bool isAttribute) noexcept
{
    if (typeName.empty())
    {
        return true;
    }
    constexpr std::string_view kXsdEq = "Q{http://www.w3.org/2001/XMLSchema}";
    std::string_view local = typeName;
    if (local.size() > 3 && local.substr(0, 3) == "xs:")
    {
        local.remove_prefix(3);
    }
    else if (local.size() > 4 && local.substr(0, 4) == "xsd:")
    {
        local.remove_prefix(4);
    }
    else if (local.size() > kXsdEq.size() && local.substr(0, kXsdEq.size()) == kXsdEq)
    {
        local.remove_prefix(kXsdEq.size());
    }

    if (isAttribute)
    {
        return local == "anySimpleType" || local == "anyAtomicType" ||
               local == "untypedAtomic" || local == "anyType";
    }
    return local == "anyType" || local == "untyped";
}

} // namespace

bool isReverseAxis(Axis axis) noexcept
{
    return axis == Axis::Ancestor ||
           axis == Axis::AncestorOrSelf ||
           axis == Axis::Preceding ||
           axis == Axis::PrecedingSibling;
}

std::vector<NodeHandle> traverseAxis(const NodeHandle &origin, Axis axis)
{
    std::vector<NodeHandle> out;
    if (!origin.isValid())
    {
        return out;
    }

    switch (axis)
    {
    case Axis::Self:
        out.push_back(origin);
        break;

    case Axis::Parent:
    {
        NodeHandle p = origin.parent();
        if (p.isValid())
        {
            out.push_back(p);
        }
        break;
    }

    case Axis::Child:
        if (origin.kind == NodeHandle::Kind::Document || origin.kind == NodeHandle::Kind::Element)
        {
            for (xmlNodePtr child = origin.node->children; child != nullptr; child = child->next)
            {
                NodeHandle h = NodeHandle::fromNode(child);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::Descendant:
        if (origin.kind == NodeHandle::Kind::Document || origin.kind == NodeHandle::Kind::Element)
        {
            collectDescendants(origin.node, out);
        }
        break;

    case Axis::DescendantOrSelf:
        out.push_back(origin);
        if (origin.kind == NodeHandle::Kind::Document || origin.kind == NodeHandle::Kind::Element)
        {
            collectDescendants(origin.node, out);
        }
        break;

    case Axis::Ancestor:
    {
        NodeHandle cur = origin.parent();
        while (cur.isValid())
        {
            out.push_back(cur);
            cur = cur.parent();
        }
        break;
    }

    case Axis::AncestorOrSelf:
    {
        out.push_back(origin);
        NodeHandle cur = origin.parent();
        while (cur.isValid())
        {
            out.push_back(cur);
            cur = cur.parent();
        }
        break;
    }

    case Axis::FollowingSibling:
        if (origin.kind != NodeHandle::Kind::Attribute &&
            origin.kind != NodeHandle::Kind::Namespace &&
            origin.kind != NodeHandle::Kind::Document &&
            origin.node != nullptr)
        {
            for (xmlNodePtr sib = origin.node->next; sib != nullptr; sib = sib->next)
            {
                NodeHandle h = NodeHandle::fromNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::PrecedingSibling:
        if (origin.kind != NodeHandle::Kind::Attribute &&
            origin.kind != NodeHandle::Kind::Namespace &&
            origin.kind != NodeHandle::Kind::Document &&
            origin.node != nullptr)
        {
            for (xmlNodePtr sib = origin.node->prev; sib != nullptr; sib = sib->prev)
            {
                NodeHandle h = NodeHandle::fromNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::Following:
    {
        xmlNodePtr cur = origin.node;
        if (origin.kind == NodeHandle::Kind::Attribute || origin.kind == NodeHandle::Kind::Namespace)
        {
            if (cur != nullptr && (cur->type == XML_ELEMENT_NODE || cur->type == XML_DOCUMENT_NODE || cur->type == XML_HTML_DOCUMENT_NODE))
            {
                collectDescendants(cur, out);
            }
        }
        while (cur != nullptr)
        {
            for (xmlNodePtr sib = cur->next; sib != nullptr; sib = sib->next)
            {
                NodeHandle h = NodeHandle::fromNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
                if (sib->type == XML_ELEMENT_NODE)
                {
                    collectDescendants(sib, out);
                }
            }
            cur = cur->parent;
        }
        break;
    }

    case Axis::Preceding:
    {
        xmlNodePtr cur = origin.node;
        while (cur != nullptr)
        {
            for (xmlNodePtr sib = cur->prev; sib != nullptr; sib = sib->prev)
            {
                if (sib->type == XML_ELEMENT_NODE)
                {
                    collectDescendantsReverse(sib, out);
                }
                NodeHandle h = NodeHandle::fromNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
            cur = cur->parent;
        }
        break;
    }

    case Axis::Attribute:
        if (origin.kind == NodeHandle::Kind::Element && origin.node != nullptr)
        {
            for (xmlAttrPtr a = origin.node->properties; a != nullptr; a = a->next)
            {
                NodeHandle h = NodeHandle::fromAttr(a);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::Namespace:
        if (origin.kind == NodeHandle::Kind::Element && origin.node != nullptr)
        {
            xmlNsPtr *nsList = xmlGetNsList(origin.ownerDocument(), origin.node);
            bool hasXml = false;
            if (nsList != nullptr)
            {
                for (xmlNsPtr *p = nsList; *p != nullptr; ++p)
                {
                    if ((*p)->prefix != nullptr &&
                        std::string_view(reinterpret_cast<const char *>((*p)->prefix)) == "xml")
                    {
                        hasXml = true;
                    }
                    out.push_back(NodeHandle::fromNs(*p, origin.node));
                }
                xmlFree(nsList);
            }
            if (!hasXml)
            {
                out.push_back(NodeHandle::fromNs(const_cast<xmlNsPtr>(&getImplicitXmlNs()), origin.node));
            }
        }
        break;
    }

    return out;
}

bool matchesNodeTest(
    const NodeHandle &node,
    const NodeTest &test,
    Axis axis,
    const std::unordered_map<std::string, std::string> &nsBindings)
{
    if (!node.isValid())
    {
        return false;
    }

    switch (test.kind)
    {
    case NodeTest::Kind::AnyNode:
        return true;

    case NodeTest::Kind::Text:
        return node.kind == NodeHandle::Kind::Text;

    case NodeTest::Kind::Comment:
        return node.kind == NodeHandle::Kind::Comment;

    case NodeTest::Kind::PI:
        if (node.kind != NodeHandle::Kind::ProcessingInstruction)
        {
            return false;
        }
        return test.local.empty() || node.localName() == test.local;

    case NodeTest::Kind::Document:
        if (node.kind != NodeHandle::Kind::Document)
        {
            return false;
        }
        if (!test.innerTest)
        {
            return true;
        }
        {
            xmlNodePtr docNode = node.node;
            if (docNode == nullptr)
            {
                return false;
            }
            xmlNodePtr singleElem = nullptr;
            int elemCount = 0;
            for (xmlNodePtr ch = docNode->children; ch != nullptr; ch = ch->next)
            {
                if (ch->type == XML_ELEMENT_NODE)
                {
                    singleElem = ch;
                    ++elemCount;
                }
            }
            if (elemCount != 1)
            {
                return false;
            }
            return matchesNodeTest(NodeHandle::fromNode(singleElem), *test.innerTest, Axis::Child, nsBindings);
        }

    case NodeTest::Kind::NamespaceNode:
        return node.kind == NodeHandle::Kind::Namespace;

    case NodeTest::Kind::Element:
        return node.kind == NodeHandle::Kind::Element &&
               matchesKindQName(node, test, Axis::Child, nsBindings) &&
               matchesTypeAnnotation(test.typeName, false);

    case NodeTest::Kind::Attribute:
        return node.kind == NodeHandle::Kind::Attribute &&
               matchesKindQName(node, test, Axis::Attribute, nsBindings) &&
               matchesTypeAnnotation(test.typeName, true);

    case NodeTest::Kind::Wildcard:
        if (axis == Axis::Attribute)
        {
            return node.kind == NodeHandle::Kind::Attribute;
        }
        if (axis == Axis::Namespace)
        {
            return node.kind == NodeHandle::Kind::Namespace;
        }
        return node.kind == NodeHandle::Kind::Element;

    case NodeTest::Kind::PrefixWildcard:
    {
        bool kindOk = (axis == Axis::Attribute) ? (node.kind == NodeHandle::Kind::Attribute)
                                                : (node.kind == NodeHandle::Kind::Element);
        if (!kindOk)
        {
            return false;
        }
        if (!test.nsUri.empty())
        {
            return node.namespaceUri() == test.nsUri;
        }
        auto it = nsBindings.find(test.prefix);
        if (it == nsBindings.end())
        {
            return node.prefix() == test.prefix;
        }
        return node.namespaceUri() == it->second;
    }

    case NodeTest::Kind::LocalWildcard:
    {
        bool kindOk = (axis == Axis::Attribute) ? (node.kind == NodeHandle::Kind::Attribute)
                                                : (node.kind == NodeHandle::Kind::Element);
        if (!kindOk)
        {
            return false;
        }
        return namesEqual(node.localName(), test.local, node.isHtml());
    }

    case NodeTest::Kind::EQName:
    {
        bool kindOk = (axis == Axis::Attribute) ? (node.kind == NodeHandle::Kind::Attribute)
                                                : (node.kind == NodeHandle::Kind::Element);
        if (!kindOk)
        {
            return false;
        }
        return node.namespaceUri() == test.nsUri &&
               namesEqual(node.localName(), test.local, node.isHtml());
    }

    case NodeTest::Kind::Name:
    {
        if (axis == Axis::Attribute)
        {
            if (node.kind != NodeHandle::Kind::Attribute)
            {
                return false;
            }
        }
        else if (axis == Axis::Namespace)
        {
            if (node.kind != NodeHandle::Kind::Namespace)
            {
                return false;
            }
            return node.localName() == test.local;
        }
        else
        {
            if (node.kind != NodeHandle::Kind::Element)
            {
                return false;
            }
        }

        if (!namesEqual(node.localName(), test.local, node.isHtml()))
        {
            return false;
        }

        if (test.prefix.empty())
        {
            if (axis == Axis::Attribute)
            {
                return node.namespaceUri().empty();
            }
            auto it = nsBindings.find("");
            if (it != nsBindings.end())
            {
                return node.namespaceUri() == it->second;
            }
            return node.namespaceUri().empty();
        }

        auto it = nsBindings.find(test.prefix);
        if (it != nsBindings.end())
        {
            return node.namespaceUri() == it->second;
        }
        return node.prefix() == test.prefix;
    }
    }

    return false;
}

int compareDocumentOrder(const NodeHandle &a, const NodeHandle &b) noexcept
{
    if (a == b)
    {
        return 0;
    }
    if (!a.isValid())
    {
        return -1;
    }
    if (!b.isValid())
    {
        return 1;
    }

    xmlDocPtr docA = a.ownerDocument();
    xmlDocPtr docB = b.ownerDocument();
    if (docA != docB)
    {
        return docA < docB ? -1 : 1;
    }

    xmlNodePtr anchorA = anchorNode(a);
    xmlNodePtr anchorB = anchorNode(b);

    if (anchorA == anchorB)
    {
        int rA = intraElementRank(a);
        int rB = intraElementRank(b);
        if (rA != rB)
        {
            return rA < rB ? -1 : 1;
        }
        if (a.kind == NodeHandle::Kind::Attribute && anchorA != nullptr)
        {
            for (xmlAttrPtr cur = anchorA->properties; cur != nullptr; cur = cur->next)
            {
                if (cur == a.attr)
                {
                    return -1;
                }
                if (cur == b.attr)
                {
                    return 1;
                }
            }
        }
        if (a.kind == NodeHandle::Kind::Namespace)
        {
            return a.localName() < b.localName() ? -1 : 1;
        }
        return a.node < b.node ? -1 : 1;
    }

    if (anchorA != nullptr && anchorB != nullptr)
    {
        xmlNodePtr rootA = rootOf(anchorA);
        xmlNodePtr rootB = rootOf(anchorB);
        if (rootA != rootB)
        {
            return rootA < rootB ? -1 : 1;
        }
        if (isAncestor(anchorA, anchorB))
        {
            return -1;
        }
        if (isAncestor(anchorB, anchorA))
        {
            return 1;
        }
        int cmp = xmlXPathCmpNodes(anchorA, anchorB);
        if (cmp == 1)
        {
            return -1; // xmlXPathCmpNodes returns 1 when node1 is BEFORE node2
        }
        if (cmp == -1)
        {
            return 1;
        }
    }

    return anchorA < anchorB ? -1 : 1;
}

void sortAndDeduplicate(std::vector<NodeHandle> &nodes)
{
    if (nodes.size() <= 1)
    {
        return;
    }
    std::sort(nodes.begin(), nodes.end(), [](const NodeHandle &a, const NodeHandle &b) {
        return compareDocumentOrder(a, b) < 0;
    });
    nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
}

} // namespace lxml2::xpath
