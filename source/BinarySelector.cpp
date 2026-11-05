#include "BinarySelector.h"

static inline bool descendant(SelectorPtr lselector_, SelectorPtr rselector_, xmlNodePtr node)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node) || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	for (xmlNodePtr parent = node->parent; parent != nullptr; parent = parent->parent)
	{
		if (parent->type == XML_ELEMENT_NODE && lselector_->matches(parent))
		{
			return true;
		}
	}
	return false;
}

static inline bool adjacent(SelectorPtr lselector_, SelectorPtr rselector_, xmlNodePtr node, bool adjacent_)
{
	if (!lselector_ || !rselector_ || !rselector_->matches(node) || node->type != XML_ELEMENT_NODE)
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
			return lselector_->matches(sibling);
		}
		if (lselector_->matches(sibling))
		{
			return true;
		}
	}
	return false;
}

bool BinarySelector::matches(xmlNodePtr node) const
{
	if (!node || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	switch (operator_)
	{
	case Operator::Union:
	{
		if (lselector_ && lselector_->matches(node))
		{
			return true;
		}
		return rselector_ && rselector_->matches(node);
	}
	case Operator::Intersection:
		if (!lselector_ || !lselector_->matches(node))
		{
			return false;
		}
		return rselector_ && rselector_->matches(node);
	case Operator::Child:
		if (!rselector_ || !rselector_->matches(node) || node->parent == nullptr)
		{
			return false;
		}
		if (node->parent->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		return lselector_ && lselector_->matches(node->parent);
	case Operator::Descendant:
		return descendant(lselector_, rselector_, node);
	case Operator::Adjacent:
		return adjacent(lselector_, rselector_, node, adjacent_);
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
