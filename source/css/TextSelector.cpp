#include "css/TextSelector.h"
#include "Node.h"
#include "Exceptions.h"

TextSelector::TextSelector(Operator _operator, std::string_view value)
	: value_(value), operator_(_operator)
{
	if (operator_ == Operator::Matches || operator_ == Operator::MatchesOwn)
	{
		if (value.length() > 512)
		{
			throw lxml2::InvalidSelectorException("Regex pattern exceeds maximum allowed length of 512 characters");
		}
		try
		{
			regex_ = std::regex(std::string(value), std::regex::ECMAScript);
		}
		catch (const std::regex_error &e)
		{
			throw lxml2::InvalidSelectorException(std::string("Invalid regular expression '") + std::string(value) + "': " + e.what());
		}
	}
}

bool TextSelector::matches(xmlNodePtr node) const
{
	if (!node || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	std::string text;
	switch (operator_)
	{
	case Operator::Contains:
		text = normalizeHtmlText(NodeText(node));
		break;
	case Operator::OwnContains:
		text = normalizeHtmlText(NodeOwnText(node));
		break;
	case Operator::Matches:
	{
		text = NodeText(node);
		if (regex_.has_value())
		{
			return std::regex_search(text, *regex_);
		}
		return false;
	}
	case Operator::MatchesOwn:
	{
		text = NodeOwnText(node);
		if (regex_.has_value())
		{
			return std::regex_search(text, *regex_);
		}
		return false;
	}
	default:
		return false;
	}

	text = toLower(text);
	return text.find(value_) != std::string::npos;
}

std::string TextSelector::toString() const
{
	switch (operator_)
	{
	case Operator::Contains:
		return ":contains(" + value_ + ")";
	case Operator::OwnContains:
		return ":contains-own(" + value_ + ")";
	case Operator::Matches:
		return ":matches(" + value_ + ")";
	case Operator::MatchesOwn:
		return ":matches-own(" + value_ + ")";
	default:
		return std::string();
	}
}
