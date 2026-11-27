#pragma once

#include <libxml/tree.h>
#include <libxml/HTMLparser.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#include "Platform.h"
#include "css/Selector.h"
#include "Helpers.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathAst.h"
#include "xpath/XPathContext.h"
#endif

class QueryResult;

class LXQ_API Node
{
public:
	using AttributeList = std::unordered_map<std::string, std::string>;

	Node() = delete;
	Node(xmlNodePtr node) noexcept : node_(node) {}
	virtual ~Node() = default;

	[[nodiscard]] std::optional<Node> Parent() const;
	[[nodiscard]] std::optional<Node> ParentElement() const;
	[[nodiscard]] std::optional<Node> Root() const;
	[[nodiscard]] std::optional<Node> NextSibling() const;
	[[nodiscard]] std::optional<Node> PrevSibling() const;
	[[nodiscard]] std::optional<Node> ChildAt(std::size_t i) const;
	[[nodiscard]] unsigned long ChildNum() const;
	[[nodiscard]] std::optional<std::string> Attribute(std::string_view key) const;
	[[nodiscard]] std::optional<std::string> Id() const;
	[[nodiscard]] std::optional<std::string> Text() const;
	[[nodiscard]] std::optional<std::string> OwnText() const;
	[[nodiscard]] std::optional<std::string> TextNormalized() const;
	[[nodiscard]] std::optional<std::string> OwnTextNormalized() const;
	[[nodiscard]] std::optional<std::string> Content() const;
	[[nodiscard]] std::optional<std::string> TagName() const;
	[[nodiscard]] std::optional<std::string> LocalName() const;
	[[nodiscard]] std::optional<std::string> Prefix() const;
	[[nodiscard]] std::optional<std::string> NamespaceUri() const;
	[[nodiscard]] std::optional<std::string> OuterHtml() const;
	[[nodiscard]] std::optional<std::string> InnerHtml() const;
	[[nodiscard]] AttributeList Attributes() const;
	[[nodiscard]] QueryResult NextSiblings() const;
	[[nodiscard]] QueryResult Siblings() const;
	[[nodiscard]] QueryResult Find(std::string_view selector) const;
	[[nodiscard]] QueryResult Find(const SelectorPtr &selector) const;
#ifdef LXQ_HAS_XPATH3
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(const lxml2::xpath::XPathExprPtr &expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr, const lxml2::xpath::XPathContext &ctx) const;

	[[nodiscard]] QueryResult FindXPath(std::string_view expr) const;
	[[nodiscard]] QueryResult FindXPath(const lxml2::xpath::XPathExprPtr &expr) const;
#endif
	[[nodiscard]] QueryResult PrevSiblings() const;
	[[nodiscard]] QueryResult Children() const;
	[[nodiscard]] QueryResult ChildNodes() const;
	[[nodiscard]] QueryResult Ancestors() const;
	[[nodiscard]] QueryResult Descendants() const;

	[[nodiscard]] bool HasAttribute(std::string_view key) const;
	[[nodiscard]] bool HasClass(std::string_view className) const;
	[[nodiscard]] std::vector<std::string> Classes() const;
	[[nodiscard]] std::optional<Node> Closest(std::string_view selector) const;
	[[nodiscard]] std::optional<Node> Closest(const SelectorPtr &selector) const;

	[[nodiscard]] std::optional<Node> FirstElementChild() const;
	[[nodiscard]] std::optional<Node> LastElementChild() const;
	[[nodiscard]] std::optional<Node> FirstChild() const;
	[[nodiscard]] std::optional<Node> LastChild() const;
	[[nodiscard]] std::optional<Node> NextNode() const;
	[[nodiscard]] std::optional<Node> PrevNode() const;

	[[nodiscard]] std::optional<xmlElementType> NodeType() const noexcept;
	[[nodiscard]] bool IsElement() const noexcept { return node_ != nullptr && node_->type == XML_ELEMENT_NODE; }
	[[nodiscard]] bool IsText() const noexcept { return node_ != nullptr && node_->type == XML_TEXT_NODE; }
	[[nodiscard]] bool IsComment() const noexcept { return node_ != nullptr && node_->type == XML_COMMENT_NODE; }
	[[nodiscard]] bool IsCData() const noexcept { return node_ != nullptr && node_->type == XML_CDATA_SECTION_NODE; }
	[[nodiscard]] bool IsDocument() const noexcept
	{
		return node_ != nullptr && (node_->type == XML_DOCUMENT_NODE || node_->type == XML_HTML_DOCUMENT_NODE);
	}
	[[nodiscard]] bool IsEmpty() const { return NodeIsEmpty(node_); }

	[[nodiscard]] friend bool operator==(const Node &a, const Node &b) noexcept { return a.node_ == b.node_; }
	[[nodiscard]] friend bool operator!=(const Node &a, const Node &b) noexcept { return a.node_ != b.node_; }
	[[nodiscard]] friend bool operator==(const Node &a, xmlNodePtr b) noexcept { return a.node_ == b; }
	[[nodiscard]] friend bool operator!=(const Node &a, xmlNodePtr b) noexcept { return a.node_ != b; }
	[[nodiscard]] friend bool operator==(xmlNodePtr a, const Node &b) noexcept { return a == b.node_; }
	[[nodiscard]] friend bool operator!=(xmlNodePtr a, const Node &b) noexcept { return a != b.node_; }

	[[nodiscard]] operator xmlNodePtr() const noexcept
	{
		return node_;
	}

	[[nodiscard]] xmlNodePtr operator()() const noexcept
	{
		return node_;
	}

	[[nodiscard]] bool valid() const noexcept
	{
		return node_ != nullptr;
	}

	[[nodiscard]] xmlNodePtr getRaw() const noexcept
	{
		return node_;
	}

protected:
	xmlNodePtr node_;
};
