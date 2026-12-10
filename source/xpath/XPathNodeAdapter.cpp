#include "xpath/XPathNodeAdapter.h"
#include "Helpers.h"

#ifdef LXQ_BACKEND_LIBXML2
#include <libxml/xpathInternals.h>
#endif

#include <algorithm>

namespace lxml2::xpath
{

namespace
{

#ifdef LXQ_BACKEND_LIBXML2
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
#endif

void collectDescendants(lxq::NativeNodePtr parent, std::vector<NodeHandle> &out)
{
    if (parent == nullptr)
    {
        return;
    }
    std::vector<lxq::NativeNodePtr> stack;
    for (lxq::NativeNodePtr child = lxq::dom::lastChild(parent); child != nullptr; child = lxq::dom::prevSibling(child))
    {
        stack.push_back(child);
    }
    while (!stack.empty())
    {
        lxq::NativeNodePtr cur = stack.back();
        stack.pop_back();
        NodeHandle h = NodeHandle::fromNativeNode(cur);
        if (h.isValid())
        {
            out.push_back(h);
        }
        if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
        {
            for (lxq::NativeNodePtr child = lxq::dom::lastChild(cur); child != nullptr; child = lxq::dom::prevSibling(child))
            {
                stack.push_back(child);
            }
        }
    }
}

void collectDescendantsReverse(lxq::NativeNodePtr parent, std::vector<NodeHandle> &out)
{
    if (parent == nullptr)
    {
        return;
    }
    struct Frame
    {
        lxq::NativeNodePtr node;
        bool expanded;
    };
    std::vector<Frame> stack;
    for (lxq::NativeNodePtr child = lxq::dom::firstChild(parent); child != nullptr; child = lxq::dom::nextSibling(child))
    {
        stack.push_back({child, false});
    }
    while (!stack.empty())
    {
        Frame frame = stack.back();
        stack.pop_back();
        if (frame.expanded || lxq::dom::nodeType(frame.node) != lxq::NodeType::Element)
        {
            NodeHandle h = NodeHandle::fromNativeNode(frame.node);
            if (h.isValid())
            {
                out.push_back(h);
            }
        }
        else
        {
            stack.push_back({frame.node, true});
            for (lxq::NativeNodePtr child = lxq::dom::firstChild(frame.node); child != nullptr; child = lxq::dom::nextSibling(child))
            {
                stack.push_back({child, false});
            }
        }
    }
}

bool isAncestor(lxq::NativeNodePtr ancestor, lxq::NativeNodePtr node) noexcept
{
    for (lxq::NativeNodePtr cur = node ? lxq::dom::parent(node) : nullptr; cur != nullptr; cur = lxq::dom::parent(cur))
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

lxq::NativeNodePtr anchorNode(const NodeHandle &h) noexcept
{
    return h.node;
}

lxq::NativeNodePtr rootOf(lxq::NativeNodePtr node) noexcept
{
    lxq::NativeNodePtr cur = node;
    while (cur != nullptr && lxq::dom::parent(cur) != nullptr)
    {
        cur = lxq::dom::parent(cur);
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
        const std::string uri = node.namespaceUri();
    return uri.empty() || (node.isHtml() && uri == "http://www.w3.org/1999/xhtml");
    }
    auto it = nsBindings.find("");
    if (it != nsBindings.end())
    {
        return node.namespaceUri() == it->second;
    }
    const std::string uri = node.namespaceUri();
    return uri.empty() || (node.isHtml() && uri == "http://www.w3.org/1999/xhtml");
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
            for (lxq::NativeNodePtr child = lxq::dom::firstChild(origin.node); child != nullptr; child = lxq::dom::nextSibling(child))
            {
                NodeHandle h = NodeHandle::fromNativeNode(child);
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
            for (lxq::NativeNodePtr sib = lxq::dom::nextSibling(origin.node); sib != nullptr; sib = lxq::dom::nextSibling(sib))
            {
                NodeHandle h = NodeHandle::fromNativeNode(sib);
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
            for (lxq::NativeNodePtr sib = lxq::dom::prevSibling(origin.node); sib != nullptr; sib = lxq::dom::prevSibling(sib))
            {
                NodeHandle h = NodeHandle::fromNativeNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::Following:
    {
        lxq::NativeNodePtr cur = origin.node;
        if (origin.kind == NodeHandle::Kind::Attribute || origin.kind == NodeHandle::Kind::Namespace)
        {
            const lxq::NodeType ct = lxq::dom::nodeType(cur);
            if (cur != nullptr && (ct == lxq::NodeType::Element || ct == lxq::NodeType::Document || ct == lxq::NodeType::HtmlDocument))
            {
                collectDescendants(cur, out);
            }
        }
        while (cur != nullptr)
        {
            for (lxq::NativeNodePtr sib = lxq::dom::nextSibling(cur); sib != nullptr; sib = lxq::dom::nextSibling(sib))
            {
                NodeHandle h = NodeHandle::fromNativeNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
                if (lxq::dom::nodeType(sib) == lxq::NodeType::Element)
                {
                    collectDescendants(sib, out);
                }
            }
            cur = lxq::dom::parent(cur);
        }
        break;
    }

    case Axis::Preceding:
    {
        lxq::NativeNodePtr cur = origin.node;
        while (cur != nullptr)
        {
            for (lxq::NativeNodePtr sib = lxq::dom::prevSibling(cur); sib != nullptr; sib = lxq::dom::prevSibling(sib))
            {
                if (lxq::dom::nodeType(sib) == lxq::NodeType::Element)
                {
                    collectDescendantsReverse(sib, out);
                }
                NodeHandle h = NodeHandle::fromNativeNode(sib);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
            cur = lxq::dom::parent(cur);
        }
        break;
    }

    case Axis::Attribute:
        if (origin.kind == NodeHandle::Kind::Element && origin.node != nullptr)
        {
            for (lxq::NativeAttrPtr a = lxq::dom::firstAttr(origin.node); a != nullptr; a = lxq::dom::nextAttr(a))
            {
                NodeHandle h = NodeHandle::fromNativeAttr(a);
                if (h.isValid())
                {
                    out.push_back(h);
                }
            }
        }
        break;

    case Axis::Namespace:
#ifdef LXQ_BACKEND_LIBXML2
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
#endif
        break;
    default:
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
            lxq::NativeNodePtr docNode = node.node;
            if (docNode == nullptr)
            {
                return false;
            }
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
            return matchesNodeTest(NodeHandle::fromNativeNode(singleElem), *test.innerTest, Axis::Child, nsBindings);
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
        const std::string uri = node.namespaceUri();
        const bool nsOk = (uri == test.nsUri) ||
                          (test.nsUri.empty() && node.isHtml() && uri == "http://www.w3.org/1999/xhtml");
        return nsOk &&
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
                const std::string uri = node.namespaceUri();
    return uri.empty() || (node.isHtml() && uri == "http://www.w3.org/1999/xhtml");
            }
            auto it = nsBindings.find("");
            if (it != nsBindings.end())
            {
                return node.namespaceUri() == it->second;
            }
            const std::string uri = node.namespaceUri();
    return uri.empty() || (node.isHtml() && uri == "http://www.w3.org/1999/xhtml");
        }

        auto it = nsBindings.find(test.prefix);
        if (it != nsBindings.end())
        {
            return node.namespaceUri() == it->second;
        }
        return node.prefix() == test.prefix;
    }
    default:
        break;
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

    lxq::NativeDocPtr docA = a.ownerDocument();
    lxq::NativeDocPtr docB = b.ownerDocument();
    if (docA != docB)
    {
        return docA < docB ? -1 : 1;
    }

    lxq::NativeNodePtr anchorA = anchorNode(a);
    lxq::NativeNodePtr anchorB = anchorNode(b);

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
            for (lxq::NativeAttrPtr cur = lxq::dom::firstAttr(anchorA); cur != nullptr; cur = lxq::dom::nextAttr(cur))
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
        lxq::NativeNodePtr rootA = rootOf(anchorA);
        lxq::NativeNodePtr rootB = rootOf(anchorB);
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
#ifdef LXQ_BACKEND_LIBXML2
        int cmp = xmlXPathCmpNodes(anchorA, anchorB);
        if (cmp == 1)
        {
            return -1; // xmlXPathCmpNodes returns 1 when node1 is BEFORE node2
        }
        if (cmp == -1)
        {
            return 1;
        }
#else
        std::vector<lxq::NativeNodePtr> pathA;
        std::vector<lxq::NativeNodePtr> pathB;
        for (lxq::NativeNodePtr cur = anchorA; cur != nullptr; cur = lxq::dom::parent(cur))
        {
            pathA.push_back(cur);
        }
        for (lxq::NativeNodePtr cur = anchorB; cur != nullptr; cur = lxq::dom::parent(cur))
        {
            pathB.push_back(cur);
        }
        std::size_t ia = pathA.size();
        std::size_t ib = pathB.size();
        while (ia > 0 && ib > 0 && pathA[ia - 1] == pathB[ib - 1])
        {
            --ia;
            --ib;
        }
        if (ia > 0 && ib > 0)
        {
            lxq::NativeNodePtr childA = pathA[ia - 1];
            lxq::NativeNodePtr childB = pathB[ib - 1];
            for (lxq::NativeNodePtr sib = lxq::dom::nextSibling(childA); sib != nullptr; sib = lxq::dom::nextSibling(sib))
            {
                if (sib == childB)
                {
                    return -1;
                }
            }
            return 1;
        }
#endif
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
