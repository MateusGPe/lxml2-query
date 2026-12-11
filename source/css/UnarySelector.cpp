#include "css/UnarySelector.h"

static inline bool hasDescendantMatch(lxq::NativeNodePtr node, const SelectorPtr &selector, lxq::NativeNodePtr scope)
{
	if (node == nullptr || lxq::dom::nodeType(node) != lxq::NodeType::Element || !selector)
	{
		return false;
	}

	std::vector<lxq::NativeNodePtr> stack;
	stack.reserve(256);
	stack.push_back(node);

	while (!stack.empty())
	{
		lxq::NativeNodePtr current = stack.back();
		stack.pop_back();

		for (lxq::NativeNodePtr child = lxq::dom::firstChild(current); child != nullptr;
		     child = lxq::dom::nextSibling(child))
		{
			if (lxq::dom::nodeType(child) != lxq::NodeType::Element)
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

static inline bool hasChildMatch(lxq::NativeNodePtr node, const SelectorPtr &selector, lxq::NativeNodePtr scope)
{
	if (node == nullptr || lxq::dom::nodeType(node) != lxq::NodeType::Element || !selector)
	{
		return false;
	}

	for (lxq::NativeNodePtr child = lxq::dom::firstChild(node); child != nullptr; child = lxq::dom::nextSibling(child))
	{
		if (lxq::dom::nodeType(child) != lxq::NodeType::Element)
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

static inline bool hasFollowingMatch(lxq::NativeNodePtr node, const SelectorPtr &selector, lxq::NativeNodePtr scope)
{
	if (node == nullptr || lxq::dom::nodeType(node) != lxq::NodeType::Element || !selector)
	{
		return false;
	}

	for (lxq::NativeNodePtr sib = lxq::dom::nextSibling(node); sib != nullptr; sib = lxq::dom::nextSibling(sib))
	{
		if (lxq::dom::nodeType(sib) != lxq::NodeType::Element)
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

bool UnarySelector::matches(lxq::NativeNodePtr node) const
{
	return matches(node, nullptr);
}

bool UnarySelector::matches(lxq::NativeNodePtr node, lxq::NativeNodePtr scope) const
{
	if (!node || lxq::dom::nodeType(node) != lxq::NodeType::Element)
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
			if (!selector_ || lxq::dom::firstChild(node) == nullptr)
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
					if (lxq::dom::firstChild(node) != nullptr && hasDescendantMatch(node, branch.selector, node))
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
	return {};
}
