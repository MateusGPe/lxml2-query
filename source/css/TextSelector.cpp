#include "css/TextSelector.h"
#include "RegexEngine.h"
#include "Node.h"
#include "Exceptions.h"
#ifdef LXQ_CSS_USE_RE2
#include <re2/re2.h>
#endif

TextSelector::TextSelector(Operator _operator, std::string_view value) : value_(value), operator_(_operator)
{
	if (operator_ == Operator::Matches || operator_ == Operator::MatchesOwn)
	{
		regex_ = lxml2::css::compileRegex(value, false);
	}
}

#ifdef LXQ_CSS_USE_RE2
TextSelector::~TextSelector() = default;
#endif

bool TextSelector::matches(lxq::NativeNodePtr node) const
{
	if (!node || lxq::dom::nodeType(node) != lxq::NodeType::Element)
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
			return lxml2::css::matchOptionalRegex(regex_, NodeText(node));
		case Operator::MatchesOwn:
			return lxml2::css::matchOptionalRegex(regex_, NodeOwnText(node));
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
			return {};
	}
}
