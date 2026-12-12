#pragma once

#include <lexbor/dom/dom.h>
#include <lexbor/html/html.h>
#include <lexbor/ns/ns.h>
#include <lexbor/tag/tag.h>

#include <cctype>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace lxq
{
using NativeNodePtr = lxb_dom_node_t *;
using NativeDocPtr = lxb_html_document_t *;
using NativeAttrPtr = lxb_dom_attr_t *;

namespace dom
{

inline void ensureInit() noexcept {}

[[nodiscard]] inline NativeDocPtr parseHtmlMemory(std::string_view input) noexcept
{
	if (input.empty())
	{
		return nullptr;
	}
	lxb_html_document_t *doc = lxb_html_document_create();
	if (doc == nullptr)
	{
		return nullptr;
	}
	const lxb_status_t status = lxb_html_document_parse(
		doc,
		reinterpret_cast<const lxb_char_t *>(input.data()),
		input.size());
	if (status != LXB_STATUS_OK)
	{
		lxb_html_document_destroy(doc);
		return nullptr;
	}
	return doc;
}

[[nodiscard]] inline NativeDocPtr parseHtmlFile(std::string_view filename) noexcept
{
	constexpr std::size_t kMaxFileBytes = 256u * 1024u * 1024u;
	std::string path(filename);
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file.is_open())
	{
		return nullptr;
	}
	const std::ifstream::pos_type endPos = file.tellg();
	if (endPos <= 0)
	{
		return nullptr;
	}
	const auto fileSize = static_cast<std::size_t>(endPos);
	if (fileSize > kMaxFileBytes)
	{
		return nullptr;
	}
	file.seekg(0, std::ios::beg);
	std::string buffer(fileSize, '\0');
	if (!file.read(buffer.data(), static_cast<std::streamsize>(fileSize)))
	{
		return nullptr;
	}
	return parseHtmlMemory(buffer);
}

[[nodiscard]] inline NativeDocPtr parseXmlFile(std::string_view /*filename*/) noexcept
{
	return nullptr;
}

[[nodiscard]] inline NativeDocPtr parseXmlMemory(std::string_view /*input*/) noexcept
{
	return nullptr;
}

inline void freeDoc(NativeDocPtr doc) noexcept
{
	if (doc != nullptr)
	{
		lxb_html_document_destroy(doc);
	}
}

[[nodiscard]] inline NativeNodePtr docRoot(NativeDocPtr doc) noexcept
{
	if (doc == nullptr)
	{
		return nullptr;
	}
	lxb_dom_element_t *el = lxb_dom_document_element(&doc->dom_document);
	return el != nullptr ? lxb_dom_interface_node(el) : nullptr;
}

[[nodiscard]] inline NativeNodePtr docAsNode(NativeDocPtr doc) noexcept
{
	return doc != nullptr ? lxb_dom_interface_node(doc) : nullptr;
}

[[nodiscard]] inline NativeDocPtr ownerDoc(NativeNodePtr node) noexcept
{
	if (node == nullptr)
	{
		return nullptr;
	}
	if (node->type == LXB_DOM_NODE_TYPE_DOCUMENT)
	{
		return reinterpret_cast<NativeDocPtr>(node);
	}
	return node->owner_document != nullptr ? reinterpret_cast<NativeDocPtr>(node->owner_document) : nullptr;
}

[[nodiscard]] inline NodeType nodeType(NativeNodePtr node) noexcept
{
	if (node == nullptr)
	{
		return NodeType::Unknown;
	}
	switch (node->type)
	{
	case LXB_DOM_NODE_TYPE_ELEMENT:
		return NodeType::Element;
	case LXB_DOM_NODE_TYPE_ATTRIBUTE:
		return NodeType::Attribute;
	case LXB_DOM_NODE_TYPE_TEXT:
		return NodeType::Text;
	case LXB_DOM_NODE_TYPE_CDATA_SECTION:
		return NodeType::CData;
	case LXB_DOM_NODE_TYPE_COMMENT:
		return NodeType::Comment;
	case LXB_DOM_NODE_TYPE_DOCUMENT:
		return NodeType::HtmlDocument;
	case LXB_DOM_NODE_TYPE_DOCUMENT_TYPE:
		return NodeType::DocumentType;
	case LXB_DOM_NODE_TYPE_PROCESSING_INSTRUCTION:
		return NodeType::ProcessingInstruction;
	default:
		return NodeType::Unknown;
	}
}

[[nodiscard]] inline bool isHtmlDoc(NativeDocPtr doc) noexcept
{
	return doc != nullptr;
}

[[nodiscard]] inline bool isBlankNode(NativeNodePtr node) noexcept
{
	if (node == nullptr)
	{
		return false;
	}
	if (node->type != LXB_DOM_NODE_TYPE_TEXT && node->type != LXB_DOM_NODE_TYPE_CDATA_SECTION)
	{
		return false;
	}
	const lxb_dom_character_data_t *cd = lxb_dom_interface_character_data(node);
	for (size_t i = 0; i < cd->data.length; ++i)
	{
		const unsigned char c = static_cast<unsigned char>(cd->data.data[i]);
		if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
		{
			return false;
		}
	}
	return true;
}

[[nodiscard]] inline NativeNodePtr parent(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->parent : nullptr;
}

[[nodiscard]] inline NativeNodePtr firstChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->first_child : nullptr;
}

[[nodiscard]] inline NativeNodePtr lastChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->last_child : nullptr;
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
	if (node == nullptr)
	{
		return {};
	}
	if (node->type == LXB_DOM_NODE_TYPE_ELEMENT)
	{
		size_t len = 0;
		const lxb_char_t *name = lxb_dom_element_local_name(lxb_dom_interface_element(node), &len);
		return (name != nullptr && len > 0) ? std::string_view(reinterpret_cast<const char *>(name), len) : std::string_view{};
	}
	if (node->type == LXB_DOM_NODE_TYPE_PROCESSING_INSTRUCTION)
	{
		const lxb_dom_processing_instruction_t *pi = lxb_dom_interface_processing_instruction(node);
		return (pi->target.data != nullptr && pi->target.length > 0)
				   ? std::string_view(reinterpret_cast<const char *>(pi->target.data), pi->target.length)
				   : std::string_view{};
	}
	return {};
}

[[nodiscard]] inline std::string_view prefix(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT)
	{
		return {};
	}
	size_t len = 0;
	const lxb_char_t *pfx = lxb_dom_element_prefix(lxb_dom_interface_element(node), &len);
	return (pfx != nullptr && len > 0) ? std::string_view(reinterpret_cast<const char *>(pfx), len) : std::string_view{};
}

[[nodiscard]] inline std::string_view namespaceUri(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT)
	{
		return {};
	}
	switch (node->ns)
	{
	case LXB_NS_HTML:
		return "http://www.w3.org/1999/xhtml";
	case LXB_NS_SVG:
		return "http://www.w3.org/2000/svg";
	case LXB_NS_MATH:
		return "http://www.w3.org/1998/Math/MathML";
	case LXB_NS_XML:
		return "http://www.w3.org/XML/1998/namespace";
	case LXB_NS_XMLNS:
		return "http://www.w3.org/2000/xmlns/";
	default:
		return {};
	}
}

[[nodiscard]] inline std::string qualifiedName(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	if (node->type == LXB_DOM_NODE_TYPE_ELEMENT)
	{
		size_t len = 0;
		const lxb_char_t *qn = lxb_dom_element_qualified_name(lxb_dom_interface_element(node), &len);
		return (qn != nullptr && len > 0) ? std::string(reinterpret_cast<const char *>(qn), len) : std::string{};
	}
	return std::string(localName(node));
}

[[nodiscard]] inline std::string_view textData(NativeNodePtr node) noexcept
{
	if (node == nullptr)
	{
		return {};
	}
	if (node->type == LXB_DOM_NODE_TYPE_TEXT ||
		node->type == LXB_DOM_NODE_TYPE_CDATA_SECTION ||
		node->type == LXB_DOM_NODE_TYPE_COMMENT ||
		node->type == LXB_DOM_NODE_TYPE_PROCESSING_INSTRUCTION)
	{
		const lxb_dom_character_data_t *cd = lxb_dom_interface_character_data(node);
		return (cd->data.data != nullptr && cd->data.length > 0)
				   ? std::string_view(reinterpret_cast<const char *>(cd->data.data), cd->data.length)
				   : std::string_view{};
	}
	return {};
}

[[nodiscard]] inline std::string nodeContent(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	if (node->type == LXB_DOM_NODE_TYPE_DOCUMENT)
	{
		std::string out;
		for (NativeNodePtr child = firstChild(node); child != nullptr; child = nextSibling(child))
		{
			if (child->type == LXB_DOM_NODE_TYPE_ELEMENT)
			{
				out.append(nodeContent(child));
			}
			else if (child->type == LXB_DOM_NODE_TYPE_TEXT || child->type == LXB_DOM_NODE_TYPE_CDATA_SECTION)
			{
				out.append(textData(child));
			}
		}
		return out;
	}
	if (node->type == LXB_DOM_NODE_TYPE_CDATA_SECTION)
	{
		return std::string(textData(node));
	}
	size_t len = 0;
	lxb_char_t *txt = lxb_dom_node_text_content(node, &len);
	if (txt == nullptr)
	{
		return {};
	}
	std::string out(reinterpret_cast<const char *>(txt), len);
	lxb_dom_document_destroy_text(node->owner_document, txt);
	return out;
}

[[nodiscard]] inline std::optional<std::string> getAttribute(NativeNodePtr node, std::string_view key)
{
	if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT)
	{
		return std::nullopt;
	}
	lxb_dom_attr_t *attr = lxb_dom_element_attr_by_name(
		lxb_dom_interface_element(node),
		reinterpret_cast<const lxb_char_t *>(key.data()),
		key.size());
	if (attr == nullptr)
	{
		return std::nullopt;
	}
	size_t valLen = 0;
	const lxb_char_t *attrVal = lxb_dom_attr_value(attr, &valLen);
	return (attrVal != nullptr && valLen > 0) ? std::string(reinterpret_cast<const char *>(attrVal), valLen)
	                                          : std::string{};
}

[[nodiscard]] inline bool hasAttribute(NativeNodePtr node, std::string_view key) noexcept
{
	if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT)
	{
		return false;
	}
	return lxb_dom_element_has_attribute(
		lxb_dom_interface_element(node),
		reinterpret_cast<const lxb_char_t *>(key.data()),
		key.size());
}

[[nodiscard]] inline NativeAttrPtr firstAttr(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT)
	{
		return nullptr;
	}
	return lxb_dom_element_first_attribute(lxb_dom_interface_element(node));
}

[[nodiscard]] inline NativeAttrPtr nextAttr(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? lxb_dom_element_next_attribute(attr) : nullptr;
}

[[nodiscard]] inline std::string_view attrLocalName(NativeAttrPtr attr) noexcept
{
	if (attr == nullptr)
	{
		return {};
	}
	size_t len = 0;
	const lxb_char_t *name = lxb_dom_attr_local_name(attr, &len);
	return (name != nullptr && len > 0) ? std::string_view(reinterpret_cast<const char *>(name), len) : std::string_view{};
}

[[nodiscard]] inline std::string_view attrPrefix(NativeAttrPtr /*attr*/) noexcept
{
	return {};
}

[[nodiscard]] inline std::string_view attrNamespaceUri(NativeAttrPtr /*attr*/) noexcept
{
	return {};
}

[[nodiscard]] inline std::string attrValue(NativeAttrPtr attr, NativeDocPtr /*doc*/)
{
	if (attr == nullptr)
	{
		return {};
	}
	size_t len = 0;
	const lxb_char_t *attrVal = lxb_dom_attr_value(attr, &len);
	return (attrVal != nullptr && len > 0) ? std::string(reinterpret_cast<const char *>(attrVal), len) : std::string{};
}

[[nodiscard]] inline NativeNodePtr attrParent(NativeAttrPtr attr) noexcept
{
	return (attr != nullptr && attr->owner != nullptr) ? lxb_dom_interface_node(attr->owner) : nullptr;
}

namespace detail
{
inline lxb_status_t serializeAppendCb(const lxb_char_t *data, size_t len, void *ctx)
{
	if (data != nullptr && len > 0)
	{
		static_cast<std::string *>(ctx)->append(reinterpret_cast<const char *>(data), len);
	}
	return LXB_STATUS_OK;
}
} // namespace detail

[[nodiscard]] inline std::string outerHtml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	std::string out;
	lxb_html_serialize_tree_cb(node, detail::serializeAppendCb, &out);
	return out;
}

[[nodiscard]] inline std::string innerHtml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	std::string out;
	lxb_html_serialize_deep_cb(node, detail::serializeAppendCb, &out);
	return out;
}

[[nodiscard]] inline std::string outerXml(NativeNodePtr node)
{
	return outerHtml(node);
}

[[nodiscard]] inline std::string innerXml(NativeNodePtr node)
{
	return innerHtml(node);
}

} // namespace dom
} // namespace lxq
