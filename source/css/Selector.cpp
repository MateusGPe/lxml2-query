#include "css/Selector.h"
#include "Node.h"

Selector::NodeSet Selector::Filter(NodeSet nodes) const
{
	NodeSet result;
	for (xmlNodePtr node : nodes)
	{
		if (matches(node))
		{
			result.insert(node);
		}
	}
	return result;
}

Selector::NodeSet Selector::MatchAll(xmlNodePtr node) const
{
	NodeSet result;

	if (node == nullptr)
		return result;

	matchAllInto(node, result);
	return result;
}

Selector::NodeList Selector::MatchAllOrdered(xmlNodePtr node) const
{
	NodeList result;
	if (node == nullptr)
	{
		return result;
	}

	std::unordered_set<xmlNodePtr> seen;
	matchAllInto(node, result, seen);
	return result;
}

namespace
{
template <typename Visitor>
void traverseElements(xmlNodePtr root, const Selector &sel, Visitor &&visit)
{
	if (root == nullptr)
	{
		return;
	}

	std::vector<xmlNodePtr> stack;
	stack.reserve(256);
	stack.push_back(root);

	while (!stack.empty())
	{
		xmlNodePtr current = stack.back();
		stack.pop_back();

		if (sel.matches(current, root))
		{
			visit(current);
		}

		if (current->type == XML_ELEMENT_NODE)
		{
			std::vector<xmlNodePtr> children;
			for (xmlNodePtr child = current->children; child != nullptr; child = child->next)
			{
				if (child->type == XML_ELEMENT_NODE)
				{
					children.push_back(child);
				}
			}
			for (auto it = children.rbegin(); it != children.rend(); ++it)
			{
				stack.push_back(*it);
			}
		}
	}
}
} // namespace

void Selector::matchAllInto(xmlNodePtr node, NodeList &nodes, std::unordered_set<xmlNodePtr> &seen) const
{
	traverseElements(node, *this, [&](xmlNodePtr current) {
		if (seen.insert(current).second)
		{
			nodes.push_back(current);
		}
	});
}

void Selector::matchAllInto(xmlNodePtr node, NodeSet &nodes) const
{
	traverseElements(node, *this, [&](xmlNodePtr current) {
		nodes.insert(current);
	});
}