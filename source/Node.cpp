#include "Node.h"
#include "QueryResult.h"
#include "css/Parser.h"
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

std::optional<Node> Node::ParentElement() const
{
	if (node_ == nullptr || node_->parent == nullptr || node_->parent->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}

	return Node(node_->parent);
}

std::optional<Node> Node::Root() const
{
	if (node_ == nullptr || node_->doc == nullptr)
	{
		return std::nullopt;
	}

	xmlNodePtr root = xmlDocGetRootElement(node_->doc);
	if (root == nullptr)
	{
		return std::nullopt;
	}

	return Node(root);
}

namespace
{
std::optional<Node> findElementNode(xmlNodePtr start, bool forward)
{
	for (xmlNodePtr cur = start; cur != nullptr; cur = forward ? cur->next : cur->prev)
	{
		if (cur->type == XML_ELEMENT_NODE)
		{
			return Node(cur);
		}
	}
	return std::nullopt;
}
} // namespace

std::optional<Node> Node::NextSibling() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return findElementNode(node_->next, true);
}


std::optional<Node> Node::PrevSibling() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return findElementNode(node_->prev, false);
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

std::optional<std::string> Node::Id() const
{
	return Attribute("id");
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

std::optional<std::string> Node::Content() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	std::string result;
	xmlChar *content = xmlNodeGetContent(node_);
	if (content != nullptr)
	{
		result.assign(reinterpret_cast<const char *>(content));
		xmlFree(content);
	}
	return result;
}

std::optional<std::string> Node::TagName() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE || node_->name == nullptr)
	{
		return std::nullopt;
	}

	return toLower(normalizeHtmlText(reinterpret_cast<const char *>(node_->name)));
}

std::optional<std::string> Node::LocalName() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE || node_->name == nullptr)
	{
		return std::nullopt;
	}

	return std::string(reinterpret_cast<const char *>(node_->name));
}

std::optional<std::string> Node::Prefix() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE ||
		node_->ns == nullptr || node_->ns->prefix == nullptr)
	{
		return std::nullopt;
	}

	return std::string(reinterpret_cast<const char *>(node_->ns->prefix));
}

std::optional<std::string> Node::NamespaceUri() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE ||
		node_->ns == nullptr || node_->ns->href == nullptr)
	{
		return std::nullopt;
	}

	return std::string(reinterpret_cast<const char *>(node_->ns->href));
}

namespace
{
std::string serializeNodes(xmlNodePtr first, bool singleOnly, bool isHtml)
{
	std::string out;
	xmlBufferPtr buf = xmlBufferCreate();
	if (buf == nullptr)
	{
		return out;
	}

	int options = XML_SAVE_NO_DECL;
	if (isHtml)
	{
		options |= XML_SAVE_AS_HTML;
	}

	xmlSaveCtxtPtr ctxt = xmlSaveToBuffer(buf, nullptr, options);
	if (ctxt != nullptr)
	{
		for (xmlNodePtr cur = first; cur != nullptr; cur = singleOnly ? nullptr : cur->next)
		{
			xmlSaveTree(ctxt, cur);
		}
		xmlSaveClose(ctxt);
		if (const xmlChar *content = xmlBufferContent(buf))
		{
			out.assign(reinterpret_cast<const char *>(content), static_cast<std::size_t>(xmlBufferLength(buf)));
		}
	}
	xmlBufferFree(buf);
	return out;
}
} // namespace

std::optional<std::string> Node::OuterHtml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return serializeNodes(node_, true, isHtmlDocument(node_->doc));
}

std::optional<std::string> Node::InnerHtml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return serializeNodes(node_->children, false, isHtmlDocument(node_->doc));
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

QueryResult Node::ChildNodes() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr)
	{
		return nodes;
	}

	for (xmlNodePtr child = node_->children; child != nullptr; child = child->next)
	{
		nodes.push_back(child);
	}

	return nodes;
}

QueryResult Node::Ancestors() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr)
	{
		return nodes;
	}

	for (xmlNodePtr cur = node_->parent; cur != nullptr; cur = cur->parent)
	{
		if (cur->type == XML_ELEMENT_NODE)
		{
			nodes.push_back(cur);
		}
	}

	return nodes;
}

QueryResult Node::Descendants() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr || node_->children == nullptr)
	{
		return nodes;
	}

	// Pre-order iterative traversal of descendants
	std::vector<xmlNodePtr> stack;
	for (xmlNodePtr child = node_->last; child != nullptr; child = child->prev)
	{
		stack.push_back(child);
	}

	while (!stack.empty())
	{
		xmlNodePtr cur = stack.back();
		stack.pop_back();
		if (cur->type == XML_ELEMENT_NODE)
		{
			nodes.push_back(cur);
		}
		for (xmlNodePtr child = cur->last; child != nullptr; child = child->prev)
		{
			stack.push_back(child);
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
	return findElementNode(node_->children, true);
}


std::optional<Node> Node::LastElementChild() const
{
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return std::nullopt;
	}
	return findElementNode(node_->last, false);
}

std::optional<Node> Node::FirstChild() const
{
	if (node_ == nullptr || node_->children == nullptr)
	{
		return std::nullopt;
	}

	return Node(node_->children);
}

std::optional<Node> Node::LastChild() const
{
	if (node_ == nullptr || node_->last == nullptr)
	{
		return std::nullopt;
	}

	return Node(node_->last);
}

std::optional<Node> Node::NextNode() const
{
	if (node_ == nullptr || node_->next == nullptr)
	{
		return std::nullopt;
	}

	return Node(node_->next);
}

std::optional<Node> Node::PrevNode() const
{
	if (node_ == nullptr || node_->prev == nullptr)
	{
		return std::nullopt;
	}

	return Node(node_->prev);
}

std::optional<xmlElementType> Node::NodeType() const noexcept
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	return node_->type;
}


bool Node::HasAttribute(std::string_view key) const
{
	return hasAttribute(node_, key);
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
	if (node_ == nullptr || node_->type != XML_ELEMENT_NODE)
	{
		return {};
	}

	std::optional<std::string> class_attr = Attribute("class");
	if (!class_attr)
	{
		return {};
	}

	return splitAsciiWhitespace(*class_attr);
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
	if (!expr)
	{
		throw lxml2::XPathException("XPath expression is null", "XPTY0004");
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

