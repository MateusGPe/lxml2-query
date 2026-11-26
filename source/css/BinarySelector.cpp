#include "css/BinarySelector.h"

static inline bool descendant(SelectorPtr lselector_, SelectorPtr rselector_, xmlNodePtr node, xmlNodePtr scope)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node, scope) || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	for (xmlNodePtr parent = node->parent; parent != nullptr; parent = parent->parent)
	{
		if (parent->type == XML_ELEMENT_NODE && lselector_->matches(parent, scope))
		{
			return true;
		}
	}
	return false;
}

static inline bool adjacent(SelectorPtr lselector_, SelectorPtr rselector_, xmlNodePtr node, bool adjacent_, xmlNodePtr scope)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node, scope) || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	for (xmlNodePtr sibling = node->prev; sibling; sibling = sibling->prev)
	{
		if (sibling->type != XML_ELEMENT_NODE)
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

bool BinarySelector::matches(xmlNodePtr node) const
{
	return matches(node, nullptr);
}

bool BinarySelector::matches(xmlNodePtr node, xmlNodePtr scope) const
{
	if (!node || node->type != XML_ELEMENT_NODE)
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
		if (!rselector_ || !rselector_->matches(node, scope) || node->parent == nullptr)
		{
			return false;
		}
		if (node->parent->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		return lselector_ && lselector_->matches(node->parent, scope);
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
		return lstr + " " + rstr;
	case Operator::Descendant:
		return lstr + " " + rstr;
	case Operator::Child:
		return lstr + " > " + rstr;
	case Operator::Adjacent:
		return lstr + (adjacent_ ? " + " : " ~ ") + rstr;
	default:
		break;
	}
	return std::string();
}
