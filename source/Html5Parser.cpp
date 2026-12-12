#include "Html5Parser.h"

#ifdef LXQ_HAS_HTML5

#include <lexbor/dom/dom.h>
#include <lexbor/html/html.h>
#include <lexbor/ns/ns.h>
#include <lexbor/tag/tag.h>
#include <libxml/HTMLtree.h>

#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace lxml2
{
namespace
{
constexpr std::size_t kMaxFileBytes = 256u * 1024u * 1024u; // 256 MiB safety cap

struct LxbDocDeleter
{
	void operator()(lxb_html_document_t *doc) const noexcept
	{
		if (doc != nullptr)
		{
			lxb_html_document_destroy(doc);
		}
	}
};

struct XmlDocDeleter
{
	void operator()(xmlDocPtr doc) const noexcept
	{
		if (doc != nullptr)
		{
			xmlFreeDoc(doc);
		}
	}
};

const char *foreignNamespaceHref(lxb_ns_id_t nsId) noexcept
{
	switch (nsId)
	{
	case LXB_NS_SVG:
		return "http://www.w3.org/2000/svg";
	case LXB_NS_MATH:
		return "http://www.w3.org/1998/Math/MathML";
	default:
		return nullptr;
	}
}

void attachAttributes(xmlNodePtr xmlElem, lxb_dom_element_t *lxbElem)
{
	for (lxb_dom_attr_t *attr = lxb_dom_element_first_attribute(lxbElem);
		 attr != nullptr;
		 attr = lxb_dom_element_next_attribute(attr))
	{
		size_t nameLen = 0;
		const lxb_char_t *namePtr = lxb_dom_attr_qualified_name(attr, &nameLen);
		if (namePtr == nullptr || nameLen == 0)
		{
			continue;
		}
		const std::string name(reinterpret_cast<const char *>(namePtr), nameLen);

		size_t valLen = 0;
		const lxb_char_t *valPtr = lxb_dom_attr_value(attr, &valLen);
		const std::string value = (valPtr != nullptr && valLen > 0)
									  ? std::string(reinterpret_cast<const char *>(valPtr), valLen)
									  : std::string();

		xmlNewProp(xmlElem, reinterpret_cast<const xmlChar *>(name.c_str()),
		           reinterpret_cast<const xmlChar *>(value.c_str()));
	}
}

xmlNodePtr convertSingleNode(xmlDocPtr xmlDoc, xmlNodePtr xmlParent, lxb_dom_node_t *lxbNode)
{
	switch (lxbNode->type)
	{
	case LXB_DOM_NODE_TYPE_ELEMENT:
	{
		lxb_dom_element_t *el = lxb_dom_interface_element(lxbNode);
		size_t nameLen = 0;
		const lxb_char_t *namePtr = lxb_dom_element_qualified_name(el, &nameLen);
		if (namePtr == nullptr || nameLen == 0)
		{
			return nullptr;
		}
		const std::string name(reinterpret_cast<const char *>(namePtr), nameLen);
		xmlNodePtr xmlElem = xmlNewDocNode(xmlDoc, nullptr, reinterpret_cast<const xmlChar *>(name.c_str()), nullptr);
		if (xmlElem == nullptr)
		{
			return nullptr;
		}

		if (xmlAddChild(xmlParent, xmlElem) == nullptr)
		{
			xmlFreeNode(xmlElem);
			return nullptr;
		}

		if (const char *nsHref = foreignNamespaceHref(lxbNode->ns))
		{
			xmlNsPtr ns = xmlSearchNsByHref(xmlDoc, xmlParent, reinterpret_cast<const xmlChar *>(nsHref));
			if (ns == nullptr)
			{
				ns = xmlNewNs(xmlElem, reinterpret_cast<const xmlChar *>(nsHref), nullptr);
			}
			if (ns != nullptr)
			{
				xmlSetNs(xmlElem, ns);
			}
		}

		attachAttributes(xmlElem, el);
		return xmlElem;
	}
	case LXB_DOM_NODE_TYPE_TEXT:
	{
		lxb_dom_character_data_t *cdata = lxb_dom_interface_character_data(lxbNode);
		if (cdata->data.length > static_cast<size_t>(std::numeric_limits<int>::max()))
		{
			return nullptr;
		}
		xmlNodePtr textNode = xmlNewDocTextLen(
			xmlDoc, cdata->data.data != nullptr ? cdata->data.data : reinterpret_cast<const xmlChar *>(""),
			static_cast<int>(cdata->data.length));
		if (textNode != nullptr && xmlAddChild(xmlParent, textNode) == nullptr)
		{
			xmlFreeNode(textNode);
			return nullptr;
		}
		return nullptr;
	}
	case LXB_DOM_NODE_TYPE_CDATA_SECTION:
	{
		lxb_dom_character_data_t *cdata = lxb_dom_interface_character_data(lxbNode);
		if (cdata->data.length > static_cast<size_t>(std::numeric_limits<int>::max()))
		{
			return nullptr;
		}
		xmlNodePtr cdataNode = xmlNewCDataBlock(
			xmlDoc, cdata->data.data != nullptr ? cdata->data.data : reinterpret_cast<const xmlChar *>(""),
			static_cast<int>(cdata->data.length));
		if (cdataNode != nullptr && xmlAddChild(xmlParent, cdataNode) == nullptr)
		{
			xmlFreeNode(cdataNode);
			return nullptr;
		}
		return nullptr;
	}
	case LXB_DOM_NODE_TYPE_COMMENT:
	{
		lxb_dom_character_data_t *cdata = lxb_dom_interface_character_data(lxbNode);
		const std::string comment = (cdata->data.data != nullptr && cdata->data.length > 0)
										? std::string(reinterpret_cast<const char *>(cdata->data.data), cdata->data.length)
										: std::string();
		xmlNodePtr commentNode = xmlNewDocComment(xmlDoc, reinterpret_cast<const xmlChar *>(comment.c_str()));
		if (commentNode != nullptr && xmlAddChild(xmlParent, commentNode) == nullptr)
		{
			xmlFreeNode(commentNode);
			return nullptr;
		}
		return nullptr;
	}
	case LXB_DOM_NODE_TYPE_DOCUMENT_TYPE:
	{
		lxb_dom_document_type_t *dt = lxb_dom_interface_document_type(lxbNode);
		size_t nameLen = 0;
		const lxb_char_t *namePtr = lxb_dom_document_type_name(dt, &nameLen);
		const std::string dtName = (namePtr != nullptr && nameLen > 0)
									   ? std::string(reinterpret_cast<const char *>(namePtr), nameLen)
									   : std::string("html");

		size_t pubLen = 0;
		const lxb_char_t *pubPtr = lxb_dom_document_type_public_id(dt, &pubLen);
		const std::string pubId = (pubPtr != nullptr && pubLen > 0)
									  ? std::string(reinterpret_cast<const char *>(pubPtr), pubLen)
									  : std::string();

		size_t sysLen = 0;
		const lxb_char_t *sysPtr = lxb_dom_document_type_system_id(dt, &sysLen);
		const std::string sysId = (sysPtr != nullptr && sysLen > 0)
									  ? std::string(reinterpret_cast<const char *>(sysPtr), sysLen)
									  : std::string();

		xmlCreateIntSubset(xmlDoc, reinterpret_cast<const xmlChar *>(dtName.c_str()),
			               pubId.empty() ? nullptr : reinterpret_cast<const xmlChar *>(pubId.c_str()),
			               sysId.empty() ? nullptr : reinterpret_cast<const xmlChar *>(sysId.c_str()));
		return nullptr;
	}
	default:
		return nullptr;
	}
}

struct ConvertFrame
{
	lxb_dom_node_t *lxbChild;
	xmlNodePtr xmlParent;
};

void convertChildrenIteratively(xmlDocPtr xmlDoc, xmlNodePtr rootXmlParent, lxb_dom_node_t *firstChild)
{
	std::vector<ConvertFrame> stack;
	stack.push_back({firstChild, rootXmlParent});

	while (!stack.empty())
	{
		ConvertFrame frame = stack.back();
		stack.pop_back();

		for (lxb_dom_node_t *cur = frame.lxbChild; cur != nullptr; cur = cur->next)
		{
			xmlNodePtr created = convertSingleNode(xmlDoc, frame.xmlParent, cur);
			if (created == nullptr)
			{
				continue;
			}

			if (cur->type == LXB_DOM_NODE_TYPE_ELEMENT &&
				cur->local_name == LXB_TAG_TEMPLATE &&
				cur->ns == LXB_NS_HTML)
			{
				lxb_html_template_element_t *tmpl = lxb_html_interface_template(cur);
				if (tmpl != nullptr && tmpl->content != nullptr)
				{
					lxb_dom_node_t *fragNode = lxb_dom_interface_node(tmpl->content);
					if (fragNode->first_child != nullptr)
					{
						xmlNodePtr xmlFrag = xmlNewDocFragment(xmlDoc);
						if (xmlFrag != nullptr && xmlAddChild(created, xmlFrag) != nullptr)
						{
							stack.push_back({fragNode->first_child, xmlFrag});
						}
						else if (xmlFrag != nullptr)
						{
							xmlFreeNode(xmlFrag);
						}
					}
				}
			}

			if (cur->first_child != nullptr)
			{
				stack.push_back({cur->first_child, created});
			}
		}
	}
}
} // namespace

xmlDocPtr parseHtml5MemoryToXmlDoc(std::string_view input)
{
	if (input.empty())
	{
		return nullptr;
	}

	std::unique_ptr<lxb_html_document_t, LxbDocDeleter> lxbDoc(lxb_html_document_create());
	if (!lxbDoc)
	{
		return nullptr;
	}

	const lxb_status_t status = lxb_html_document_parse(
		lxbDoc.get(),
		reinterpret_cast<const lxb_char_t *>(input.data()),
		input.size());
	if (status != LXB_STATUS_OK)
	{
		return nullptr;
	}

	std::unique_ptr<xmlDoc, XmlDocDeleter> xmlDoc(htmlNewDoc(nullptr, nullptr));
	if (!xmlDoc)
	{
		return nullptr;
	}
	xmlDoc->type = XML_HTML_DOCUMENT_NODE;

	lxb_dom_node_t *lxbRoot = lxb_dom_interface_node(lxbDoc.get());
	if (lxbRoot != nullptr && lxbRoot->first_child != nullptr)
	{
		convertChildrenIteratively(xmlDoc.get(), reinterpret_cast<xmlNodePtr>(xmlDoc.get()), lxbRoot->first_child);
	}

	return xmlDoc.release();
}

xmlDocPtr parseHtml5FileToXmlDoc(std::string_view filename)
{
	const std::string path(filename);
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file.is_open())
	{
		return nullptr;
	}

	const std::ifstream::pos_type endPos = file.tellg();
	if (endPos <= 0 || static_cast<std::size_t>(endPos) > kMaxFileBytes)
	{
		return nullptr;
	}

	std::string contents(static_cast<std::size_t>(endPos), '\0');
	file.seekg(0, std::ios::beg);
	if (!file.read(contents.data(), static_cast<std::streamsize>(contents.size())))
	{
		return nullptr;
	}

	return parseHtml5MemoryToXmlDoc(contents);
}
} // namespace lxml2

#endif // LXQ_HAS_HTML5
