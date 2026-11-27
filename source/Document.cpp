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

namespace
{
template <typename DocPtr>
bool finalizeDocument(DocPtr &htmldoc, xmlNodePtr &root, xmlDocPtr rawDoc) noexcept
{
	htmldoc.reset(rawDoc);
	if (htmldoc)
	{
		root = xmlDocGetRootElement(htmldoc.get());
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
	std::string filename(input);
	return finalizeDocument(htmldoc_, root_,
							htmlReadFile(filename.c_str(), "UTF-8",
										 HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET));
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
	return finalizeDocument(htmldoc_, root_,
							htmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
										   HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET));
#endif
}

bool Document::parseXml(std::string_view input)
{
	std::string filename(input);
	return finalizeDocument(htmldoc_, root_,
							xmlReadFile(filename.c_str(), "UTF-8",
										XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT));
}

bool Document::parseXmlMemory(std::string_view input)
{
	if (input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return false;
	}

	return finalizeDocument(htmldoc_, root_,
							xmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
										  XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT));
}

QueryResult Document::Find(std::string_view strsel) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	return QueryResult::Find(root_, strsel);
}

QueryResult Document::Find(const SelectorPtr &selector) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
	return QueryResult::Find(root_, selector);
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
	lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(htmldoc_.get()));
	return expr->evaluate(ctx);
}

lxml2::xpath::XdmValue Document::EvaluateXPath(std::string_view expr, const lxml2::xpath::XPathContext &ctx) const
{
	if (!htmldoc_ || !root_)
	{
		throw lxml2::DocumentException("Document not initialized");
	}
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