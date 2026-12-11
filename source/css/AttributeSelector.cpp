#include "css/AttributeSelector.h"
#include "RegexEngine.h"
#include "Node.h"
#include "Exceptions.h"
#ifdef LXQ_CSS_USE_RE2
#include <re2/re2.h>
#endif
#include <iomanip>
#include <sstream>

AttributeSelector::AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive)
    : AttributeSelector(_operator, key, value, sensitive, NsMode::None, "")
{
}

AttributeSelector::AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive,
                                     NsMode nsMode, std::string_view nsPrefix)
    : key_(toLower(key)), value_(sensitive ? toLower(value) : std::string(value)), operator_(_operator),
      icase_(sensitive), nsMode_(nsMode), nsPrefix_(nsPrefix)
{
	if (operator_ == Operator::Regex)
	{
		regex_ = lxml2::css::compileRegex(value, icase_);
	}
}

#ifdef LXQ_CSS_USE_RE2
AttributeSelector::~AttributeSelector() = default;
#endif

namespace
{
bool attrNamespaceMatches(lxq::NativeAttrPtr attr, Selector::NsMode nsMode, std::string_view nsPrefix) noexcept
{
	if (nsMode == Selector::NsMode::Any)
	{
		return true;
	}
	const std::string_view pfx = lxq::dom::attrPrefix(attr);
	if (nsMode == Selector::NsMode::None)
	{
		return pfx.empty() && lxq::dom::attrNamespaceUri(attr).empty();
	}
	return pfx == nsPrefix;
}

template <typename RegexT>
bool matchOperatorValue(AttributeSelector::Operator op, std::string_view sv, std::string_view target,
                        const RegexT &regex)
{
	switch (op)
	{
		case AttributeSelector::Operator::Equals:
			return target == sv;
		case AttributeSelector::Operator::Includes:
			return Includes(sv, target);
		case AttributeSelector::Operator::DashMatch:
			if (target == sv)
			{
				return true;
			}
			return sv.size() > target.size() && sv.substr(0, target.size()) == target && sv[target.size()] == '-';
		case AttributeSelector::Operator::Prefix:
			return sv.size() >= target.size() && sv.substr(0, target.size()) == target;
		case AttributeSelector::Operator::Suffix:
			return sv.size() >= target.size() && sv.substr(sv.size() - target.size()) == target;
		case AttributeSelector::Operator::SubString:
			return sv.find(target) != std::string_view::npos;
		case AttributeSelector::Operator::Regex:
			return lxml2::css::matchOptionalRegex(regex, sv);
		default:
			return false;
	}
}
} // namespace

bool AttributeSelector::matches(lxq::NativeNodePtr node) const
{
	if (!node || lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	lxq::NativeDocPtr doc = lxq::dom::ownerDoc(node);
	for (lxq::NativeAttrPtr attr = lxq::dom::firstAttr(node); attr != nullptr; attr = lxq::dom::nextAttr(attr))
	{
		const std::string_view attrName = lxq::dom::attrLocalName(attr);
		if (attrName.empty() || !attrNamespaceMatches(attr, nsMode_, nsPrefix_))
		{
			continue;
		}

		const std::string_view trimmedName = trimAscii(attrName);
		const bool hasInternalSpace = trimmedName.find_first_of(" \t\n\r\f\v") != std::string_view::npos;
		const bool nameMatches = hasInternalSpace ? (key_ == toLower(normalizeHtmlText(attrName)))
		                                          : asciiEqualCaseInsensitive(trimmedName, key_);
		if (!nameMatches)
		{
			continue;
		}

		if (operator_ == Operator::Exists)
		{
			return true;
		}

		std::string value(lxq::dom::attrValue(attr, doc));
		if (icase_ && operator_ != Operator::Regex)
		{
			for (char &c : value)
			{
				c = asciiToLower(c);
			}
		}

		if (matchOperatorValue(operator_, value, value_, regex_))
		{
			return true;
		}
	}
	return false;
}

std::string AttributeSelector::toString() const
{
	std::stringstream ss;

	ss << "[";
	if (nsMode_ == NsMode::Any)
	{
		ss << "*|";
	}
	else if (nsMode_ == NsMode::Prefix)
	{
		ss << nsPrefix_ << "|";
	}
	ss << key_;
	switch (operator_)
	{
		case Operator::Exists:
			return ss.str() + "]";
		case Operator::Equals:
			if (key_ == "id" && !icase_ && nsMode_ == NsMode::None)
			{
				return "#" + value_;
			}
			ss << "=";
			break;
		case Operator::Includes:
			if (key_ == "class" && !icase_ && nsMode_ == NsMode::None)
			{
				return "." + value_;
			}
			ss << "~=";
			break;
		case Operator::DashMatch:
			ss << "|=";
			break;
		case Operator::Prefix:
			ss << "^=";
			break;
		case Operator::Suffix:
			ss << "$=";
			break;
		case Operator::SubString:
			ss << "*=";
			break;
		case Operator::Regex:
			ss << "#=";
			break;
		default:
			break;
	}
	ss << std::quoted(value_);
	if (icase_)
	{
		ss << " i";
	}
	return ss.str() + "]";
}
