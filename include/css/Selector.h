#pragma once

#include "../Platform.h"
#include "../DomBackend.h"
#include <set>
#include <vector>
#include <unordered_set>

#include <string>
#include <regex>
#include <memory>

class LXQ_API Selector
{
public:
    enum class NsMode
    {
        Any,
        None,
        Prefix
    };

    using NodeSet = std::set<lxq::NativeNodePtr>;
    using NodeList = std::vector<lxq::NativeNodePtr>;

    Selector() = default;
    virtual bool matches(lxq::NativeNodePtr node) const { return node != nullptr && lxq::dom::nodeType(node) == lxq::NodeType::Element; }
    virtual bool matches(lxq::NativeNodePtr node, lxq::NativeNodePtr /*scope*/) const { return matches(node); }
    virtual std::string toString() const { return "*"; }
    virtual NodeSet Filter(NodeSet nodes) const;
    virtual NodeSet MatchAll(lxq::NativeNodePtr node) const;
    virtual NodeList MatchAllOrdered(lxq::NativeNodePtr node) const;
    virtual ~Selector() = default;

protected:
    void matchAllInto(lxq::NativeNodePtr node, NodeSet &nodes) const;
    void matchAllInto(lxq::NativeNodePtr node, NodeList &nodes, std::unordered_set<lxq::NativeNodePtr> &seen) const;
};

using SelectorPtr = std::shared_ptr<Selector>;
