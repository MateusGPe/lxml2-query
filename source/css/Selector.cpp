#include "css/Selector.h"
#include "Node.h"

Selector::NodeSet Selector::Filter(NodeSet nodes) const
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
		return result;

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

	std::unordered_set<lxq::NativeNodePtr> seen;
	matchAllInto(node, result, seen);
	return result;
}

namespace
{
template <typename Visitor>
void traverseElements(lxq::NativeNodePtr root, const Selector &sel, Visitor &&visit)
{
	if (root == nullptr)
	{
		return;
	}

	std::vector<lxq::NativeNodePtr> stack;
	stack.reserve(256);
	stack.push_back(root);

	while (!stack.empty())
	{
		lxq::NativeNodePtr current = stack.back();
		stack.pop_back();

		if (sel.matches(current, root))
		{
			visit(current);
		}

		if (lxq::dom::nodeType(current) == lxq::NodeType::Element)
		{
			for (lxq::NativeNodePtr child = lxq::dom::lastChild(current); child != nullptr; child = lxq::dom::prevSibling(child))
			{
				if (lxq::dom::nodeType(child) == lxq::NodeType::Element)
				{
					stack.push_back(child);
				}
			}
		}
	}
}
} // namespace

void Selector::matchAllInto(lxq::NativeNodePtr node, NodeList &nodes, std::unordered_set<lxq::NativeNodePtr> &seen) const
{
	traverseElements(node, *this, [&](lxq::NativeNodePtr current) {
		if (seen.insert(current).second)
		{
			nodes.push_back(current);
		}
	});
}

void Selector::matchAllInto(lxq::NativeNodePtr node, NodeSet &nodes) const
{
	traverseElements(node, *this, [&](lxq::NativeNodePtr current) {
		nodes.insert(current);
	});
}