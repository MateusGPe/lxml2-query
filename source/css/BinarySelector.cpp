#include "css/BinarySelector.h"

static inline bool descendant(const SelectorPtr &lselector_, const SelectorPtr &rselector_, lxq::NativeNodePtr node,
                              lxq::NativeNodePtr scope)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node, scope) ||
	    lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	for (lxq::NativeNodePtr parent = lxq::dom::parent(node); parent != nullptr; parent = lxq::dom::parent(parent))
	{
		if (lxq::dom::nodeType(parent) == lxq::NodeType::Element && lselector_->matches(parent, scope))
		{
			return true;
		}
	}
	return false;
}

static inline bool adjacent(const SelectorPtr &lselector_, const SelectorPtr &rselector_, lxq::NativeNodePtr node,
                            bool adjacent_, lxq::NativeNodePtr scope)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node, scope) ||
	    lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	for (lxq::NativeNodePtr sibling = lxq::dom::prevSibling(node); sibling; sibling = lxq::dom::prevSibling(sibling))
	{
		if (lxq::dom::nodeType(sibling) != lxq::NodeType::Element)
		{
			continue;
		}
		if (adjacent_)
		{
			return lselector_->matches(sibling, scope);
		}
		if (lselector_->matches(sibling, scope))
		{
			return true;
		}
	}
	return false;
}

bool BinarySelector::matches(lxq::NativeNodePtr node) const
{
	return matches(node, nullptr);
}

bool BinarySelector::matches(lxq::NativeNodePtr node, lxq::NativeNodePtr scope) const
{
	if (!node || lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	switch (operator_)
	{
		case Operator::Union:
		{
			if (lselector_ && lselector_->matches(node, scope))
			{
				return true;
			}
			return rselector_ && rselector_->matches(node, scope);
		}
		case Operator::Intersection:
			if (!lselector_ || !lselector_->matches(node, scope))
			{
				return false;
			}
			return rselector_ && rselector_->matches(node, scope);
		case Operator::Child:
		{
			lxq::NativeNodePtr p = lxq::dom::parent(node);
			if (!rselector_ || !rselector_->matches(node, scope) || p == nullptr)
			{
				return false;
			}
			if (lxq::dom::nodeType(p) != lxq::NodeType::Element)
			{
				return false;
			}
			return lselector_ && lselector_->matches(p, scope);
		}
		case Operator::Descendant:
			return descendant(lselector_, rselector_, node, scope);
		case Operator::Adjacent:
			return adjacent(lselector_, rselector_, node, adjacent_, scope);
		default:
			return false;
	}

	return false;
}

std::string BinarySelector::toString() const
{
	std::string lstr = lselector_ ? lselector_->toString() : "";
	std::string rstr = rselector_ ? rselector_->toString() : "";
	switch (operator_)
	{
		case Operator::Union:
			return lstr + ", " + rstr;
		case Operator::Intersection:
		case Operator::Descendant:
			return lstr + " " + rstr;
		case Operator::Child:
			return lstr + " > " + rstr;
		case Operator::Adjacent:
			return lstr + (adjacent_ ? " + " : " ~ ") + rstr;
		default:
			break;
	}
	return {};
}
