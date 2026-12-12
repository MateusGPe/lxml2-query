#include "Document.h"
#include "Exceptions.h"
#ifdef LXQ_HAS_HTML5
#include "Html5Parser.h"
#endif
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#endif
#include <climits>
#include <limits>

namespace lxml2
{
Exception::~Exception() = default;
ParseException::~ParseException() = default;
InvalidSelectorException::~InvalidSelectorException() = default;
DocumentException::~DocumentException() = default;
XPathException::~XPathException() = default;
XPathTypeException::~XPathTypeException() = default;
} // namespace lxml2

namespace
{
template <typename DocPtr>
bool finalizeDocument(DocPtr &htmldoc, lxq::NativeNodePtr &root, lxq::NativeDocPtr rawDoc) noexcept
{
	htmldoc.reset(rawDoc);
	if (htmldoc)
	{
		root = lxq::dom::docRoot(htmldoc.get());
		if (root)
		{
			return true;
		}
		htmldoc.reset();
	}
	root = nullptr;
	return false;
}
} // namespace

bool Document::parse(std::string_view input)
{
#ifdef LXQ_HAS_HTML5
	return finalizeDocument(htmldoc_, root_, lxml2::parseHtml5FileToXmlDoc(input));
#else
	return finalizeDocument(htmldoc_, root_, lxq::dom::parseHtmlFile(input));
#endif
}

bool Document::parseMemory(std::string_view input)
{
	if (input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return false;
	}

#ifdef LXQ_HAS_HTML5
	return finalizeDocument(htmldoc_, root_, lxml2::parseHtml5MemoryToXmlDoc(input));
#else
	return finalizeDocument(htmldoc_, root_, lxq::dom::parseHtmlMemory(input));
#endif
}

bool Document::parseXml(std::string_view input)
{
	return finalizeDocument(htmldoc_, root_, lxq::dom::parseXmlFile(input));
}

bool Document::parseXmlMemory(std::string_view input)
{
	if (input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return false;
	}

	return finalizeDocument(htmldoc_, root_, lxq::dom::parseXmlMemory(input));
}

void Document::maybeAutoSync() const noexcept
{
#ifdef LXQ_BACKEND_BROWSER
	if (htmldoc_ && lxq::browser::autoSync(htmldoc_.get()))
	{
		try
		{
			const_cast<Document *>(this)->syncIfStale();
		}
		catch (...)
		{
		}
	}
#endif
}

std::optional<Node> Document::root() const noexcept
{
	maybeAutoSync();
	return root_ != nullptr ? std::optional<Node>(Node(root_)) : std::nullopt;
}

std::optional<Node> Document::documentNode() const noexcept
{
	maybeAutoSync();
	lxq::NativeNodePtr dn = lxq::dom::docAsNode(htmldoc_.get());
	return dn != nullptr ? std::optional<Node>(Node(dn)) : std::nullopt;
}

QueryResult Document::Find(std::string_view strsel) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	maybeAutoSync();
	return QueryResult::Find(root_, strsel);
}

QueryResult Document::Find(const SelectorPtr &selector) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	maybeAutoSync();
	return QueryResult::Find(root_, selector);
}

std::optional<Node> Document::FindFirst(std::string_view strsel) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	maybeAutoSync();
	return Node(root_).FindFirst(strsel);
}

std::optional<Node> Document::FindFirst(const SelectorPtr &selector) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	maybeAutoSync();
	return Node(root_).FindFirst(selector);
}

#ifdef LXQ_HAS_XPATH3
lxml2::xpath::XdmValue Document::EvaluateXPath(std::string_view expr) const
{
	return EvaluateXPath(lxml2::xpath::XPathParser::Create(expr));
}

lxml2::xpath::XdmValue Document::EvaluateXPath(const lxml2::xpath::XPathExprPtr &expr) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	if (!expr)
	{
		throw lxml2::XPathException("XPath expression is null", "XPTY0004");
	}
	maybeAutoSync();
	lxq::NativeNodePtr docNode = lxq::dom::docAsNode(htmldoc_.get());
	lxml2::xpath::XPathContext ctx(docNode != nullptr ? lxml2::xpath::NodeHandle::fromNativeDoc(htmldoc_.get())
	                                                  : lxml2::xpath::NodeHandle::fromNativeNode(root_));
	return expr->evaluate(ctx);
}

lxml2::xpath::XdmValue Document::EvaluateXPath(std::string_view expr, const lxml2::xpath::XPathContext &ctx) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	maybeAutoSync();
	auto parsed = lxml2::xpath::XPathParser::Create(expr);
	lxml2::xpath::XPathContext copy = ctx;
	return parsed->evaluate(copy);
}

QueryResult Document::FindXPath(std::string_view expr) const
{
	return EvaluateXPath(expr).toQueryResult();
}

QueryResult Document::FindXPath(const lxml2::xpath::XPathExprPtr &expr) const
{
	return EvaluateXPath(expr).toQueryResult();
}
#endif

#ifdef LXQ_BACKEND_BROWSER
Document Document::fromBrowserSnapshot(lxq::browser::SnapshotData &&snapshot)
{
	Document doc;
	finalizeDocument(doc.htmldoc_, doc.root_, lxq::browser::createFromSnapshot(std::move(snapshot)));
	return doc;
}

#ifdef __EMSCRIPTEN__
Document Document::fromBrowserDom(emscripten::val dom_node, bool observe_mutations)
{
	Document doc;
	finalizeDocument(doc.htmldoc_, doc.root_, lxq::browser::attachDom(dom_node, observe_mutations));
	return doc;
}

Document Document::fromBrowserDom(emscripten::val dom_node, const lxq::browser::BrowserAttachOptions &opts)
{
	Document doc;
	finalizeDocument(doc.htmldoc_, doc.root_, lxq::browser::attachDom(dom_node, opts));
	return doc;
}

emscripten::val Document::toJsVal() const
{
	return lxq::browser::getDocVal(htmldoc_.get());
}
#endif

bool Document::isStale() const noexcept
{
	return lxq::browser::isStale(htmldoc_.get());
}

bool Document::sync()
{
	if (!htmldoc_)
	{
		return false;
	}
	if (!lxq::browser::sync(htmldoc_.get()))
	{
		return false;
	}
	root_ = lxq::dom::docRoot(htmldoc_.get());
	return root_ != nullptr;
}

bool Document::syncIfStale()
{
	if (!isStale())
	{
		return false;
	}
	return sync();
}

void Document::setAutoSync(bool enabled) noexcept
{
	lxq::browser::setAutoSync(htmldoc_.get(), enabled);
}

bool Document::autoSync() const noexcept
{
	return lxq::browser::autoSync(htmldoc_.get());
}
#endif
