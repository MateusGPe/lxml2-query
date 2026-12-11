#include "css/Selector.h"
#include "Node.h"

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

	lxq::NativeNodePtr cur = node;
	while (cur != nullptr)
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element && matches(cur, node))
		{
			result.push_back(cur);
		}
		if (lxq::NativeNodePtr child = lxq::dom::firstChild(cur))
		{
			cur = child;
		}
		else
		{
			while (cur != node && cur != nullptr && lxq::dom::nextSibling(cur) == nullptr)
			{
				cur = lxq::dom::parent(cur);
			}
			if (cur == node || cur == nullptr)
			{
				break;
			}
			cur = lxq::dom::nextSibling(cur);
		}
	}
	return result;
}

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
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element && sel.matches(cur, root))
		{
			visit(cur);
		}
		if (lxq::NativeNodePtr child = lxq::dom::firstChild(cur))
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