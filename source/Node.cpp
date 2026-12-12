#include "Node.h"
#include "QueryResult.h"
#include "css/Parser.h"
#include "Exceptions.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#endif

Node::~Node() = default;

std::optional<Node> Node::Parent() const
{
	lxq::NativeNodePtr p = lxq::dom::parent(node_);
	if (p == nullptr)
	{
		return std::nullopt;
	}

	return Node(p);
}

std::optional<Node> Node::ParentElement() const
{
	lxq::NativeNodePtr p = lxq::dom::parent(node_);
	if (p == nullptr || lxq::dom::nodeType(p) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}

	return Node(p);
}

std::optional<Node> Node::Root() const
{
	lxq::NativeDocPtr doc = lxq::dom::ownerDoc(node_);
	if (doc == nullptr)
	{
		return std::nullopt;
	}

	lxq::NativeNodePtr root = lxq::dom::docRoot(doc);
	if (root == nullptr)
	{
		return std::nullopt;
	}

	return Node(root);
}

namespace
{
std::optional<Node> findElementNode(lxq::NativeNodePtr start, bool forward)
{
	for (lxq::NativeNodePtr cur = start; cur != nullptr; cur = forward ? lxq::dom::nextSibling(cur) : lxq::dom::prevSibling(cur))
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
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
	return findElementNode(lxq::dom::nextSibling(node_), true);
}

std::optional<Node> Node::PrevSibling() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return findElementNode(lxq::dom::prevSibling(node_), false);
}

std::optional<Node> Node::ChildAt(std::size_t i) const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}

	std::size_t count = 0;
	for (lxq::NativeNodePtr child = lxq::dom::firstChild(node_); child != nullptr; child = lxq::dom::nextSibling(child))
	{
		if (lxq::dom::nodeType(child) != lxq::NodeType::Element)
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
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return 0;
	}

	unsigned long count = 0;
	for (lxq::NativeNodePtr child = lxq::dom::firstChild(node_); child != nullptr; child = lxq::dom::nextSibling(child))
	{
		if (lxq::dom::nodeType(child) == lxq::NodeType::Element)
		{
			++count;
		}
	}
	return count;
}

std::optional<std::size_t> Node::ElementIndex() const noexcept
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	std::size_t idx = 0;
	for (lxq::NativeNodePtr prev = lxq::dom::prevSibling(node_); prev != nullptr; prev = lxq::dom::prevSibling(prev))
	{
		if (lxq::dom::nodeType(prev) == lxq::NodeType::Element)
		{
			++idx;
		}
	}
	return idx;
}

std::size_t Node::Depth() const noexcept
{
	if (node_ == nullptr)
	{
		return 0;
	}
	const lxq::NodeType selfType = lxq::dom::nodeType(node_);
	if (selfType == lxq::NodeType::Document || selfType == lxq::NodeType::HtmlDocument)
	{
		return 0;
	}
	std::size_t depth = 0;
	for (lxq::NativeNodePtr cur = lxq::dom::parent(node_); cur != nullptr; cur = lxq::dom::parent(cur))
	{
		const lxq::NodeType t = lxq::dom::nodeType(cur);
		if (t == lxq::NodeType::Document || t == lxq::NodeType::HtmlDocument)
		{
			break;
		}
		++depth;
	}
	return depth;
}

std::optional<std::string> Node::Attribute(std::string_view key) const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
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

	return lxq::dom::nodeContent(node_);
}

std::optional<std::string> Node::TagName() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	const std::string_view name = lxq::dom::localName(node_);
	if (name.empty())
	{
		return std::nullopt;
	}

	return toLower(normalizeHtmlText(name));
}

std::optional<std::string> Node::LocalName() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	const std::string_view name = lxq::dom::localName(node_);
	if (name.empty())
	{
		return std::nullopt;
	}

	return std::string(name);
}

std::optional<std::string> Node::Prefix() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	const std::string_view pfx = lxq::dom::prefix(node_);
	if (pfx.empty())
	{
		return std::nullopt;
	}

	return std::string(pfx);
}

std::optional<std::string> Node::NamespaceUri() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	const std::string_view uri = lxq::dom::namespaceUri(node_);
	if (uri.empty())
	{
		return std::nullopt;
	}

	return std::string(uri);
}

std::optional<std::string> Node::OuterHtml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return lxq::dom::outerHtml(node_);
}

std::optional<std::string> Node::InnerHtml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return lxq::dom::innerHtml(node_);
}

std::optional<std::string> Node::OuterXml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return lxq::dom::outerXml(node_);
}

std::optional<std::string> Node::InnerXml() const
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}
	return lxq::dom::innerXml(node_);
}

Node::AttributeList Node::Attributes() const
{
	AttributeList attributes;

	if (node_ == nullptr)
	{
		return attributes;
	}

	lxq::NativeDocPtr doc = lxq::dom::ownerDoc(node_);
	for (lxq::NativeAttrPtr attr = lxq::dom::firstAttr(node_); attr != nullptr; attr = lxq::dom::nextAttr(attr))
	{
		const std::string_view attr_name = lxq::dom::attrLocalName(attr);
		if (!attr_name.empty())
		{
			attributes[toLower(attr_name)] = lxq::dom::attrValue(attr, doc);
		}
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

	for (lxq::NativeNodePtr sibling = lxq::dom::nextSibling(node_); sibling != nullptr; sibling = lxq::dom::nextSibling(sibling))
	{
		if (lxq::dom::nodeType(sibling) == lxq::NodeType::Element)
		{
			nodes.push_back(sibling);
		}
	}

	return nodes;
}

QueryResult Node::Siblings() const
{
	QueryResult::NodeList nodes;

	lxq::NativeNodePtr p = lxq::dom::parent(node_);
	if (p == nullptr)
	{
		return nodes;
	}

	for (lxq::NativeNodePtr siblings = lxq::dom::firstChild(p); siblings != nullptr; siblings = lxq::dom::nextSibling(siblings))
	{
		if (lxq::dom::nodeType(siblings) == lxq::NodeType::Element && siblings != node_)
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

std::optional<Node> Node::FindFirst(std::string_view selector) const
{
	return FindFirst(SelectorParser::Create(selector));
}

std::optional<Node> Node::FindFirst(const SelectorPtr &selector) const
{
	if (node_ == nullptr || !selector)
	{
		return std::nullopt;
	}
	lxq::NativeNodePtr cur = node_;
	while (cur != nullptr)
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element && selector->matches(cur, node_))
		{
			return Node(cur);
		}
		if (lxq::NativeNodePtr child = lxq::dom::firstChild(cur))
		{
			cur = child;
		}
		else
		{
			while (cur != node_ && cur != nullptr && lxq::dom::nextSibling(cur) == nullptr)
			{
				cur = lxq::dom::parent(cur);
			}
			if (cur == node_ || cur == nullptr)
			{
				break;
			}
			cur = lxq::dom::nextSibling(cur);
		}
	}
	return std::nullopt;
}

bool Node::Matches(std::string_view selector) const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return false;
	}
	return Matches(SelectorParser::Create(selector));
}

bool Node::Matches(const SelectorPtr &selector) const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element || !selector)
	{
		return false;
	}
	return selector->matches(node_);
}

QueryResult Node::PrevSiblings() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr)
	{
		return nodes;
	}

	for (lxq::NativeNodePtr sibling = lxq::dom::prevSibling(node_); sibling != nullptr; sibling = lxq::dom::prevSibling(sibling))
	{
		if (lxq::dom::nodeType(sibling) == lxq::NodeType::Element)
		{
			nodes.push_back(sibling);
		}
	}

	return nodes;
}

QueryResult Node::Children() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return nodes;
	}

	for (lxq::NativeNodePtr child = lxq::dom::firstChild(node_); child != nullptr; child = lxq::dom::nextSibling(child))
	{
		if (lxq::dom::nodeType(child) == lxq::NodeType::Element)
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

	for (lxq::NativeNodePtr child = lxq::dom::firstChild(node_); child != nullptr; child = lxq::dom::nextSibling(child))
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

	for (lxq::NativeNodePtr cur = lxq::dom::parent(node_); cur != nullptr; cur = lxq::dom::parent(cur))
	{
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
		{
			nodes.push_back(cur);
		}
	}

	return nodes;
}

QueryResult Node::Descendants() const
{
	QueryResult::NodeList nodes;

	if (node_ == nullptr || lxq::dom::firstChild(node_) == nullptr)
	{
		return nodes;
	}

	// Pre-order iterative traversal of descendants
	std::vector<lxq::NativeNodePtr> stack;
	for (lxq::NativeNodePtr child = lxq::dom::lastChild(node_); child != nullptr; child = lxq::dom::prevSibling(child))
	{
		stack.push_back(child);
	}

	while (!stack.empty())
	{
		lxq::NativeNodePtr cur = stack.back();
		stack.pop_back();
		if (lxq::dom::nodeType(cur) == lxq::NodeType::Element)
		{
			nodes.push_back(cur);
		}
		for (lxq::NativeNodePtr child = lxq::dom::lastChild(cur); child != nullptr; child = lxq::dom::prevSibling(child))
		{
			stack.push_back(child);
		}
	}

	return nodes;
}

std::optional<Node> Node::FirstElementChild() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	return findElementNode(lxq::dom::firstChild(node_), true);
}

std::optional<Node> Node::LastElementChild() const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
	{
		return std::nullopt;
	}
	return findElementNode(lxq::dom::lastChild(node_), false);
}

std::optional<Node> Node::FirstChild() const
{
	lxq::NativeNodePtr child = lxq::dom::firstChild(node_);
	if (child == nullptr)
	{
		return std::nullopt;
	}

	return Node(child);
}

std::optional<Node> Node::LastChild() const
{
	lxq::NativeNodePtr child = lxq::dom::lastChild(node_);
	if (child == nullptr)
	{
		return std::nullopt;
	}

	return Node(child);
}

std::optional<Node> Node::NextNode() const
{
	lxq::NativeNodePtr next = lxq::dom::nextSibling(node_);
	if (next == nullptr)
	{
		return std::nullopt;
	}

	return Node(next);
}

std::optional<Node> Node::PrevNode() const
{
	lxq::NativeNodePtr prev = lxq::dom::prevSibling(node_);
	if (prev == nullptr)
	{
		return std::nullopt;
	}

	return Node(prev);
}

#ifdef LXQ_BACKEND_LIBXML2
std::optional<xmlElementType> Node::NodeType() const noexcept
{
	if (node_ == nullptr)
	{
		return std::nullopt;
	}

	return node_->type;
}
#endif

bool Node::HasAttribute(std::string_view key) const
{
	return hasAttribute(node_, key);
}

bool Node::HasClass(std::string_view className) const
{
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element || className.empty())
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
	if (node_ == nullptr || lxq::dom::nodeType(node_) != lxq::NodeType::Element)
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

	lxq::NativeNodePtr current = node_;
	while (current != nullptr)
	{
		if (lxq::dom::nodeType(current) == lxq::NodeType::Element && selector->matches(current))
		{
			return Node(current);
		}
		current = lxq::dom::parent(current);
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
	lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeNode(node_));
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

#if defined(LXQ_BACKEND_BROWSER) && defined(__EMSCRIPTEN__)
emscripten::val Node::ToJsVal() const
{
	return lxq::browser::getNodeVal(node_);
}

emscripten::val Node::ShadowRoot() const
{
	emscripten::val el = ToJsVal();
	if (el.isNull() || el.isUndefined())
	{
		return emscripten::val::null();
	}
	emscripten::val sr = el["shadowRoot"];
	if (sr.isNull() || sr.isUndefined())
	{
		return emscripten::val::null();
	}
	return sr;
}
#endif
