#include "TagSelector.h"
#include "Node.h"

#include <cstdint>
#include <iostream>
#include <iomanip>
#include <sstream>

namespace
{
	static const std::unordered_map<std::string_view, bool> togglabe{
		{"optgroup", true},
		{"menuitem", true},
		{"fieldset", true},
		{"button", false},
		{"input", false},
		{"select", false},
		{"textarea", false},
		{"option", false},
	};
}

static inline std::vector<std::string> splitSubtags(std::string_view s)
{
	std::vector<std::string> parts;
	std::size_t start = 0;
	while (start <= s.size())
	{
		std::size_t dash = s.find('-', start);
		if (dash == std::string_view::npos)
		{
			parts.push_back(toLower(s.substr(start)));
			break;
		}
		parts.push_back(toLower(s.substr(start, dash - start)));
		start = dash + 1;
	}
	return parts;
}

static inline bool langRangeMatches(std::string_view lang, std::string_view range)
{
	if (lang.empty() || range.empty())
	{
		return false;
	}
	auto langTags = splitSubtags(lang);
	auto rangeTags = splitSubtags(range);
	if (langTags.empty() || rangeTags.empty())
	{
		return false;
	}

	if (rangeTags[0] != "*" && rangeTags[0] != langTags[0])
	{
		return false;
	}

	std::size_t li = 1;
	std::size_t ri = 1;
	while (ri < rangeTags.size())
	{
		if (rangeTags[ri] == "*")
		{
			ri++;
			continue;
		}
		if (li >= langTags.size())
		{
			return false;
		}
		if (rangeTags[ri] == langTags[li])
		{
			ri++;
			li++;
		}
		else if (langTags[li].size() == 1)
		{
			return false;
		}
		else
		{
			li++;
		}
	}
	return true;
}

static inline std::optional<std::string> getNodeLang(xmlNodePtr node)
{
	for (xmlNodePtr cur = node; cur != nullptr; cur = cur->parent)
	{
		if (cur->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		for (xmlAttr *attr = cur->properties; attr != nullptr; attr = attr->next)
		{
			if (!attr->name)
			{
				continue;
			}
			std::string name = toLower(reinterpret_cast<const char *>(attr->name));
			if (name == "lang" && (attr->ns == nullptr || (attr->ns->prefix != nullptr && toLower(reinterpret_cast<const char *>(attr->ns->prefix)) == "xml")))
			{
				return GetPropNodeValue(cur->doc, attr->children);
			}
		}
	}
	return std::nullopt;
}

static inline bool langMatches(xmlNodePtr node, std::string_view singleRange, const std::vector<std::string> &ranges)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	auto nodeLang = getNodeLang(node);
	if (!nodeLang.has_value() || nodeLang->empty())
	{
		return false;
	}

	if (!ranges.empty())
	{
		for (const auto &r : ranges)
		{
			if (langRangeMatches(*nodeLang, r))
			{
				return true;
			}
		}
		return false;
	}

	return langRangeMatches(*nodeLang, singleRange);
}

static inline bool dirMatches(xmlNodePtr node, std::string_view expectedDir)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	for (xmlNodePtr cur = node; cur != nullptr; cur = cur->parent)
	{
		if (cur->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		auto dirAttr = GetAttributeValue(cur, "dir");
		if (dirAttr.has_value() && !dirAttr->empty())
		{
			std::string val = toLower(*dirAttr);
			if (val == "ltr" || val == "rtl")
			{
				return val == expectedDir;
			}
			if (val == "auto")
			{
				return false;
			}
		}
	}
	return false;
}

static inline bool hasLegendInPreviousSiblings(xmlNodePtr node)
{
	for (xmlNodePtr cur = node->prev; cur != nullptr; cur = cur->prev)
	{
		if (cur->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if (IsEqualElement(cur, "legend"))
		{
			return true;
		}
	}
	return false;
}

static inline bool inDisabledFieldset(xmlNodePtr node)
{
	for (xmlNodePtr cur = node; cur != nullptr && cur->parent != nullptr; cur = cur->parent)
	{
		if (cur->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if ((IsEqualElement(cur->parent, "fieldset")) && (xmlHasProp(cur->parent, (const xmlChar *)"disabled") != nullptr))
		{
			if (!IsEqualElement(cur, "legend") || hasLegendInPreviousSiblings(cur))
			{
				return true;
			}
		}
	}
	return false;
}

static inline bool disabledMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	auto it = togglabe.find(getLowerElementName(node));
	if (it == togglabe.end())
	{
		return false;
	}

	if (xmlHasProp(node, (const xmlChar *)"disabled") != nullptr)
	{
		return true;
	}
	else if (it->second)
	{
		return false;
	}

	return inDisabledFieldset(node);
}

static inline bool enabledMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	auto it = togglabe.find(getLowerElementName(node));
	if (it == togglabe.end())
	{
		return false;
	}

	return !disabledMatch(node);
}

static inline bool checkedMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	if (IsEqualElement(node, "input") || IsEqualElement(node, "menuitem"))
	{
		std::string type = GetAttributeValue(node, "type").value_or("");
		if (type == "radio" || type == "checkbox")
		{
			return xmlHasProp(node, (const xmlChar *)"checked") != nullptr;
		}
	}
	else if (IsEqualElement(node, "option"))
	{
		return xmlHasProp(node, (const xmlChar *)"selected") != nullptr;
	}
	return false;
}

static inline bool isRequiredControl(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "select" || tag == "textarea")
	{
		return true;
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or("text"));
		return type != "hidden" && type != "button" && type != "submit" && type != "reset" && type != "image";
	}
	return false;
}

static inline bool isReadWrite(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	std::string tag = getLowerElementName(node);
	if (tag == "textarea")
	{
		return !disabledMatch(node) && xmlHasProp(node, BAD_CAST "readonly") == nullptr;
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or("text"));
		if (type == "hidden" || type == "range" || type == "color" || type == "checkbox" ||
			type == "radio" || type == "file" || type == "submit" || type == "reset" ||
			type == "button" || type == "image")
		{
			return false;
		}
		return !disabledMatch(node) && xmlHasProp(node, BAD_CAST "readonly") == nullptr;
	}

	for (xmlNodePtr cur = node; cur != nullptr; cur = cur->parent)
	{
		if (cur->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		auto ce = GetAttributeValue(cur, "contenteditable");
		if (ce.has_value())
		{
			std::string val = toLower(*ce);
			if (val.empty() || val == "true" || val == "plaintext-only")
			{
				return true;
			}
			if (val == "false")
			{
				return false;
			}
		}
	}
	return false;
}

static inline bool isPlaceholderShown(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag != "input" && tag != "textarea")
	{
		return false;
	}
	auto ph = GetAttributeValue(node, "placeholder");
	if (!ph.has_value() || ph->empty())
	{
		return false;
	}
	if (tag == "input")
	{
		auto val = GetAttributeValue(node, "value");
		return !val.has_value() || val->empty();
	}
	return NodeText(node).empty();
}

static inline xmlNodePtr findAncestorForm(xmlNodePtr node)
{
	for (xmlNodePtr cur = node->parent; cur != nullptr; cur = cur->parent)
	{
		if (cur->type == XML_ELEMENT_NODE && IsEqualElement(cur, "form"))
		{
			return cur;
		}
	}
	return nullptr;
}

static inline xmlNodePtr findSearchRoot(xmlNodePtr node)
{
	if (xmlNodePtr form = findAncestorForm(node))
	{
		return form;
	}
	return node->doc != nullptr ? xmlDocGetRootElement(node->doc) : nullptr;
}

static inline bool isSubmitButton(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "button")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or("submit"));
		return type == "submit";
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or(""));
		return type == "submit" || type == "image";
	}
	return false;
}

static inline xmlNodePtr findFirstSubmitButton(xmlNodePtr root, xmlNodePtr targetForm)
{
	if (root == nullptr)
	{
		return nullptr;
	}
	std::vector<xmlNodePtr> stack;
	stack.push_back(root);
	while (!stack.empty())
	{
		xmlNodePtr cur = stack.back();
		stack.pop_back();
		if (cur->type == XML_ELEMENT_NODE)
		{
			if (isSubmitButton(cur) && findAncestorForm(cur) == targetForm)
			{
				return cur;
			}
			std::vector<xmlNodePtr> children;
			for (xmlNodePtr c = cur->children; c != nullptr; c = c->next)
			{
				if (c->type == XML_ELEMENT_NODE)
				{
					children.push_back(c);
				}
			}
			for (auto it = children.rbegin(); it != children.rend(); ++it)
			{
				stack.push_back(*it);
			}
		}
	}
	return nullptr;
}

static inline bool isDefaultMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	if (checkedMatch(node))
	{
		return true;
	}
	if (isSubmitButton(node))
	{
		xmlNodePtr form = findAncestorForm(node);
		xmlNodePtr root = findSearchRoot(node);
		return findFirstSubmitButton(root, form) == node;
	}
	return false;
}

static inline bool isIndeterminateMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "progress")
	{
		return xmlHasProp(node, BAD_CAST "value") == nullptr;
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or(""));
		if (type == "checkbox")
		{
			return xmlHasProp(node, BAD_CAST "indeterminate") != nullptr;
		}
		if (type == "radio")
		{
			if (xmlHasProp(node, BAD_CAST "checked") != nullptr)
			{
				return false;
			}
			auto name = GetAttributeValue(node, "name");
			if (!name.has_value() || name->empty())
			{
				return true;
			}
			xmlNodePtr form = findAncestorForm(node);
			xmlNodePtr root = findSearchRoot(node);
			if (root == nullptr)
			{
				return true;
			}
			std::vector<xmlNodePtr> stack;
			stack.push_back(root);
			while (!stack.empty())
			{
				xmlNodePtr cur = stack.back();
				stack.pop_back();
				if (cur->type == XML_ELEMENT_NODE)
				{
					if (IsEqualElement(cur, "input") &&
						toLower(GetAttributeValue(cur, "type").value_or("")) == "radio" &&
						GetAttributeValue(cur, "name") == name &&
						findAncestorForm(cur) == form &&
						xmlHasProp(cur, BAD_CAST "checked") != nullptr)
					{
						return false;
					}
					for (xmlNodePtr c = cur->children; c != nullptr; c = c->next)
					{
						if (c->type == XML_ELEMENT_NODE)
						{
							stack.push_back(c);
						}
					}
				}
			}
			return true;
		}
	}
	return false;
}

static inline bool isBlankMatch(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "input")
	{
		auto val = GetAttributeValue(node, "value");
		return !val.has_value() || val->empty();
	}
	if (tag == "textarea")
	{
		return NodeText(node).empty();
	}
	return NodeIsEmpty(node);
}

static inline int getHeadingLevel(xmlNodePtr node)
{
	if (node->type != XML_ELEMENT_NODE)
	{
		return 0;
	}
	std::string tag = getLowerElementName(node);
	if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6')
	{
		return tag[1] - '0';
	}
	auto role = GetAttributeValue(node, "role");
	if (role.has_value() && toLower(*role) == "heading")
	{
		auto levelAttr = GetAttributeValue(node, "aria-level");
		if (levelAttr.has_value() && !levelAttr->empty())
		{
			try
			{
				int lvl = std::stoi(*levelAttr);
				return lvl > 0 ? lvl : 0;
			}
			catch (...)
			{
				return 0;
			}
		}
		return 2;
	}
	return 0;
}

bool TagSelector::matches(xmlNodePtr node) const
{
	return matches(node, nullptr);
}

bool TagSelector::matches(xmlNodePtr node, xmlNodePtr scope) const
{
	if (node == nullptr)
	{
		return false;
	}
	switch (operator_)
	{
	case Operator::Empty:
		return NodeIsEmpty(node);
	case Operator::OnlyChild:
		return NodeIsOnlyChild(node, oftype_);
	case Operator::NthChild:
	{
		int node_count = 0;
		int node_pos = -1;

		if (filterSelector_)
		{
			if (node->type != XML_ELEMENT_NODE || node->parent == nullptr || !filterSelector_->matches(node, scope))
			{
				return false;
			}
			for (xmlNodePtr child = node->parent->children; child != nullptr; child = child->next)
			{
				if (child->type != XML_ELEMENT_NODE || !filterSelector_->matches(child, scope))
				{
					continue;
				}
				node_count++;
				if (child == node)
				{
					node_pos = node_count;
					if (!last_)
					{
						break;
					}
				}
			}
		}
		else
		{
			auto counts = NodeSiblingsCount(node, oftype_, last_);
			node_count = counts.first;
			node_pos = counts.second;
		}

		if (node_pos == -1)
		{
			return false;
		}

		if (last_)
		{
			node_pos = node_count - node_pos + 1;
		}

		int64_t diff = static_cast<int64_t>(node_pos) - static_cast<int64_t>(b_);
		if (a_ == 0)
		{
			return diff == 0;
		}

		if (static_cast<int64_t>(a_) == diff)
		{
			return true;
		}

		return ((diff % a_) == 0) && ((diff / a_) >= 0);
	}
	case Operator::Tag:
	{
		if (node->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		if (nsMode_ == NsMode::None && node->ns != nullptr)
		{
			return false;
		}
		if (nsMode_ == NsMode::Prefix)
		{
			if (node->ns == nullptr || node->ns->prefix == nullptr ||
				std::string_view(reinterpret_cast<const char *>(node->ns->prefix)) != nsPrefix_)
			{
				return false;
			}
		}
		if (refvalue_ == "*")
		{
			return true;
		}
		return IsEqualElement(node, refvalue_);
	}
	case Operator::Root:
		return node->doc != nullptr && xmlDocGetRootElement(node->doc) == node;
	case Operator::Scope:
		if (node->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		if (scope != nullptr)
		{
			return node == scope;
		}
		return node->doc != nullptr && xmlDocGetRootElement(node->doc) == node;
	case Operator::Link:
	{
		if (node->type != XML_ELEMENT_NODE || node->name == nullptr)
		{
			return false;
		}
		const std::string tname = getLowerElementName(node);
		return (xmlHasProp(node, (const xmlChar *)"href") != nullptr) && (tname == "a" || tname == "area" || tname == "link");
	}
	case Operator::Lang:
		return langMatches(node, refvalue_, langRanges_);
	case Operator::Dir:
		return dirMatches(node, refvalue_);
	case Operator::Enabled:
		return enabledMatch(node);
	case Operator::Disabled:
		return disabledMatch(node);
	case Operator::Checked:
		return checkedMatch(node);
	case Operator::Required:
		return isRequiredControl(node) && xmlHasProp(node, BAD_CAST "required") != nullptr;
	case Operator::Optional:
		return isRequiredControl(node) && xmlHasProp(node, BAD_CAST "required") == nullptr;
	case Operator::ReadWrite:
		return isReadWrite(node);
	case Operator::ReadOnly:
		return node->type == XML_ELEMENT_NODE && !isReadWrite(node);
	case Operator::PlaceholderShown:
		return isPlaceholderShown(node);
	case Operator::Default:
		return isDefaultMatch(node);
	case Operator::Indeterminate:
		return isIndeterminateMatch(node);
	case Operator::Blank:
		return isBlankMatch(node);
	case Operator::Open:
	{
		if (node->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		std::string tag = getLowerElementName(node);
		return (tag == "details" || tag == "dialog") && xmlHasProp(node, BAD_CAST "open") != nullptr;
	}
	case Operator::Closed:
	{
		if (node->type != XML_ELEMENT_NODE)
		{
			return false;
		}
		std::string tag = getLowerElementName(node);
		return (tag == "details" || tag == "dialog") && xmlHasProp(node, BAD_CAST "open") == nullptr;
	}
	case Operator::Heading:
	{
		int lvl = getHeadingLevel(node);
		if (lvl <= 0)
		{
			return false;
		}
		if (headingLevels_.empty())
		{
			return true;
		}
		for (int target : headingLevels_)
		{
			if (lvl == target)
			{
				return true;
			}
		}
		return false;
	}
	default:
		return false;
	}
}

std::string TagSelector::toString() const
{
	std::stringstream ss;

	switch (operator_)
	{
	case Operator::Empty:
		ss << ":empty()";
		break;
	case Operator::OnlyChild:
		ss << ":only-" << (oftype_ ? "of-type()" : "child()");
		break;
	case Operator::NthChild:
		if (a_ == 0 && b_ == 1 && !filterSelector_)
		{
			ss << (last_ ? ":last-" : ":first-") << (oftype_ ? "of-type" : "child") << "()";
		}
		else
		{
			ss << ":nth-" << (last_ ? "last-" : "") << (oftype_ ? "of-type" : "child") << "(";
			if (a_ == 2 && b_ == 0)
			{
				ss << "even";
			}
			else if (a_ == 2 && b_ == 1)
			{
				ss << "odd";
			}
			else
			{
				ss << a_ << "n";
				if (b_ != 0)
				{
					ss << (b_ > 0 ? "+" : "") << b_;
				}
			}
			if (filterSelector_)
			{
				ss << " of " << filterSelector_->toString();
			}
			ss << ")";
		}
		break;
	case Operator::Tag:
		if (nsMode_ == NsMode::None)
		{
			ss << "|";
		}
		else if (nsMode_ == NsMode::Prefix)
		{
			ss << nsPrefix_ << "|";
		}
		ss << refvalue_;
		break;
	case Operator::Lang:
		ss << ":lang(";
		if (!langRanges_.empty())
		{
			for (std::size_t i = 0; i < langRanges_.size(); ++i)
			{
				if (i > 0)
				{
					ss << ", ";
				}
				ss << langRanges_[i];
			}
		}
		else
		{
			ss << refvalue_;
		}
		ss << ")";
		break;
	case Operator::Dir:
		ss << ":dir(" << refvalue_ << ")";
		break;
	case Operator::Root:
		ss << ":root()";
		break;
	case Operator::Scope:
		ss << ":scope";
		break;
	case Operator::Link:
		ss << ":link()";
		break;
	case Operator::Enabled:
		ss << ":enabled()";
		break;
	case Operator::Disabled:
		ss << ":disabled()";
		break;
	case Operator::Checked:
		ss << ":checked()";
		break;
	case Operator::Required:
		ss << ":required";
		break;
	case Operator::Optional:
		ss << ":optional";
		break;
	case Operator::ReadOnly:
		ss << ":read-only";
		break;
	case Operator::ReadWrite:
		ss << ":read-write";
		break;
	case Operator::PlaceholderShown:
		ss << ":placeholder-shown";
		break;
	case Operator::Default:
		ss << ":default";
		break;
	case Operator::Indeterminate:
		ss << ":indeterminate";
		break;
	case Operator::Blank:
		ss << ":blank";
		break;
	case Operator::Open:
		ss << ":open";
		break;
	case Operator::Closed:
		ss << ":closed";
		break;
	case Operator::Heading:
		ss << ":heading";
		if (!headingLevels_.empty())
		{
			ss << "(";
			for (std::size_t i = 0; i < headingLevels_.size(); ++i)
			{
				if (i > 0)
				{
					ss << ", ";
				}
				ss << headingLevels_[i];
			}
			ss << ")";
		}
		break;
	default:
		break;
	}
	return ss.str();
}
