#pragma once

#include "Platform.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/val.h>
#endif

namespace lxq
{

struct BrowserDoc;

struct BrowserNode
{
	BrowserDoc *doc{nullptr};
	uint32_t id{0};
	uint32_t parent_idx{0};
	uint32_t first_child_idx{0};
	uint32_t last_child_idx{0};
	uint32_t next_sibling_idx{0};
	uint32_t prev_sibling_idx{0};
	uint32_t first_attr_idx{0};
	uint32_t attr_count{0};
	uint32_t name_off{0};
	uint32_t name_len{0};
	uint32_t prefix_off{0};
	uint32_t prefix_len{0};
	uint32_t ns_uri_off{0};
	uint32_t ns_uri_len{0};
	uint32_t text_off{0};
	uint32_t text_len{0};
	NodeType type{NodeType::Unknown};
	uint16_t flags{0};
};

struct BrowserAttr
{
	BrowserDoc *doc{nullptr};
	uint32_t owner_idx{0};
	uint32_t next_attr_idx{0};
	uint32_t name_off{0};
	uint32_t name_len{0};
	uint32_t prefix_off{0};
	uint32_t prefix_len{0};
	uint32_t ns_uri_off{0};
	uint32_t ns_uri_len{0};
	uint32_t value_off{0};
	uint32_t value_len{0};
};

namespace browser
{

inline constexpr uint32_t kMaxNodes = 2000000u;
inline constexpr uint32_t kMaxAttrs = 8000000u;
inline constexpr uint32_t kMaxStringBytes = 256u * 1024u * 1024u;
inline constexpr uint32_t kMaxDepth = 4096u;
inline constexpr uint16_t kNodeFlagBlank = 1u << 0;
inline constexpr uint16_t kNodeFlagLiveStateValid = 1u << 1;
inline constexpr uint16_t kNodeFlagChecked = 1u << 2;
inline constexpr uint16_t kNodeFlagSelected = 1u << 3;
inline constexpr uint16_t kNodeFlagIndeterminate = 1u << 4;
inline constexpr uint16_t kNodeFlagDisabled = 1u << 5;
inline constexpr uint16_t kNodeFlagReadOnly = 1u << 6;
inline constexpr uint16_t kNodeFlagHasValue = 1u << 7;
inline constexpr uint16_t kNodeFlagOpen = 1u << 8;

struct BrowserAttachOptions
{
	bool observe_mutations{true};
	bool pierce_shadow_dom{false};
	bool auto_sync{false};
};

struct PackedNode
{
	uint32_t type_and_flags{0};
	uint32_t parent_idx{0};
	uint32_t first_child_idx{0};
	uint32_t last_child_idx{0};
	uint32_t next_sibling_idx{0};
	uint32_t prev_sibling_idx{0};
	uint32_t first_attr_idx{0};
	uint32_t attr_count{0};
	uint32_t name_off{0};
	uint32_t name_len{0};
	uint32_t prefix_off{0};
	uint32_t prefix_len{0};
	uint32_t ns_uri_off{0};
	uint32_t ns_uri_len{0};
	uint32_t text_off{0};
	uint32_t text_len{0};
};

struct PackedAttr
{
	uint32_t owner_idx{0};
	uint32_t next_attr_idx{0};
	uint32_t name_off{0};
	uint32_t name_len{0};
	uint32_t prefix_off{0};
	uint32_t prefix_len{0};
	uint32_t ns_uri_off{0};
	uint32_t ns_uri_len{0};
	uint32_t value_off{0};
	uint32_t value_len{0};
};

struct SnapshotData
{
	bool is_html{true};
	uint32_t doc_node_idx{0};
	uint32_t root_node_idx{0};
	std::vector<PackedNode> nodes;
	std::vector<PackedAttr> attrs;
	std::vector<char> strings;
};

struct AttrSpec
{
	std::string_view prefix;
	std::string_view ns_uri;
	std::string_view name;
	std::string_view value;
};

class LXQ_API SnapshotBuilder
{
public:
	explicit SnapshotBuilder(bool is_html = true);

	uint32_t addNode(NodeType type, uint32_t parent_idx);
	uint32_t addElement(uint32_t parent_idx, std::string_view local_name,
	                    std::initializer_list<std::pair<std::string_view, std::string_view>> attrs = {});
	uint32_t addElementNs(uint32_t parent_idx, std::string_view local_name, std::string_view prefix,
	                      std::string_view ns_uri,
	                      std::initializer_list<std::pair<std::string_view, std::string_view>> attrs = {},
	                      std::initializer_list<AttrSpec> ns_attrs = {});
	uint32_t addText(uint32_t parent_idx, std::string_view text);
	uint32_t addCData(uint32_t parent_idx, std::string_view text);
	uint32_t addComment(uint32_t parent_idx, std::string_view text);
	uint32_t addProcessingInstruction(uint32_t parent_idx, std::string_view target, std::string_view data);

	void setDocNode(uint32_t idx) noexcept { data_.doc_node_idx = idx; }
	void setRootNode(uint32_t idx) noexcept { data_.root_node_idx = idx; }
	void setNodeFlags(uint32_t idx, uint16_t flags) noexcept;

	[[nodiscard]] SnapshotData build();

private:
	void appendNode(uint32_t parent_idx, uint32_t idx);
	void addAttributeInternal(uint32_t owner_idx, std::string_view prefix, std::string_view ns_uri,
	                          std::string_view name, std::string_view value);
	std::pair<uint32_t, uint32_t> internString(std::string_view sv);
	std::pair<uint32_t, uint32_t> appendString(std::string_view sv);

	SnapshotData data_;
	std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> interned_;
};

} // namespace browser

struct BrowserDoc
{
	std::vector<BrowserNode> nodes;
	std::vector<BrowserAttr> attrs;
	std::vector<char> strings;
	uint32_t doc_node_idx{0};
	uint32_t root_node_idx{0};
	uint32_t js_doc_id{0};
	uint8_t dirty_flag{0};
	bool is_html{true};
	bool auto_sync{false};
	bool pierce_shadow_dom{false};

	[[nodiscard]] bool loadFromPacked(browser::SnapshotData &&snapshot) noexcept;
};

using NativeNodePtr = BrowserNode *;
using NativeDocPtr = BrowserDoc *;
using NativeAttrPtr = BrowserAttr *;

namespace browser
{

[[nodiscard]] LXQ_API NativeDocPtr createFromSnapshot(SnapshotData &&snapshot) noexcept;
[[nodiscard]] LXQ_API bool isStale(NativeDocPtr doc) noexcept;
LXQ_API void markStale(NativeDocPtr doc) noexcept;
LXQ_API bool sync(NativeDocPtr doc) noexcept;
LXQ_API void setAutoSync(NativeDocPtr doc, bool enabled) noexcept;
[[nodiscard]] LXQ_API bool autoSync(NativeDocPtr doc) noexcept;

#ifdef __EMSCRIPTEN__
[[nodiscard]] LXQ_API NativeDocPtr attachDom(emscripten::val dom_node, bool observe_mutations = true);
[[nodiscard]] LXQ_API NativeDocPtr attachDom(emscripten::val dom_node, const BrowserAttachOptions &opts);
[[nodiscard]] LXQ_API emscripten::val getNodeVal(NativeNodePtr node);
[[nodiscard]] LXQ_API emscripten::val getDocVal(NativeDocPtr doc);
#endif

} // namespace browser

namespace dom
{

namespace detail
{
[[nodiscard]] inline NativeNodePtr nodeAt(const BrowserDoc *doc, uint32_t idx) noexcept
{
	if (doc == nullptr || idx == 0 || idx >= doc->nodes.size())
	{
		return nullptr;
	}
	return const_cast<NativeNodePtr>(&doc->nodes[idx]);
}

[[nodiscard]] inline NativeAttrPtr attrAt(const BrowserDoc *doc, uint32_t idx) noexcept
{
	if (doc == nullptr || idx == 0 || idx >= doc->attrs.size())
	{
		return nullptr;
	}
	return const_cast<NativeAttrPtr>(&doc->attrs[idx]);
}

[[nodiscard]] inline std::string_view slice(const BrowserDoc *doc, uint32_t off, uint32_t len) noexcept
{
	if (doc == nullptr || len == 0 || off > doc->strings.size() || len > doc->strings.size() - off)
	{
		return {};
	}
	return std::string_view(doc->strings.data() + off, len);
}
} // namespace detail

inline void ensureInit() noexcept
{
}

[[nodiscard]] inline NativeDocPtr parseHtmlFile(std::string_view /*filename*/) noexcept
{
	return nullptr;
}

[[nodiscard]] LXQ_API NativeDocPtr parseHtmlMemory(std::string_view input) noexcept;

[[nodiscard]] inline NativeDocPtr parseXmlFile(std::string_view /*filename*/) noexcept
{
	return nullptr;
}

[[nodiscard]] LXQ_API NativeDocPtr parseXmlMemory(std::string_view input) noexcept;

LXQ_API void freeDoc(NativeDocPtr doc) noexcept;

[[nodiscard]] inline NativeNodePtr docRoot(NativeDocPtr doc) noexcept
{
	return doc != nullptr ? detail::nodeAt(doc, doc->root_node_idx) : nullptr;
}

[[nodiscard]] inline NativeNodePtr docAsNode(NativeDocPtr doc) noexcept
{
	return doc != nullptr ? detail::nodeAt(doc, doc->doc_node_idx) : nullptr;
}

[[nodiscard]] inline NativeDocPtr ownerDoc(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->doc : nullptr;
}

[[nodiscard]] inline NodeType nodeType(NativeNodePtr node) noexcept
{
	return node != nullptr ? node->type : NodeType::Unknown;
}

[[nodiscard]] inline bool isHtmlDoc(NativeDocPtr doc) noexcept
{
	return doc != nullptr && doc->is_html;
}

[[nodiscard]] inline bool isBlankNode(NativeNodePtr node) noexcept
{
	return node != nullptr && (node->flags & browser::kNodeFlagBlank) != 0;
}

namespace detail
{
[[nodiscard]] inline std::optional<bool> liveFlag(NativeNodePtr node, uint16_t flag) noexcept
{
	if (node == nullptr || (node->flags & browser::kNodeFlagLiveStateValid) == 0)
	{
		return std::nullopt;
	}
	return (node->flags & flag) != 0;
}
} // namespace detail

[[nodiscard]] inline std::optional<bool> liveChecked(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagChecked);
}

[[nodiscard]] inline std::optional<bool> liveSelected(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagSelected);
}

[[nodiscard]] inline std::optional<bool> liveIndeterminate(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagIndeterminate);
}

[[nodiscard]] inline std::optional<bool> liveDisabled(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagDisabled);
}

[[nodiscard]] inline std::optional<bool> liveReadOnly(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagReadOnly);
}

[[nodiscard]] inline std::optional<bool> liveHasValue(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagHasValue);
}

[[nodiscard]] inline std::optional<bool> liveOpen(NativeNodePtr node) noexcept
{
	return detail::liveFlag(node, browser::kNodeFlagOpen);
}

[[nodiscard]] LXQ_API bool matchesDynamicPseudo(NativeNodePtr node, std::string_view pseudo) noexcept;

[[nodiscard]] inline NativeNodePtr parent(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::nodeAt(node->doc, node->parent_idx) : nullptr;
}

[[nodiscard]] inline NativeNodePtr firstChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::nodeAt(node->doc, node->first_child_idx) : nullptr;
}

[[nodiscard]] inline NativeNodePtr lastChild(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::nodeAt(node->doc, node->last_child_idx) : nullptr;
}

[[nodiscard]] inline NativeNodePtr nextSibling(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::nodeAt(node->doc, node->next_sibling_idx) : nullptr;
}

[[nodiscard]] inline NativeNodePtr prevSibling(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::nodeAt(node->doc, node->prev_sibling_idx) : nullptr;
}

[[nodiscard]] inline std::string_view localName(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::slice(node->doc, node->name_off, node->name_len) : std::string_view{};
}

[[nodiscard]] inline std::string_view prefix(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::slice(node->doc, node->prefix_off, node->prefix_len) : std::string_view{};
}

[[nodiscard]] inline std::string_view namespaceUri(NativeNodePtr node) noexcept
{
	return node != nullptr ? detail::slice(node->doc, node->ns_uri_off, node->ns_uri_len) : std::string_view{};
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
	return node != nullptr ? detail::slice(node->doc, node->text_off, node->text_len) : std::string_view{};
}

[[nodiscard]] LXQ_API std::string nodeContent(NativeNodePtr node);

[[nodiscard]] inline NativeAttrPtr firstAttr(NativeNodePtr node) noexcept
{
	if (node == nullptr || node->type != NodeType::Element)
	{
		return nullptr;
	}
	return detail::attrAt(node->doc, node->first_attr_idx);
}

[[nodiscard]] inline NativeAttrPtr nextAttr(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? detail::attrAt(attr->doc, attr->next_attr_idx) : nullptr;
}

[[nodiscard]] inline std::string_view attrLocalName(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? detail::slice(attr->doc, attr->name_off, attr->name_len) : std::string_view{};
}

[[nodiscard]] inline std::string_view attrPrefix(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? detail::slice(attr->doc, attr->prefix_off, attr->prefix_len) : std::string_view{};
}

[[nodiscard]] inline std::string_view attrNamespaceUri(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? detail::slice(attr->doc, attr->ns_uri_off, attr->ns_uri_len) : std::string_view{};
}

[[nodiscard]] inline std::string attrValue(NativeAttrPtr attr, NativeDocPtr /*doc*/)
{
	if (attr == nullptr)
	{
		return {};
	}
	return std::string(detail::slice(attr->doc, attr->value_off, attr->value_len));
}

[[nodiscard]] inline NativeNodePtr attrParent(NativeAttrPtr attr) noexcept
{
	return attr != nullptr ? detail::nodeAt(attr->doc, attr->owner_idx) : nullptr;
}

[[nodiscard]] inline std::optional<std::string> getAttribute(NativeNodePtr node, std::string_view key)
{
	if (node == nullptr || node->type != NodeType::Element || key.empty())
	{
		return std::nullopt;
	}
	for (NativeAttrPtr a = firstAttr(node); a != nullptr; a = nextAttr(a))
	{
		if (attrLocalName(a) == key)
		{
			return std::string(detail::slice(a->doc, a->value_off, a->value_len));
		}
	}
	return std::nullopt;
}

[[nodiscard]] inline bool hasAttribute(NativeNodePtr node, std::string_view key) noexcept
{
	if (node == nullptr || node->type != NodeType::Element || key.empty())
	{
		return false;
	}
	for (NativeAttrPtr a = firstAttr(node); a != nullptr; a = nextAttr(a))
	{
		if (attrLocalName(a) == key)
		{
			return true;
		}
	}
	return false;
}

[[nodiscard]] LXQ_API std::string outerHtml(NativeNodePtr node);
[[nodiscard]] LXQ_API std::string innerHtml(NativeNodePtr node);
[[nodiscard]] LXQ_API std::string outerXml(NativeNodePtr node);
[[nodiscard]] LXQ_API std::string innerXml(NativeNodePtr node);

} // namespace dom
} // namespace lxq
