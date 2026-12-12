#include "css/Selector.h"
#include "Node.h"

namespace
{
template <typename Visitor> void traverseElements(lxq::NativeNodePtr root, const Selector &sel, Visitor &&visit)
{
	if (root == nullptr)
	{
		return;
	}

	lxq::NativeNodePtr cur = root;
	while (cur != nullptr)
	{
		const lxq::NodeType type = lxq::dom::nodeType(cur);
		if (type == lxq::NodeType::Element && sel.matches(cur, root))
		{
			visit(cur);
		}
		lxq::NativeNodePtr child = (cur == root || type == lxq::NodeType::Element) ? lxq::dom::firstChild(cur) : nullptr;
		if (child != nullptr)
		{
			cur = child;
		}
		else
		{
			while (cur != root && cur != nullptr && lxq::dom::nextSibling(cur) == nullptr)
			{
				cur = lxq::dom::parent(cur);
			}
			if (cur == root || cur == nullptr)
			{
				break;
			}
			cur = lxq::dom::nextSibling(cur);
		}
	}
}
} // namespace

Selector::NodeSet Selector::Filter(const NodeSet &nodes) const
{
	NodeSet result;
	for (lxq::NativeNodePtr node : nodes)
	{
		if (matches(node))
		{
			result.insert(node);
		}
	}
	return result;
}

Selector::NodeSet Selector::MatchAll(lxq::NativeNodePtr node) const
{
	NodeSet result;

	if (node == nullptr)
	{
		return result;
	}

	matchAllInto(node, result);
	return result;
}

Selector::NodeList Selector::MatchAllOrdered(lxq::NativeNodePtr node) const
{
	NodeList result;
	if (node == nullptr)
	{
		return result;
	}

	traverseElements(node, *this, [&](lxq::NativeNodePtr current) { result.push_back(current); });
	return result;
}

void Selector::matchAllInto(lxq::NativeNodePtr node, NodeList &nodes,
                            std::unordered_set<lxq::NativeNodePtr> &seen) const
{
	traverseElements(node, *this,
	                 [&](lxq::NativeNodePtr current)
	                 {
		                 if (seen.insert(current).second)
		                 {
			                 nodes.push_back(current);
		                 }
	                 });
}

void Selector::matchAllInto(lxq::NativeNodePtr node, NodeSet &nodes) const
{
	traverseElements(node, *this, [&](lxq::NativeNodePtr current) { nodes.insert(current); });
}
