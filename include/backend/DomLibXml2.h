#pragma once

#include <libxml/HTMLparser.h>
#include <libxml/HTMLtree.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlsave.h>

#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace lxq
{
using NativeNodePtr = xmlNodePtr;
using NativeDocPtr = xmlDocPtr;
using NativeAttrPtr = xmlAttrPtr;

namespace dom
{

inline void ensureInit() noexcept
{
	static const bool initialized = []() noexcept
	{
		xmlInitParser();
		return true;
	}();
	(void)initialized;
}

[[nodiscard]] inline NativeDocPtr parseHtmlFile(std::string_view filename) noexcept
{
	ensureInit();
	std::string path(filename);
	return htmlReadFile(path.c_str(), "UTF-8",
						HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET);
}

[[nodiscard]] inline NativeDocPtr parseHtmlMemory(std::string_view input) noexcept
{
	ensureInit();
	if (input.empty() || input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return nullptr;
	}
	return htmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
						  HTML_PARSE_NOBLANKS | HTML_PARSE_COMPACT | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET);
}

[[nodiscard]] inline NativeDocPtr parseXmlFile(std::string_view filename) noexcept
{
	ensureInit();
	std::string path(filename);
	return xmlReadFile(path.c_str(), "UTF-8",
					   XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT);
}

[[nodiscard]] inline NativeDocPtr parseXmlMemory(std::string_view input) noexcept
{
	ensureInit();
	if (input.empty() || input.length() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		return nullptr;
	}
	return xmlReadMemory(input.data(), static_cast<int>(input.length()), nullptr, "UTF-8",
						 XML_PARSE_NOBLANKS | XML_PARSE_COMPACT | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NONET | XML_PARSE_NODICT);
}

inline void freeDoc(NativeDocPtr doc) noexcept
{
	if (doc != nullptr)
	{
		xmlFreeDoc(doc);
	}
}

[[nodiscard]] inline NativeNodePtr docRoot(NativeDocPtr doc) noexcept
{
	return doc != nullptr ? xmlDocGetRootElement(doc) : nullptr;
}

[[nodiscard]] inline NativeNodePtr docAsNode(NativeDocPtr doc) noexcept
{
	return reinterpret_cast<NativeNodePtr>(doc);
}

[[nodiscard]] inline NativeDocPtr ownerDoc(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->doc : nullptr;
}

[[nodiscard]] inline NodeType nodeType(NativeNodePtr node) noexcept
{
	if (node == nullptr)
	{
		return NodeType::Unknown;
	}
	switch (node->type)
	{
	case XML_ELEMENT_NODE:
		return NodeType::Element;
	case XML_ATTRIBUTE_NODE:
		return NodeType::Attribute;
	case XML_TEXT_NODE:
		return NodeType::Text;
	case XML_CDATA_SECTION_NODE:
		return NodeType::CData;
	case XML_COMMENT_NODE:
		return NodeType::Comment;
	case XML_DOCUMENT_NODE:
		return NodeType::Document;
	case XML_HTML_DOCUMENT_NODE:
		return NodeType::HtmlDocument;
	case XML_DOCUMENT_TYPE_NODE:
	case XML_DTD_NODE:
		return NodeType::DocumentType;
	case XML_PI_NODE:
		return NodeType::ProcessingInstruction;
	case XML_NAMESPACE_DECL:
		return NodeType::Namespace;
	default:
		return NodeType::Unknown;
	}
}

[[nodiscard]] inline bool isHtmlDoc(NativeDocPtr doc) noexcept
{
	return doc != nullptr && doc->type == XML_HTML_DOCUMENT_NODE;
}

[[nodiscard]] inline bool isBlankNode(NativeNodePtr node) noexcept
{
	return node != nullptr && xmlIsBlankNode(node) != 0;
}

[[nodiscard]] inline NativeNodePtr parent(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->parent : nullptr;
}

[[nodiscard]] inline NativeNodePtr firstChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->children : nullptr;
}

[[nodiscard]] inline NativeNodePtr lastChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->last : nullptr;
}

[[nodiscard]] inline NativeNodePtr nextSibling(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->next : nullptr;
}

[[nodiscard]] inline NativeNodePtr prevSibling(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->prev : nullptr;
}

[[nodiscard]] inline std::string_view localName(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->name == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(node->name);
}

[[nodiscard]] inline std::string_view prefix(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->ns == nullptr || node->ns->prefix == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(node->ns->prefix);
}

[[nodiscard]] inline std::string_view namespaceUri(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->ns == nullptr || node->ns->href == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(node->ns->href);
}

[[nodiscard]] inline std::string qualifiedName(NativeNodePtr node)
{
	std::string_view local = localName(node);
	std::string_view pfx = prefix(node);
	if (pfx.empty())
	{
		return std::string(local);
	}
	std::string out;
	out.reserve(pfx.size() + 1 + local.size());
	out.append(pfx);
	out.push_back(':');
	out.append(local);
	return out;
}

[[nodiscard]] inline std::string_view textData(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->content == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(node->content);
}

[[nodiscard]] inline std::string nodeContent(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	xmlChar *content = xmlNodeGetContent(node);
	if (content == nullptr)
	{
		return {};
	}
	std::string result(reinterpret_cast<const char *>(content));
	xmlFree(content);
	return result;
}

[[nodiscard]] inline std::optional<std::string> getAttribute(NativeNodePtr node, std::string_view key)
{
	if (node == nullptr)
	{
		return std::nullopt;
	}
	std::string keyStr(key);
	xmlChar *txt = xmlGetProp(node, reinterpret_cast<const xmlChar *>(keyStr.c_str()));
	if (txt != nullptr)
	{
		std::string value(reinterpret_cast<const char *>(txt));
		xmlFree(txt);
		return value;
	}
	return std::nullopt;
}

[[nodiscard]] inline bool hasAttribute(NativeNodePtr node, std::string_view key) noexcept
{
	if (node == nullptr || node->type != XML_ELEMENT_NODE)
	{
		return false;
	}
	std::string keyStr(key);
	return xmlHasProp(node, reinterpret_cast<const xmlChar *>(keyStr.c_str())) != nullptr;
}

[[nodiscard]] inline NativeAttrPtr firstAttr(NativeNodePtr node) noexcept
{
	return (node != nullptr && node->type == XML_ELEMENT_NODE) ? node->properties : nullptr;
}

[[nodiscard]] inline NativeAttrPtr nextAttr(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? attr->next : nullptr;
}

[[nodiscard]] inline std::string_view attrLocalName(NativeAttrPtr attr) noexcept
{
	if (attr == nullptr || attr->name == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(attr->name);
}

[[nodiscard]] inline std::string_view attrPrefix(NativeAttrPtr attr) noexcept
{
	if (attr == nullptr || attr->ns == nullptr || attr->ns->prefix == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(attr->ns->prefix);
}

[[nodiscard]] inline std::string_view attrNamespaceUri(NativeAttrPtr attr) noexcept
{
	if (attr == nullptr || attr->ns == nullptr || attr->ns->href == nullptr)
	{
		return {};
	}
	return reinterpret_cast<const char *>(attr->ns->href);
}

[[nodiscard]] inline std::string attrValue(NativeAttrPtr attr, NativeDocPtr doc)
{
	if (attr == nullptr)
	{
		return {};
	}
	xmlChar *txt = xmlNodeListGetString(doc, attr->children, 1);
	if (txt == nullptr)
	{
		return {};
	}
	std::string value(reinterpret_cast<const char *>(txt));
	xmlFree(txt);
	return value;
}

[[nodiscard]] inline NativeNodePtr attrParent(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? attr->parent : nullptr;
}

namespace detail
{
[[nodiscard]] inline std::string serializeNodes(xmlNodePtr first, bool singleOnly, bool isHtml)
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
} // namespace detail

[[nodiscard]] inline std::string outerHtml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return detail::serializeNodes(node, true, isHtmlDoc(node->doc));
}

[[nodiscard]] inline std::string innerHtml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return detail::serializeNodes(node->children, false, isHtmlDoc(node->doc));
}

[[nodiscard]] inline std::string outerXml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return detail::serializeNodes(node, true, false);
}

[[nodiscard]] inline std::string innerXml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return detail::serializeNodes(node->children, false, false);
}

} // namespace dom
} // namespace lxq
