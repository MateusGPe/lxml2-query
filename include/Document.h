#pragma once

#include <libxml/tree.h>
#include <libxml/HTMLparser.h>
#include <libxml/parser.h>

#include <string>
#include <string_view>
#include <memory>
#include <mutex>

#include "Platform.h"
#include "QueryResult.h"
#include "Exceptions.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathAst.h"
#include "xpath/XPathContext.h"
#endif

inline void EnsureLibXmlInit() noexcept
{
	static std::once_flag init_flag;
	std::call_once(init_flag, []() {
		xmlInitParser();
	});
}

class LXQ_API Document
{
public:
	Document() noexcept : htmldoc_(nullptr, xmlFreeDoc), root_(nullptr)
	{
		EnsureLibXmlInit();
		LIBXML_TEST_VERSION
	}

	Document(const Document &) = delete;
	Document &operator=(const Document &) = delete;

	Document(Document &&other) noexcept
		: htmldoc_(std::move(other.htmldoc_)), root_(other.root_)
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

#ifdef LXQ_HAS_XPATH3
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(const lxml2::xpath::XPathExprPtr &expr) const;
	[[nodiscard]] lxml2::xpath::XdmValue EvaluateXPath(std::string_view expr, const lxml2::xpath::XPathContext &ctx) const;

	[[nodiscard]] QueryResult FindXPath(std::string_view expr) const;
	[[nodiscard]] QueryResult FindXPath(const lxml2::xpath::XPathExprPtr &expr) const;
#endif

	[[nodiscard]] xmlNodePtr getRoot() const noexcept { return root_; }
	[[nodiscard]] xmlDocPtr getDoc() const noexcept { return htmldoc_.get(); }

	[[nodiscard]] bool isValid() const noexcept { return htmldoc_ && root_ != nullptr; }

protected:
	std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)> htmldoc_;
	xmlNodePtr root_{nullptr};
};