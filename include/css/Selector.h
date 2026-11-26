#pragma once

#include "../Platform.h"
#include <libxml/HTMLparser.h>
#include <libxml/tree.h>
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

    using NodeSet = std::set<xmlNodePtr>;
    using NodeList = std::vector<xmlNodePtr>;

    Selector() = default;
    virtual bool matches(xmlNodePtr node) const { return node != nullptr && node->type == XML_ELEMENT_NODE; }
    virtual bool matches(xmlNodePtr node, xmlNodePtr /*scope*/) const { return matches(node); }
    virtual std::string toString() const { return "*"; }
    virtual NodeSet Filter(NodeSet nodes) const;
    virtual NodeSet MatchAll(xmlNodePtr node) const;
    virtual NodeList MatchAllOrdered(xmlNodePtr node) const;
    virtual ~Selector() = default;

protected:
    void matchAllInto(xmlNodePtr node, NodeSet &nodes) const;
    void matchAllInto(xmlNodePtr node, NodeList &nodes, std::unordered_set<xmlNodePtr> &seen) const;
};

using SelectorPtr = std::shared_ptr<Selector>;
