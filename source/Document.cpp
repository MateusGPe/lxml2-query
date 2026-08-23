#include "Document.h"
#include "Exceptions.h"
#include <climits>
#include <limits>

bool Document::parse(std::string_view input)
{
	std::string filename(input);
	htmldoc_.reset(htmlReadFile(filename.c_str(), "UTF-8",
								HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET));

	if (htmldoc_)
	{
		root_ = xmlDocGetRootElement(htmldoc_.get());
		if (root_)
		{
			return true;
		}
		htmldoc_.reset();
	}
	root_ = nullptr;
	return false;
}

bool Document::parseMemory(std::string_view input)
{
	if (input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return false;
	}

	htmldoc_.reset(htmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
								  HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET));

	if (htmldoc_)
	{
		root_ = xmlDocGetRootElement(htmldoc_.get());
		if (root_)
		{
			return true;
		}
		htmldoc_.reset();
	}
	root_ = nullptr;
	return false;
}

bool Document::parseXml(std::string_view input)
{
	std::string filename(input);
	htmldoc_.reset(xmlReadFile(filename.c_str(), "UTF-8",
							   XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT));

	if (htmldoc_)
	{
		root_ = xmlDocGetRootElement(htmldoc_.get());
		if (root_)
		{
			return true;
		}
		htmldoc_.reset();
	}
	root_ = nullptr;
	return false;
}

bool Document::parseXmlMemory(std::string_view input)
{
	if (input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return false;
	}

	htmldoc_.reset(xmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
								 XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT));

	if (htmldoc_)
	{
		root_ = xmlDocGetRootElement(htmldoc_.get());
		if (root_)
		{
			return true;
		}
		htmldoc_.reset();
	}
	root_ = nullptr;
	return false;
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