#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#include "Platform.h"
#include "DomBackend.h"
#include "css/Selector.h"
#include "Helpers.h"
#if defined(LXQ_BACKEND_BROWSER) && defined(__EMSCRIPTEN__)
#include <emscripten/val.h>
#endif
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
	Node(lxq::NativeNodePtr node) noexcept : node_(node) {}
	Node(const Node &) = default;
	Node &operator=(const Node &) = default;
	Node(Node &&) = default;
	Node &operator=(Node &&) = default;
	virtual ~Node();

	[[nodiscard]] std::optional<Node> Parent() const;
	[[nodiscard]] std::optional<Node> ParentElement() const;
	[[nodiscard]] std::optional<Node> Root() const;
	[[nodiscard]] std::optional<Node> DocumentNode() const noexcept
	{
		lxq::NativeNodePtr dn = lxq::dom::docAsNode(lxq::dom::ownerDoc(node_));
		return dn != nullptr ? std::optional<Node>(Node(dn)) : std::nullopt;
	}
	[[nodiscard]] std::optional<Node> NextSibling() const;
	[[nodiscard]] std::optional<Node> PrevSibling() const;
	[[nodiscard]] std::optional<Node> ChildAt(std::size_t i) const;
	[[nodiscard]] unsigned long ChildNum() const;
	[[nodiscard]] std::optional<std::size_t> ElementIndex() const noexcept;
	[[nodiscard]] std::size_t Depth() const noexcept;
	[[nodiscard]] std::optional<std::string> Attribute(std::string_view key) const;
	[[nodiscard]] std::optional<std::string> Id() const;
	[[nodiscard]] std::optional<std::string> Text() const;
	[[nodiscard]] std::optional<std::string> OwnText() const;
	[[nodiscard]] std::optional<std::string> TextNormalized() const;
	[[nodiscard]] std::optional<std::string> OwnTextNormalized() const;
	[[nodiscard]] std::optional<std::string> Content() const;
	[[nodiscard]] std::string_view TextData() const noexcept { return lxq::dom::textData(node_); }
	[[nodiscard]] std::optional<std::string> TagName() const;
	[[nodiscard]] std::optional<std::string> LocalName() const;
	[[nodiscard]] std::string_view LocalNameView() const noexcept
	{
		return IsElement() ? lxq::dom::localName(node_) : std::string_view{};
	}
	[[nodiscard]] std::optional<std::string> Prefix() const;
	[[nodiscard]] std::optional<std::string> NamespaceUri() const;
	[[nodiscard]] std::optional<std::string> OuterHtml() const;
	[[nodiscard]] std::optional<std::string> InnerHtml() const;
	[[nodiscard]] std::optional<std::string> OuterXml() const;
	[[nodiscard]] std::optional<std::string> InnerXml() const;
	[[nodiscard]] AttributeList Attributes() const;
	[[nodiscard]] QueryResult NextSiblings() const;
	[[nodiscard]] QueryResult Siblings() const;
	[[nodiscard]] QueryResult Find(std::string_view selector) const;
	[[nodiscard]] QueryResult Find(const SelectorPtr &selector) const;
	[[nodiscard]] std::optional<Node> FindFirst(std::string_view selector) const;
	[[nodiscard]] std::optional<Node> FindFirst(const SelectorPtr &selector) const;
	[[nodiscard]] bool Matches(std::string_view selector) const;
	[[nodiscard]] bool Matches(const SelectorPtr &selector) const;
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

	template <typename Fn>
	void ForEachChild(Fn &&fn) const
	{
		forEachChild(node_, [&fn](lxq::NativeNodePtr child)
					 {
						 Node childNode(child);
						 if constexpr (std::is_convertible_v<decltype(fn(childNode)), bool>)
						 {
							 return static_cast<bool>(fn(childNode));
						 }
						 else
						 {
							 fn(childNode);
							 return true;
						 }
					 });
	}

	template <typename Fn>
	void ForEachChildReverse(Fn &&fn) const
	{
		forEachChildReverse(node_, [&fn](lxq::NativeNodePtr child)
							{
								Node childNode(child);
								if constexpr (std::is_convertible_v<decltype(fn(childNode)), bool>)
								{
									return static_cast<bool>(fn(childNode));
								}
								else
								{
									fn(childNode);
									return true;
								}
							});
	}

	template <typename Fn>
	void ForEachElementChild(Fn &&fn) const
	{
		forEachElementChild(node_, [&fn](lxq::NativeNodePtr child)
							{
								Node childNode(child);
								if constexpr (std::is_convertible_v<decltype(fn(childNode)), bool>)
								{
									return static_cast<bool>(fn(childNode));
								}
								else
								{
									fn(childNode);
									return true;
								}
							});
	}

	template <typename Fn>
	void ForEachElementChildReverse(Fn &&fn) const
	{
		forEachElementChildReverse(node_, [&fn](lxq::NativeNodePtr child)
								   {
									   Node childNode(child);
									   if constexpr (std::is_convertible_v<decltype(fn(childNode)), bool>)
									   {
										   return static_cast<bool>(fn(childNode));
									   }
									   else
									   {
										   fn(childNode);
										   return true;
									   }
								   });
	}

	template <typename Fn>
	void ForEachDescendant(Fn &&fn) const
	{
		forEachDescendant(node_, [&fn](lxq::NativeNodePtr cur)
						  {
							  Node curNode(cur);
							  if constexpr (std::is_convertible_v<decltype(fn(curNode)), bool>)
							  {
								  return static_cast<bool>(fn(curNode));
							  }
							  else
							  {
								  fn(curNode);
								  return true;
							  }
						  });
	}

	template <typename Fn>
	void ForEachElementDescendant(Fn &&fn) const
	{
		forEachElementDescendant(node_, [&fn](lxq::NativeNodePtr cur)
								 {
									 Node curNode(cur);
									 if constexpr (std::is_convertible_v<decltype(fn(curNode)), bool>)
									 {
										 return static_cast<bool>(fn(curNode));
									 }
									 else
									 {
										 fn(curNode);
										 return true;
									 }
								 });
	}

	template <typename Fn>
	void ForEachAttribute(Fn &&fn) const
	{
		forEachAttribute(node_, std::forward<Fn>(fn));
	}

	[[nodiscard]] lxq::NodeType GetNodeType() const noexcept { return lxq::dom::nodeType(node_); }
#ifdef LXQ_BACKEND_LIBXML2
	[[nodiscard]] std::optional<xmlElementType> NodeType() const noexcept;
#endif
	[[nodiscard]] bool IsElement() const noexcept { return lxq::dom::nodeType(node_) == lxq::NodeType::Element; }
	[[nodiscard]] bool IsText() const noexcept { return lxq::dom::nodeType(node_) == lxq::NodeType::Text; }
	[[nodiscard]] bool IsComment() const noexcept { return lxq::dom::nodeType(node_) == lxq::NodeType::Comment; }
	[[nodiscard]] bool IsCData() const noexcept { return lxq::dom::nodeType(node_) == lxq::NodeType::CData; }
	[[nodiscard]] bool IsDocument() const noexcept
	{
		const lxq::NodeType t = lxq::dom::nodeType(node_);
		return t == lxq::NodeType::Document || t == lxq::NodeType::HtmlDocument;
	}
	[[nodiscard]] bool IsNamespace() const noexcept { return lxq::dom::nodeType(node_) == lxq::NodeType::Namespace; }
	[[nodiscard]] bool IsBlank() const noexcept { return lxq::dom::isBlankNode(node_); }
	[[nodiscard]] bool IsHtml() const noexcept { return lxq::dom::isHtmlDoc(lxq::dom::ownerDoc(node_)); }
	[[nodiscard]] bool IsTag(std::string_view name) const noexcept { return IsEqualElement(node_, name); }
	[[nodiscard]] bool HasChildren() const noexcept { return lxq::dom::firstChild(node_) != nullptr; }
	[[nodiscard]] bool HasElementChildren() const noexcept
	{
		for (lxq::NativeNodePtr child = lxq::dom::firstChild(node_); child != nullptr; child = lxq::dom::nextSibling(child))
		{
			if (lxq::dom::nodeType(child) == lxq::NodeType::Element)
			{
				return true;
			}
		}
		return false;
	}
	[[nodiscard]] bool IsEmpty() const { return NodeIsEmpty(node_); }

	[[nodiscard]] friend bool operator==(const Node &a, const Node &b) noexcept { return a.node_ == b.node_; }
	[[nodiscard]] friend bool operator!=(const Node &a, const Node &b) noexcept { return a.node_ != b.node_; }
	[[nodiscard]] friend bool operator==(const Node &a, lxq::NativeNodePtr b) noexcept { return a.node_ == b; }
	[[nodiscard]] friend bool operator!=(const Node &a, lxq::NativeNodePtr b) noexcept { return a.node_ != b; }
	[[nodiscard]] friend bool operator==(lxq::NativeNodePtr a, const Node &b) noexcept { return a == b.node_; }
	[[nodiscard]] friend bool operator!=(lxq::NativeNodePtr a, const Node &b) noexcept { return a != b.node_; }

	[[nodiscard]] operator lxq::NativeNodePtr() const noexcept
	{
		return node_;
	}

	[[nodiscard]] lxq::NativeNodePtr operator()() const noexcept
	{
		return node_;
	}

	[[nodiscard]] bool valid() const noexcept
	{
		return node_ != nullptr;
	}

	[[nodiscard]] lxq::NativeNodePtr getRaw() const noexcept
	{
		return node_;
	}

#if defined(LXQ_BACKEND_BROWSER) && defined(__EMSCRIPTEN__)
	[[nodiscard]] emscripten::val ToJsVal() const;
	[[nodiscard]] emscripten::val ShadowRoot() const;
#endif

protected:
	lxq::NativeNodePtr node_;
};
