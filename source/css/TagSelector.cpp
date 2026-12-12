#include "css/TagSelector.h"
#include "Node.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <utility>

namespace
{
constexpr std::array<std::pair<std::string_view, bool>, 8> kToggleableTags = {{
    {"optgroup", true},
    {"menuitem", true},
    {"fieldset", true},
    {"button", false},
    {"input", false},
    {"select", false},
    {"textarea", false},
    {"option", false},
}};

[[nodiscard]] std::optional<bool> lookupToggleableTag(std::string_view tag) noexcept
{
	for (const auto &entry : kToggleableTags)
	{
		if (entry.first == tag)
		{
			return entry.second;
		}
	}
	return std::nullopt;
}
} // namespace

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

static inline std::optional<std::string> getNodeLang(lxq::NativeNodePtr node)
{
	for (lxq::NativeNodePtr cur = node; cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
		{
			continue;
		}
		lxq::NativeDocPtr doc = lxq::dom::ownerDoc(cur);
		for (lxq::NativeAttrPtr attr = lxq::dom::firstAttr(cur); attr != nullptr; attr = lxq::dom::nextAttr(attr))
		{
			const std::string_view rawName = lxq::dom::attrLocalName(attr);
			if (rawName.empty())
			{
				continue;
			}
			std::string name = toLower(rawName);
			const std::string_view pfx = lxq::dom::attrPrefix(attr);
			const std::string_view uri = lxq::dom::attrNamespaceUri(attr);
			if (name == "lang" && ((pfx.empty() && uri.empty()) || toLower(pfx) == "xml"))
			{
				return lxq::dom::attrValue(attr, doc);
			}
		}
	}
	return std::nullopt;
}

static inline bool langMatches(lxq::NativeNodePtr node, std::string_view singleRange,
                               const std::vector<std::string> &ranges)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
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

static inline bool dirMatches(lxq::NativeNodePtr node, std::string_view expectedDir)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	for (lxq::NativeNodePtr cur = node; cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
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

static inline bool hasLegendInPreviousSiblings(lxq::NativeNodePtr node)
{
	for (lxq::NativeNodePtr cur = lxq::dom::prevSibling(node); cur != nullptr; cur = lxq::dom::prevSibling(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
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

static inline bool hasDisabledState(lxq::NativeNodePtr node) noexcept
{
	return lxq::dom::liveDisabled(node).value_or(hasAttribute(node, "disabled"));
}

static inline bool hasReadOnlyState(lxq::NativeNodePtr node) noexcept
{
	return lxq::dom::liveReadOnly(node).value_or(hasAttribute(node, "readonly"));
}

static inline bool hasOpenState(lxq::NativeNodePtr node) noexcept
{
	return lxq::dom::liveOpen(node).value_or(hasAttribute(node, "open"));
}

static inline std::string_view dynamicPseudoName(TagSelector::Operator op) noexcept
{
	switch (op)
	{
		case TagSelector::Operator::Focus:
			return "focus";
		case TagSelector::Operator::Hover:
			return "hover";
		case TagSelector::Operator::Active:
			return "active";
		case TagSelector::Operator::FocusWithin:
			return "focus-within";
		case TagSelector::Operator::FocusVisible:
			return "focus-visible";
		case TagSelector::Operator::Valid:
			return "valid";
		case TagSelector::Operator::Invalid:
			return "invalid";
		case TagSelector::Operator::Target:
			return "target";
		default:
			return {};
	}
}

static inline bool inDisabledFieldset(lxq::NativeNodePtr node)
{
	for (lxq::NativeNodePtr cur = node; cur != nullptr && lxq::dom::parent(cur) != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
		{
			continue;
		}
		lxq::NativeNodePtr p = lxq::dom::parent(cur);
		if (IsEqualElement(p, "fieldset") && hasDisabledState(p))
		{
			if (!IsEqualElement(cur, "legend") || hasLegendInPreviousSiblings(cur))
			{
				return true;
			}
		}
	}
	return false;
}

static inline lxq::NativeNodePtr findAncestorTag(lxq::NativeNodePtr node, std::string_view tagName)
{
	for (lxq::NativeNodePtr cur = lxq::dom::parent(node); cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element && IsEqualElement(cur, tagName))
		{
			return cur;
		}
	}
	return nullptr;
}

static inline bool isOptionInDatalistOnly(lxq::NativeNodePtr node)
{
	for (lxq::NativeNodePtr cur = lxq::dom::parent(node); cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
		{
			continue;
		}
		if (IsEqualElement(cur, "select"))
		{
			return false;
		}
		if (IsEqualElement(cur, "datalist"))
		{
			return true;
		}
	}
	return false;
}

static inline bool disabledMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	const std::string tag = getLowerElementName(node);
	std::optional<bool> isContainer = lookupToggleableTag(tag);
	if (!isContainer.has_value())
	{
		return false;
	}

	if (tag == "option")
	{
		if (isOptionInDatalistOnly(node))
		{
			return false;
		}
		if (hasDisabledState(node))
		{
			return true;
		}
		if (lxq::NativeNodePtr optgroup = findAncestorTag(node, "optgroup");
		    optgroup != nullptr && hasDisabledState(optgroup))
		{
			return true;
		}
		if (lxq::NativeNodePtr sel = findAncestorTag(node, "select"); sel != nullptr && disabledMatch(sel))
		{
			return true;
		}
		return false;
	}

	if (tag == "optgroup")
	{
		if (hasDisabledState(node))
		{
			return true;
		}
		if (lxq::NativeNodePtr sel = findAncestorTag(node, "select"); sel != nullptr && disabledMatch(sel))
		{
			return true;
		}
		return false;
	}

	if (hasDisabledState(node))
	{
		return true;
	}
	if (*isContainer)
	{
		return false;
	}

	return inDisabledFieldset(node);
}

static inline bool enabledMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	const std::string tag = getLowerElementName(node);
	std::optional<bool> isContainer = lookupToggleableTag(tag);
	if (!isContainer.has_value())
	{
		return false;
	}
	if (tag == "option" && isOptionInDatalistOnly(node))
	{
		return false;
	}

	return !disabledMatch(node);
}

static inline lxq::NativeNodePtr findFormOwner(lxq::NativeNodePtr node);

static inline bool hasLaterCheckedRadioInGroup(lxq::NativeNodePtr node, std::string_view name)
{
	lxq::NativeNodePtr root = lxq::dom::docRoot(lxq::dom::ownerDoc(node));
	if (root == nullptr)
	{
		return false;
	}
	lxq::NativeNodePtr owner = findFormOwner(node);
	bool seenSelf = false;
	std::vector<lxq::NativeNodePtr> stack;
	stack.push_back(root);
	while (!stack.empty())
	{
		lxq::NativeNodePtr cur = stack.back();
		stack.pop_back();
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
		{
			if (cur == node)
			{
				seenSelf = true;
			}
			else if (seenSelf && IsEqualElement(cur, "input") &&
			         toLower(GetAttributeValue(cur, "type").value_or("")) == "radio" &&
			         GetAttributeValue(cur, "name") == name && hasAttribute(cur, "checked") &&
			         findFormOwner(cur) == owner)
			{
				return true;
			}
			for (lxq::NativeNodePtr c = lxq::dom::lastChild(cur); c != nullptr; c = lxq::dom::prevSibling(c))
			{
				if (lxq::dom::nodeType(c) == lxq::NodeType::Element)
				{
					stack.push_back(c);
				}
			}
		}
	}
	return false;
}

static inline bool checkedMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	if (IsEqualElement(node, "input") || IsEqualElement(node, "menuitem"))
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or(""));
		if (type == "radio")
		{
			if (auto live = lxq::dom::liveChecked(node); live.has_value())
			{
				return *live;
			}
			if (!hasAttribute(node, "checked"))
			{
				return false;
			}
			auto name = GetAttributeValue(node, "name");
			if (name.has_value() && !name->empty() && hasLaterCheckedRadioInGroup(node, *name))
			{
				return false;
			}
			return true;
		}
		if (type == "checkbox")
		{
			return lxq::dom::liveChecked(node).value_or(hasAttribute(node, "checked"));
		}
	}
	else if (IsEqualElement(node, "option"))
	{
		return lxq::dom::liveSelected(node).value_or(hasAttribute(node, "selected"));
	}
	return false;
}

static inline bool isRequiredControl(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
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

static inline bool isReadWrite(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}

	std::string tag = getLowerElementName(node);
	if (tag == "textarea")
	{
		return !disabledMatch(node) && !hasReadOnlyState(node);
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or("text"));
		if (type == "hidden" || type == "range" || type == "color" || type == "checkbox" || type == "radio" ||
		    type == "file" || type == "submit" || type == "reset" || type == "button" || type == "image")
		{
			return false;
		}
		return !disabledMatch(node) && !hasReadOnlyState(node);
	}

	for (lxq::NativeNodePtr cur = node; cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) != lxq::NodeType::Element)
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

static inline bool isPlaceholderShown(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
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
	if (auto liveVal = lxq::dom::liveHasValue(node); liveVal.has_value())
	{
		return !(*liveVal);
	}
	if (tag == "input")
	{
		auto val = GetAttributeValue(node, "value");
		return !val.has_value() || val->empty();
	}
	return NodeText(node).empty();
}

static inline lxq::NativeNodePtr findAncestorForm(lxq::NativeNodePtr node)
{
	for (lxq::NativeNodePtr cur = lxq::dom::parent(node); cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element && IsEqualElement(cur, "form"))
		{
			return cur;
		}
	}
	return nullptr;
}

static inline lxq::NativeNodePtr findFormById(lxq::NativeDocPtr doc, std::string_view id)
{
	lxq::NativeNodePtr root = lxq::dom::docRoot(doc);
	if (root == nullptr || id.empty())
	{
		return nullptr;
	}
	std::vector<lxq::NativeNodePtr> stack;
	stack.push_back(root);
	while (!stack.empty())
	{
		lxq::NativeNodePtr cur = stack.back();
		stack.pop_back();
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
		{
			if (IsEqualElement(cur, "form") && GetAttributeValue(cur, "id") == id)
			{
				return cur;
			}
			for (lxq::NativeNodePtr c = lxq::dom::lastChild(cur); c != nullptr; c = lxq::dom::prevSibling(c))
			{
				if (lxq::dom::nodeType(c) == lxq::NodeType::Element)
				{
					stack.push_back(c);
				}
			}
		}
	}
	return nullptr;
}

static inline lxq::NativeNodePtr findFormOwner(lxq::NativeNodePtr node)
{
	if (auto formAttr = GetAttributeValue(node, "form"); formAttr.has_value())
	{
		return findFormById(lxq::dom::ownerDoc(node), *formAttr);
	}
	return findAncestorForm(node);
}
static inline lxq::NativeNodePtr findSearchRoot(lxq::NativeNodePtr node)
{
	if (lxq::NativeNodePtr form = findAncestorForm(node))
	{
		return form;
	}
	return lxq::dom::docRoot(lxq::dom::ownerDoc(node));
}

static inline bool isSubmitButton(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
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

static inline lxq::NativeNodePtr findFirstSubmitButton(lxq::NativeNodePtr root, lxq::NativeNodePtr targetForm)
{
	if (root == nullptr)
	{
		return nullptr;
	}
	std::vector<lxq::NativeNodePtr> stack;
	stack.push_back(root);
	while (!stack.empty())
	{
		lxq::NativeNodePtr cur = stack.back();
		stack.pop_back();
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
		{
			if (isSubmitButton(cur) && findAncestorForm(cur) == targetForm)
			{
				return cur;
			}
			for (lxq::NativeNodePtr c = lxq::dom::lastChild(cur); c != nullptr; c = lxq::dom::prevSibling(c))
			{
				if (lxq::dom::nodeType(c) == lxq::NodeType::Element)
				{
					stack.push_back(c);
				}
			}
		}
	}
	return nullptr;
}

static inline bool isDefaultMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	if (checkedMatch(node))
	{
		return true;
	}
	if (isSubmitButton(node))
	{
		lxq::NativeNodePtr form = findAncestorForm(node);
		lxq::NativeNodePtr root = findSearchRoot(node);
		return findFirstSubmitButton(root, form) == node;
	}
	return false;
}

static inline bool isIndeterminateMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "progress")
	{
		return !hasAttribute(node, "value");
	}
	if (tag == "input")
	{
		std::string type = toLower(GetAttributeValue(node, "type").value_or(""));
		if (type == "checkbox")
		{
			return lxq::dom::liveIndeterminate(node).value_or(hasAttribute(node, "indeterminate"));
		}
		if (type == "radio")
		{
			if (checkedMatch(node))
			{
				return false;
			}
			auto name = GetAttributeValue(node, "name");
			if (!name.has_value() || name->empty())
			{
				return true;
			}
			lxq::NativeNodePtr form = findFormOwner(node);
			lxq::NativeNodePtr root = lxq::dom::docRoot(lxq::dom::ownerDoc(node));
			if (root == nullptr)
			{
				return true;
			}
			std::vector<lxq::NativeNodePtr> stack;
			stack.push_back(root);
			while (!stack.empty())
			{
				lxq::NativeNodePtr cur = stack.back();
				stack.pop_back();
				if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
				{
					if (IsEqualElement(cur, "input") &&
					    toLower(GetAttributeValue(cur, "type").value_or("")) == "radio" &&
					    GetAttributeValue(cur, "name") == name && findFormOwner(cur) == form && checkedMatch(cur))
					{
						return false;
					}
					for (lxq::NativeNodePtr c = lxq::dom::firstChild(cur); c != nullptr; c = lxq::dom::nextSibling(c))
					{
						if (lxq::dom::nodeType(c) == lxq::NodeType::Element)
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

static inline bool isBlankMatch(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
	{
		return false;
	}
	std::string tag = getLowerElementName(node);
	if (tag == "input")
	{
		if (auto liveVal = lxq::dom::liveHasValue(node); liveVal.has_value())
		{
			return !(*liveVal);
		}
		auto val = GetAttributeValue(node, "value");
		return !val.has_value() || val->empty();
	}
	if (tag == "textarea")
	{
		if (auto liveVal = lxq::dom::liveHasValue(node); liveVal.has_value())
		{
			return !(*liveVal);
		}
		return NodeText(node).empty();
	}
	return NodeIsEmpty(node);
}

static inline int getHeadingLevel(lxq::NativeNodePtr node)
{
	if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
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

bool TagSelector::matches(lxq::NativeNodePtr node) const
{
	return matches(node, nullptr);
}

bool TagSelector::matches(lxq::NativeNodePtr node, lxq::NativeNodePtr scope) const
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
				lxq::NativeNodePtr p = lxq::dom::parent(node);
				if (lxq::dom::nodeType(node) != lxq::NodeType::Element || p == nullptr ||
				    !filterSelector_->matches(node, scope))
				{
					return false;
				}
				for (lxq::NativeNodePtr child = lxq::dom::firstChild(p); child != nullptr;
				     child = lxq::dom::nextSibling(child))
				{
					if (lxq::dom::nodeType(child) != lxq::NodeType::Element || !filterSelector_->matches(child, scope))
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
			if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
			{
				return false;
			}
			if (nsMode_ == NsMode::None)
			{
				const std::string_view uri = lxq::dom::namespaceUri(node);
				if (!lxq::dom::prefix(node).empty() || (!uri.empty() && uri != "http://www.w3.org/1999/xhtml"))
				{
					return false;
				}
			}
			if (nsMode_ == NsMode::Prefix)
			{
				if (lxq::dom::prefix(node) != nsPrefix_)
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
			return lxq::dom::docRoot(lxq::dom::ownerDoc(node)) == node;
		case Operator::Scope:
			if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
			{
				return false;
			}
			if (scope != nullptr)
			{
				return node == scope;
			}
			return lxq::dom::docRoot(lxq::dom::ownerDoc(node)) == node;
		case Operator::Link:
		{
			if (lxq::dom::nodeType(node) != lxq::NodeType::Element || lxq::dom::localName(node).empty())
			{
				return false;
			}
			if (lxq::NativeDocPtr doc = lxq::dom::ownerDoc(node);
			    doc && !lxq::dom::isHtmlDoc(doc) && lxq::dom::namespaceUri(node) != "http://www.w3.org/1999/xhtml")
			{
				return false;
			}
			const std::string tname = getLowerElementName(node);
			return hasAttribute(node, "href") && (tname == "a" || tname == "area" || tname == "link");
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
			return isRequiredControl(node) && hasAttribute(node, "required");
		case Operator::Optional:
			return isRequiredControl(node) && !hasAttribute(node, "required");
		case Operator::ReadWrite:
			return isReadWrite(node);
		case Operator::ReadOnly:
			return lxq::dom::nodeType(node) == lxq::NodeType::Element && !isReadWrite(node);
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
			if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
			{
				return false;
			}
			std::string tag = getLowerElementName(node);
			return (tag == "details" || tag == "dialog") && hasOpenState(node);
		}
		case Operator::Closed:
		{
			if (lxq::dom::nodeType(node) != lxq::NodeType::Element)
			{
				return false;
			}
			std::string tag = getLowerElementName(node);
			return (tag == "details" || tag == "dialog") && !hasOpenState(node);
		}
		case Operator::Focus:
		case Operator::Hover:
		case Operator::Active:
		case Operator::FocusWithin:
		case Operator::FocusVisible:
		case Operator::Valid:
		case Operator::Invalid:
		case Operator::Target:
			return lxq::dom::nodeType(node) == lxq::NodeType::Element &&
			       lxq::dom::matchesDynamicPseudo(node, dynamicPseudoName(operator_));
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
		case Operator::Focus:
		case Operator::Hover:
		case Operator::Active:
		case Operator::FocusWithin:
		case Operator::FocusVisible:
		case Operator::Valid:
		case Operator::Invalid:
		case Operator::Target:
			ss << ':' << dynamicPseudoName(operator_);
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
