#include "Node.h"
#include "QueryResult.h"
#include "Parser.h"
#include "Exceptions.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#endif
#include <libxml/xmlsave.h>

std::optional<Node> Node::Parent() const
{
	if (node_ == nullptr || node_->parent == nullptr)
	{
		return std::nullopt;
	}

	return Node(node_->parent);
}

std::optional<Node> Node::NextSibling() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	xmlNodePtr sibling = node_->next;

	while (sibling != nullptr)
	{
		if (sibling->type == XML_ELEMENT_NODE)
		{
			return Node(sibling);
		}
		sibling = sibling->next;
	}

	return std::nullopt;
}


std::optional<Node> Node::PrevSibling() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	xmlNodePtr sibling = node_->prev;

	while (sibling != nullptr)
	{
		if (sibling->type == XML_ELEMENT_NODE)
		{
			return Node(sibling);
		}
		sibling = sibling->prev;
	}

	return std::nullopt;
}


std::optional<Node> Node::ChildAt(std::size_t i) const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}

	std::size_t count = 0;
	for (xmlNodePtr child = node_->children; child != nullptr; child = child->next)
	{
		if (child->type != XML_ELEMENT_NODE)
		{
			continue;
		}
		if (count == i)
		{
			return Node(child);
		}
		count++;
	}

	return std::nullopt;
}


unsigned long Node::ChildNum() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return 0;
	}

	return xmlChildElementCount(node_);
}

std::optional<std::string> Node::Attribute(std::string_view key) const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}

	return GetAttributeValue(node_, key);
}

std::optional<std::string> Node::Text() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return NodeText(node_);
}

std::optional<std::string> Node::OwnText() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return NodeOwnText(node_);
}

std::optional<std::string> Node::TextNormalized() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return normalizeHtmlText(NodeText(node_));
}

std::optional<std::string> Node::OwnTextNormalized() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return normalizeHtmlText(NodeOwnText(node_));
}

std::optional<std::string> Node::TagName() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE || node_->name == nullptr)
	{
		return std::nullopt;
	}

	return toLower(normalizeHtmlText(reinterpret_cast<const char *>(node_->name)));
}

Node::AttributeList Node::Attributes() const
{
	AttributeList attributes;

	if (node_ == nullptr)
	{
		return attributes;
	}

	xmlAttr *attr = node_->properties;

	while (attr && attr->name && attr->children)
	{
		std::string_view attr_name(reinterpret_cast<const char *>(attr->name));
		attributes[toLower(attr_name)] = GetPropNodeValue(node_->doc, attr->children);
		attr = attr->next;
	}
	return attributes;
}

QueryResult Node::NextSiblings() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr)
	{
		return nodes;
	}

	xmlNodePtr sibling = node_->next;

	while (sibling != nullptr)
	{
		if (sibling->type == XML_ELEMENT_NODE)
		{
			nodes.push_back(sibling);
		}
		sibling = sibling->next;
	}

	return nodes;
}

QueryResult Node::Siblings() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr || node_->parent == nullptr)
	{
		return nodes;
	}

	for (xmlNodePtr siblings = node_->parent->children; siblings != nullptr; siblings = siblings->next)
	{
		if (siblings->type == XML_ELEMENT_NODE && siblings != node_)
		{
			nodes.push_back(siblings);
		}
	}
	return nodes;
}

QueryResult Node::Find(std::string_view selector) const
{
	return QueryResult::Find(node_, selector);
}

QueryResult Node::Find(const SelectorPtr &selector) const
{
	return QueryResult::Find(node_, selector);
}

QueryResult Node::PrevSiblings() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr)
	{
		return nodes;
	}

	xmlNodePtr sibling = node_->prev;
	while (sibling != nullptr)
	{
		if (sibling->type == XML_ELEMENT_NODE)
		{
			nodes.push_back(sibling);
		}
		sibling = sibling->prev;
	}

	return nodes;
}

QueryResult Node::Children() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return nodes;
	}

	for (xmlNodePtr child = node_->children; child != nullptr; child = child->next)
	{
		if (child->type == XML_ELEMENT_NODE)
		{
			nodes.push_back(child);
		}
	}

	return nodes;
}

std::optional<Node> Node::FirstElementChild() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}

	for (xmlNodePtr child = node_->children; child != nullptr; child = child->next)
	{
		if (child->type == XML_ELEMENT_NODE)
		{
			return Node(child);
		}
	}

	return std::nullopt;
}


std::optional<Node> Node::LastElementChild() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}

	xmlNodePtr last_element_child = nullptr;

	for (xmlNodePtr child = node_->children; child != nullptr; child = child->next)
	{
		if (child->type == XML_ELEMENT_NODE)
		{
			last_element_child = child;
		}
	}

	if (last_element_child != nullptr)
	{
		return Node(last_element_child);
	}

	return std::nullopt;
}


bool Node::HasAttribute(std::string_view key) const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return false;
	}

	std::string key_str(key);
	return xmlHasProp(node_, reinterpret_cast<const xmlChar *>(key_str.c_str())) != nullptr;
}

bool Node::HasClass(std::string_view className) const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE || className.empty())
	{
		return false;
	}

	std::optional<std::string> class_attr = Attribute("class");
	if (!class_attr)
	{
		return false;
	}

	return Includes(*class_attr, className);
}

std::vector<std::string> Node::Classes() const
{
	std::vector<std::string> class_list;

	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return class_list;
	}

	std::optional<std::string> class_attr = Attribute("class");
	if (!class_attr)
	{
		return class_list;
	}

	std::string_view text(*class_attr);
	std::size_t start = 0;
	std::size_t end = 0;

	while (end < text.length())
	{
		while (start < text.length() && isAsciiSpace(text[start]))
		{
			start++;
		}

		end = start;

		while (end < text.length() && !isAsciiSpace(text[end]))
		{
			end++;
		}

		if (end > start)
		{
			class_list.emplace_back(text.substr(start, end - start));
		}
		start = end;
	}

	return class_list;
}

std::optional<Node> Node::Closest(std::string_view selector) const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	SelectorPtr sel = SelectorParser::Create(selector);
	return Closest(sel);
}

std::optional<Node> Node::Closest(const SelectorPtr &selector) const
{
	if (node_ == nullptr || !selector)
	{
		return std::nullopt;
	}

	xmlNodePtr current = node_;
	while (current != nullptr)
	{
		if (current->type == XML_ELEMENT_NODE && selector->matches(current))
		{
			return Node(current);
		}
		current = current->parent;
	}

	return std::nullopt;
}

#ifdef LXQ_HAS_XPATH3
lxml2::xpath::XdmValue Node::EvaluateXPath(std::string_view expr) const
{
	return EvaluateXPath(lxml2::xpath::XPathParser::Create(expr));
}

lxml2::xpath::XdmValue Node::EvaluateXPath(const lxml2::xpath::XPathExprPtr &expr) const
{
	if (node_ == nullptr)
	{
		throw lxml2::DocumentException("Node is null");
	}
	lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNode(node_));
	return expr->evaluate(ctx);
}

lxml2::xpath::XdmValue Node::EvaluateXPath(std::string_view expr, const lxml2::xpath::XPathContext &ctx) const
{
	if (node_ == nullptr)
	{
		throw lxml2::DocumentException("Node is null");
	}
	auto parsed = lxml2::xpath::XPathParser::Create(expr);
	lxml2::xpath::XPathContext copy = ctx;
	return parsed->evaluate(copy);
}

QueryResult Node::FindXPath(std::string_view expr) const
{
	return EvaluateXPath(expr).toQueryResult();
}

QueryResult Node::FindXPath(const lxml2::xpath::XPathExprPtr &expr) const
{
	return EvaluateXPath(expr).toQueryResult();
}
#endif

