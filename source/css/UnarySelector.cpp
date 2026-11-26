#include "css/UnarySelector.h"

/*static inline void GetChildren(xmlNodePtr node, std::vector<xmlNodePtr> &stack)
{
	for (xmlNodePtr child = node->children; child != nullptr; child = child->next)
	{
		if (child->type == XML_ELEMENT_NODE)
		{
			stack.push_back(child);
		}
	}
}

bool UnarySelector::hasDescendantMatch(xmlNodePtr node, SelectorPtr selector) const
{
	std::vector<xmlNodePtr> stack;
	stack.reserve(128);
	GetChildren(node, stack);

	while (!stack.empty())
	{
		xmlNodePtr current = stack.back();
		stack.pop_back();

		if (selector->matches(current))
		{
			return true;
		}

		if (current->type == XML_ELEMENT_NODE)
		{
			GetChildren(current, stack);
		}
	}
	return false;
}

bool UnarySelector::hasDescendantMatch(xmlNodePtr node, SelectorPtr selector) const
{
	for (xmlNodePtr child = node->children; child != nullptr; child = child->next)
	{
		if (child->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if (selector->matches(child))
		{
			return true;
		}
		if (hasDescendantMatch(child, selector))
		{
			return true;
		}
	}
	return false;
}
*/

static inline bool hasDescendantMatch(xmlNodePtr node, const SelectorPtr &selector, xmlNodePtr scope)
{
	if (node == nullptr || node->type != XML_ELEMENT_NODE || !selector)
	{
		return false;
	}

	std::vector<xmlNodePtr> stack;
	stack.reserve(256);
	stack.push_back(node);

	while (!stack.empty())
	{
		xmlNodePtr current = stack.back();
		stack.pop_back();

		for (xmlNodePtr child = current->children; child != nullptr; child = child->next)
		{
			if (child->type != XML_ELEMENT_NODE)
			{
				continue;
			}

			if (selector->matches(child, scope))
			{
				return true;
			}

			stack.push_back(child);
		}
	}

	return false;
}

static inline bool hasChildMatch(xmlNodePtr node, const SelectorPtr &selector, xmlNodePtr scope)
{
	if (node == nullptr || node->type != XML_ELEMENT_NODE || !selector)
	{
		return false;
	}

	for (xmlNodePtr child = node->children; child != nullptr; child = child->next)
	{
		if (child->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if (selector->matches(child, scope))
		{
			return true;
		}
	}
	return false;
}

static inline bool hasFollowingMatch(xmlNodePtr node, const SelectorPtr &selector, xmlNodePtr scope)
{
	if (node == nullptr || node->type != XML_ELEMENT_NODE || !selector)
	{
		return false;
	}

	for (xmlNodePtr sib = node->next; sib != nullptr; sib = sib->next)
	{
		if (sib->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if (selector->matches(sib, scope) || hasDescendantMatch(sib, selector, scope))
		{
			return true;
		}
	}
	return false;
}

bool UnarySelector::matches(xmlNodePtr node) const
{
	return matches(node, nullptr);
}

bool UnarySelector::matches(xmlNodePtr node, xmlNodePtr scope) const
{
	if (!node || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	switch (operator_)
	{
	case Operator::Not:
		return selector_ && !selector_->matches(node, scope);
	case Operator::Is:
	case Operator::Where:
		return selector_ ? selector_->matches(node, scope) : false;
	case Operator::HasDescendant:
		if (!selector_ || node->children == nullptr)
		{
			return false;
		}
		return hasDescendantMatch(node, selector_, scope);
	case Operator::HasChild:
		return selector_ && hasChildMatch(node, selector_, scope);
	case Operator::HasRelative:
		for (const auto &branch : branches_)
		{
			if (!branch.selector)
			{
				continue;
			}
			if (branch.combinator == '+' || branch.combinator == '~')
			{
				if (hasFollowingMatch(node, branch.selector, node))
				{
					return true;
				}
			}
			else
			{
				if (node->children != nullptr && hasDescendantMatch(node, branch.selector, node))
				{
					return true;
				}
			}
		}
		return false;
	default:
		return false;
	}
}

std::string UnarySelector::toString() const
{
	std::string inner = selector_ ? selector_->toString() : "";
	switch (operator_)
	{
	case Operator::Not:
		return ":not(" + inner + ")";
	case Operator::Is:
		return ":is(" + inner + ")";
	case Operator::Where:
		return ":where(" + inner + ")";
	case Operator::HasDescendant:
		return ":has(" + inner + ")";
	case Operator::HasChild:
		return ":has-child(" + inner + ")";
	case Operator::HasRelative:
	{
		std::string result = ":has(";
		for (std::size_t i = 0; i < branches_.size(); ++i)
		{
			if (i > 0)
			{
				result += ", ";
			}
			result += branches_[i].display;
		}
		result += ")";
		return result;
	}
	default:
		break;
	}
	return std::string();
}
