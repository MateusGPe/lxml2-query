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
	[[nodiscard]] std::optional<Node> NextSibling() const;
	[[nodiscard]] std::optional<Node> PrevSibling() const;
	[[nodiscard]] std::optional<Node> ChildAt(std::size_t i) const;
	[[nodiscard]] unsigned long ChildNum() const;
	[[nodiscard]] std::optional<std::string> Attribute(std::string_view key) const;
	[[nodiscard]] std::optional<std::string> Text() const;
	[[nodiscard]] std::optional<std::string> OwnText() const;
	[[nodiscard]] std::optional<std::string> TextNormalized() const;
	[[nodiscard]] std::optional<std::string> OwnTextNormalized() const;
	[[nodiscard]] std::optional<std::string> TagName() const;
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

	[[nodiscard]] bool HasAttribute(std::string_view key) const;
	[[nodiscard]] bool HasClass(std::string_view className) const;
	[[nodiscard]] std::vector<std::string> Classes() const;
	[[nodiscard]] std::optional<Node> Closest(std::string_view selector) const;
	[[nodiscard]] std::optional<Node> Closest(const SelectorPtr &selector) const;

	[[nodiscard]] std::optional<Node> FirstElementChild() const;
	[[nodiscard]] std::optional<Node> LastElementChild() const;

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
