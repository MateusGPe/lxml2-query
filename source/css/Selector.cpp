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

void Selector::matchAllInto(xmlNodePtr node, NodeList &nodes, std::unordered_set<xmlNodePtr> &seen) const
{
	if (node == nullptr)
	{
		return;
	}

	std::vector<xmlNodePtr> stack;
	stack.reserve(256);
	stack.push_back(node);

	while (!stack.empty())
	{
		xmlNodePtr current = stack.back();
		stack.pop_back();

		if (matches(current, node))
		{
			if (seen.insert(current).second)
			{
				nodes.push_back(current);
			}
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

void Selector::matchAllInto(xmlNodePtr node, NodeSet &nodes) const
{
	if (node == nullptr)
	{
		return;
	}

	std::vector<xmlNodePtr> stack;
	stack.reserve(256);
	stack.push_back(node);

	while (!stack.empty())
	{
		xmlNodePtr current = stack.back();
		stack.pop_back();

		if (matches(current, node))
		{
			nodes.insert(current);
		}

		if (current->type == XML_ELEMENT_NODE)
		{
			for (xmlNodePtr child = current->children; child != nullptr; child = child->next)
			{
				if (child->type == XML_ELEMENT_NODE)
				{
					stack.push_back(child);
				}
			}
		}
	}
}