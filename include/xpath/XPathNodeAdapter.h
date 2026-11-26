#pragma once

#include "Platform.h"
#include "xpath/XPathTypes.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace lxml2::xpath
{

enum class Axis
{
    Child,
    Descendant,
    Parent,
    Ancestor,
    FollowingSibling,
    PrecedingSibling,
    Following,
    Preceding,
    Attribute,
    Namespace,
    Self,
    DescendantOrSelf,
    AncestorOrSelf
};

[[nodiscard]] LXQ_API bool isReverseAxis(Axis axis) noexcept;

struct LXQ_API NodeTest
{
    enum class Kind
    {
        AnyNode,       // node()
        Text,          // text()
        Comment,       // comment()
        PI,            // processing-instruction(target?)
        Element,       // element(name?)
        Attribute,     // attribute(name?)
        Document,      // document-node()
        NamespaceNode, // namespace-node()
        Wildcard,      // *
        PrefixWildcard,// prefix:*
        LocalWildcard, // *:local
        Name,          // prefix:local or local
        EQName         // Q{uri}local
    };

    Kind kind{Kind::AnyNode};
    std::string prefix;
    std::string local;
    std::string nsUri;
    std::string typeName;
    std::shared_ptr<const NodeTest> innerTest;
};

[[nodiscard]] LXQ_API std::vector<NodeHandle> traverseAxis(const NodeHandle &origin, Axis axis);

[[nodiscard]] LXQ_API bool matchesNodeTest(
    const NodeHandle &node,
    const NodeTest &test,
    Axis axis,
    const std::unordered_map<std::string, std::string> &nsBindings);

[[nodiscard]] LXQ_API int compareDocumentOrder(const NodeHandle &a, const NodeHandle &b) noexcept;

LXQ_API void sortAndDeduplicate(std::vector<NodeHandle> &nodes);

} // namespace lxml2::xpath
