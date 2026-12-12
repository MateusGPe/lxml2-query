#pragma once

#include <string>
#include <string_view>
#include <memory>
#include <type_traits>

#include "Platform.h"
#include "DomBackend.h"
#include "QueryResult.h"
#include "Exceptions.h"
#if defined(LXQ_BACKEND_BROWSER) && defined(__EMSCRIPTEN__)
#include <emscripten/val.h>
#endif
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathAst.h"
#include "xpath/XPathContext.h"
#endif

#ifdef LXQ_BACKEND_LIBXML2
inline void EnsureLibXmlInit() noexcept
{
	lxq::dom::ensureInit();
}
#endif

class LXQ_API Document
{
public:
	Document() noexcept : htmldoc_(nullptr, &lxq::dom::freeDoc), root_(nullptr)
	{
		lxq::dom::ensureInit();
#ifdef LXQ_BACKEND_LIBXML2
		LIBXML_TEST_VERSION
#endif
	}

	Document(const Document &) = delete;
	Document &operator=(const Document &) = delete;

	Document(Document &&other) noexcept : htmldoc_(std::move(other.htmldoc_)), root_(other.root_)
	{
		other.root_ = nullptr;
	}

	Document &operator=(Document &&other) noexcept
	{
		if (this != &other)
		{
			htmldoc_ = std::move(other.htmldoc_);
			root_ = other.root_;
			other.root_ = nullptr;
		}
		return *this;
	}

	~Document() = default;

	bool parse(std::string_view input);
	bool parseMemory(std::string_view input);

	bool parseXml(std::string_view input);
	bool parseXmlMemory(std::string_view input);

	[[nodiscard]] QueryResult Find(std::string_view) const;
	[[nodiscard]] QueryResult Find(const SelectorPtr &) const;
	[[nodiscard]] std::optional<Node> FindFirst(std::string_view) const;
	[[nodiscard]] std::optional<Node> FindFirst(const SelectorPtr &) const;

#ifdef LXQ_HAS_XPATH3
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(const lxml2::xpath::XPathExprPtr &expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr,
	                                                   const lxml2::xpath::XPathContext &ctx) const;

	[[nodiscard]] QueryResult FindXPath(std::string_view expr) const;
	[[nodiscard]] QueryResult FindXPath(const lxml2::xpath::XPathExprPtr &expr) const;
#endif

	[[nodiscard]] std::optional<Node> root() const noexcept
	{
		return root_ != nullptr ? std::optional<Node>(Node(root_)) : std::nullopt;
	}
	[[nodiscard]] std::optional<Node> documentNode() const noexcept
	{
		lxq::NativeNodePtr dn = lxq::dom::docAsNode(htmldoc_.get());
		return dn != nullptr ? std::optional<Node>(Node(dn)) : std::nullopt;
	}
	[[nodiscard]] bool isHtml() const noexcept { return lxq::dom::isHtmlDoc(htmldoc_.get()); }

	[[nodiscard]] lxq::NativeNodePtr getNativeRoot() const noexcept { return root_; }
	[[nodiscard]] lxq::NativeDocPtr getNativeDoc() const noexcept { return htmldoc_.get(); }

#ifdef LXQ_BACKEND_LIBXML2
	[[nodiscard]] xmlNodePtr getRoot() const noexcept { return root_; }
	[[nodiscard]] xmlDocPtr getDoc() const noexcept { return htmldoc_.get(); }
#endif

	[[nodiscard]] bool isValid() const noexcept { return htmldoc_ && root_ != nullptr; }

#ifdef LXQ_BACKEND_BROWSER
	[[nodiscard]] static Document fromBrowserSnapshot(lxq::browser::SnapshotData &&snapshot);
#ifdef __EMSCRIPTEN__
	[[nodiscard]] static Document fromBrowserDom(emscripten::val dom_node, bool observe_mutations = true);
	[[nodiscard]] static Document fromBrowserDom(emscripten::val dom_node,
	                                             const lxq::browser::BrowserAttachOptions &opts);
	[[nodiscard]] emscripten::val toJsVal() const;
#endif
	[[nodiscard]] bool isStale() const noexcept;
	bool sync();
	bool syncIfStale();
	void setAutoSync(bool enabled) noexcept;
	[[nodiscard]] bool autoSync() const noexcept;
#endif

protected:
	void maybeAutoSync() const;
	std::unique_ptr<std::remove_pointer_t<lxq::NativeDocPtr>, void (*)(lxq::NativeDocPtr) noexcept> htmldoc_;
	lxq::NativeNodePtr root_{nullptr};
};
