#include "DomBackend.h"
#include "Exceptions.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/val.h>
#endif

namespace lxq
{

namespace
{

constexpr uint32_t kTypeMask = 0xFFu;
constexpr uint32_t kFlagBlankBit = 1u << 8u;

[[nodiscard]] constexpr bool isAsciiSpaceChar(char ch) noexcept
{
	return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

[[nodiscard]] bool isAllAsciiSpace(std::string_view sv) noexcept
{
	for (const char ch : sv)
	{
		if (!isAsciiSpaceChar(ch))
		{
			return false;
		}
	}
	return true;
}

[[nodiscard]] constexpr bool sliceInBounds(uint32_t off, uint32_t len, size_t strSize) noexcept
{
	return static_cast<size_t>(off) <= strSize && static_cast<size_t>(len) <= strSize - static_cast<size_t>(off);
}

[[nodiscard]] constexpr bool isValidNodeTypeRaw(uint32_t raw) noexcept
{
	return raw <= static_cast<uint32_t>(NodeType::Unknown);
}

[[nodiscard]] bool validateNodeLinks(const std::vector<browser::PackedNode> &nodes, size_t attrCount, size_t strSize)
{
	const size_t n = nodes.size();
	for (size_t i = 1; i < n; ++i)
	{
		const auto &pn = nodes[i];
		if (!isValidNodeTypeRaw(pn.type_and_flags & kTypeMask))
		{
			return false;
		}
		if (pn.parent_idx >= n || pn.first_child_idx >= n || pn.last_child_idx >= n || pn.next_sibling_idx >= n ||
		    pn.prev_sibling_idx >= n || pn.first_attr_idx >= attrCount)
		{
			return false;
		}
		if (!sliceInBounds(pn.name_off, pn.name_len, strSize) ||
		    !sliceInBounds(pn.prefix_off, pn.prefix_len, strSize) ||
		    !sliceInBounds(pn.ns_uri_off, pn.ns_uri_len, strSize) || !sliceInBounds(pn.text_off, pn.text_len, strSize))
		{
			return false;
		}
	}
	return true;
}

[[nodiscard]] bool validateAttrLinks(const std::vector<browser::PackedAttr> &attrs, size_t nodeCount, size_t strSize)
{
	const size_t m = attrs.size();
	for (size_t i = 1; i < m; ++i)
	{
		const auto &pa = attrs[i];
		if (pa.owner_idx == 0 || pa.owner_idx >= nodeCount || pa.next_attr_idx >= m)
		{
			return false;
		}
		if (!sliceInBounds(pa.name_off, pa.name_len, strSize) ||
		    !sliceInBounds(pa.prefix_off, pa.prefix_len, strSize) ||
		    !sliceInBounds(pa.ns_uri_off, pa.ns_uri_len, strSize) ||
		    !sliceInBounds(pa.value_off, pa.value_len, strSize))
		{
			return false;
		}
	}
	return true;
}

template <typename NextFn> [[nodiscard]] bool validateAcyclicChain(size_t count, uint32_t maxDepth, NextFn &&nextOf)
{
	// 0 = unvisited, 1 = visiting, 2 = verified acyclic
	std::vector<uint8_t> state(count, 0);
	std::vector<uint32_t> path;
	path.reserve(64);

	for (size_t i = 1; i < count; ++i)
	{
		if (state[i] != 0)
		{
			continue;
		}
		path.clear();
		auto cur = static_cast<uint32_t>(i);
		while (cur != 0 && state[cur] == 0)
		{
			state[cur] = 1;
			path.push_back(cur);
			if (path.size() > maxDepth)
			{
				return false;
			}
			cur = nextOf(cur);
		}
		if (cur != 0 && state[cur] == 1)
		{
			return false;
		}
		for (const uint32_t v : path)
		{
			state[v] = 2;
		}
	}
	return true;
}

[[nodiscard]] bool isHtmlVoidTag(std::string_view tag) noexcept
{
	static constexpr std::array<std::string_view, 14> kVoidTags = {
	    "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr"};
	return std::find(kVoidTags.begin(), kVoidTags.end(), tag) != kVoidTags.end();
}

[[nodiscard]] bool isHtmlRawTextTag(std::string_view tag) noexcept
{
	return tag == "script" || tag == "style";
}

void appendEscapedText(std::string &out, std::string_view text, bool isAttr)
{
	for (const char ch : text)
	{
		switch (ch)
		{
			case '&':
				out.append("&amp;");
				break;
			case '<':
				out.append("&lt;");
				break;
			case '>':
				out.append("&gt;");
				break;
			case '"':
				if (isAttr)
				{
					out.append("&quot;");
				}
				else
				{
					out.push_back(ch);
				}
				break;
			default:
				out.push_back(ch);
				break;
		}
	}
}

void appendElementOpen(std::string &out, NativeNodePtr node)
{
	out.push_back('<');
	const std::string_view pfx = dom::prefix(node);
	if (!pfx.empty())
	{
		out.append(pfx);
		out.push_back(':');
	}
	out.append(dom::localName(node));

	for (NativeAttrPtr a = dom::firstAttr(node); a != nullptr; a = dom::nextAttr(a))
	{
		out.push_back(' ');
		const std::string_view apfx = dom::attrPrefix(a);
		if (!apfx.empty())
		{
			out.append(apfx);
			out.push_back(':');
		}
		out.append(dom::attrLocalName(a));
		out.append("=\"");
		appendEscapedText(out, dom::detail::slice(a->doc, a->value_off, a->value_len), true);
		out.push_back('"');
	}
	out.push_back('>');
}

void appendElementClose(std::string &out, NativeNodePtr node)
{
	out.append("</");
	const std::string_view pfx = dom::prefix(node);
	if (!pfx.empty())
	{
		out.append(pfx);
		out.push_back(':');
	}
	out.append(dom::localName(node));
	out.push_back('>');
}

struct SerializeFrame
{
	NativeNodePtr node{nullptr};
	bool closing{false};
	bool rawText{false};
};

void pushSerializeRoots(std::vector<SerializeFrame> &stack, NativeNodePtr first, bool singleOnly)
{
	if (singleOnly)
	{
		stack.push_back({first, false, false});
		return;
	}
	std::vector<NativeNodePtr> siblings;
	for (NativeNodePtr cur = first; cur != nullptr; cur = dom::nextSibling(cur))
	{
		siblings.push_back(cur);
	}
	for (auto it = siblings.rbegin(); it != siblings.rend(); ++it)
	{
		stack.push_back({*it, false, false});
	}
}

void pushChildrenReversed(std::vector<SerializeFrame> &stack, NativeNodePtr node, bool rawText)
{
	for (NativeNodePtr c = dom::lastChild(node); c != nullptr; c = dom::prevSibling(c))
	{
		stack.push_back({c, false, rawText});
	}
}

void serializeElementStep(std::string &out, std::vector<SerializeFrame> &stack, NativeNodePtr cur, bool isHtml)
{
	appendElementOpen(out, cur);
	const std::string_view tag = dom::localName(cur);
	if (isHtml && isHtmlVoidTag(tag) && cur->first_child_idx == 0)
	{
		return;
	}
	const bool childRaw = isHtml && isHtmlRawTextTag(tag);
	stack.push_back({cur, true, false});
	pushChildrenReversed(stack, cur, childRaw);
}

std::string serializeNodes(NativeNodePtr first, bool singleOnly, bool isHtml)
{
	if (first == nullptr)
	{
		return {};
	}

	std::string out;
	std::vector<SerializeFrame> stack;
	stack.reserve(64);
	pushSerializeRoots(stack, first, singleOnly);

	while (!stack.empty())
	{
		const SerializeFrame frame = stack.back();
		stack.pop_back();
		NativeNodePtr cur = frame.node;
		if (cur == nullptr)
		{
			continue;
		}
		if (frame.closing)
		{
			appendElementClose(out, cur);
			continue;
		}

		switch (cur->type)
		{
			case NodeType::Element:
				serializeElementStep(out, stack, cur, isHtml);
				break;
			case NodeType::Text:
				if (frame.rawText)
				{
					out.append(dom::textData(cur));
				}
				else
				{
					appendEscapedText(out, dom::textData(cur), false);
				}
				break;
			case NodeType::CData:
				out.append("<![CDATA[");
				out.append(dom::textData(cur));
				out.append("]]>");
				break;
			case NodeType::Comment:
				out.append("<!--");
				out.append(dom::textData(cur));
				out.append("-->");
				break;
			case NodeType::ProcessingInstruction:
				out.append("<?");
				out.append(dom::localName(cur));
				if (!dom::textData(cur).empty())
				{
					out.push_back(' ');
					out.append(dom::textData(cur));
				}
				out.append("?>");
				break;
			case NodeType::Document:
			case NodeType::HtmlDocument:
				pushChildrenReversed(stack, cur, false);
				break;
			case NodeType::Attribute:
			case NodeType::DocumentType:
			case NodeType::Namespace:
			default:
				break;
		}
	}
	return out;
}

#ifdef __EMSCRIPTEN__

struct PackContext
{
	browser::SnapshotData data;
};

PackContext *&activePackContext() noexcept
{
	static PackContext *ctx = nullptr;
	return ctx;
}

} // namespace

extern "C"
{

	EMSCRIPTEN_KEEPALIVE uintptr_t lxq_browser_grow_nodes(uint32_t needed)
	{
		PackContext *ctx = activePackContext();
		if (ctx == nullptr || needed > browser::kMaxNodes + 1u)
		{
			return 0;
		}
		auto &vec = ctx->data.nodes;
		if (needed > vec.size())
		{
			const size_t target = std::min<size_t>(browser::kMaxNodes + 1u,
			                                       std::max<size_t>(needed, std::max<size_t>(64u, vec.size() * 2u)));
			vec.resize(target);
		}
		return reinterpret_cast<uintptr_t>(vec.data());
	}

	EMSCRIPTEN_KEEPALIVE uintptr_t lxq_browser_grow_attrs(uint32_t needed)
	{
		PackContext *ctx = activePackContext();
		if (ctx == nullptr || needed > browser::kMaxAttrs + 1u)
		{
			return 0;
		}
		auto &vec = ctx->data.attrs;
		if (needed > vec.size())
		{
			const size_t target = std::min<size_t>(browser::kMaxAttrs + 1u,
			                                       std::max<size_t>(needed, std::max<size_t>(64u, vec.size() * 2u)));
			vec.resize(target);
		}
		return reinterpret_cast<uintptr_t>(vec.data());
	}

	EMSCRIPTEN_KEEPALIVE uintptr_t lxq_browser_grow_strings(uint32_t needed)
	{
		PackContext *ctx = activePackContext();
		if (ctx == nullptr || needed > browser::kMaxStringBytes)
		{
			return 0;
		}
		auto &vec = ctx->data.strings;
		if (needed > vec.size())
		{
			const size_t target = std::min<size_t>(browser::kMaxStringBytes,
			                                       std::max<size_t>(needed, std::max<size_t>(4096u, vec.size() * 2u)));
			vec.resize(target);
		}
		return reinterpret_cast<uintptr_t>(vec.data());
	}

} // extern "C"

namespace
{

// clang-format off
EM_JS(void, js_ensure_browser_registry, (), {
	if (!globalThis.__lxqBrowserDom) {
		globalThis.__lxqBrowserDom = {
			nextDocId: 1,
			docs: new Map(),
			encoder: new TextEncoder(),
			get(docId, nodeId) {
				const entry = this.docs.get(docId);
				if (!entry || nodeId <= 0 || nodeId >= entry.nodes.length) return null;
				return entry.nodes[nodeId];
			}
		};
	}
});

EM_JS(void, js_free_browser_doc, (uint32_t doc_id), {
	const reg = globalThis.__lxqBrowserDom;
	if (!reg) return;
	const entry = reg.docs.get(doc_id);
	if (entry && entry.observer) {
		entry.observer.disconnect();
		entry.observer = null;
	}
	reg.docs.delete(doc_id);
});

EM_JS(int, js_has_pending_mutations, (uint32_t doc_id), {
	const reg = globalThis.__lxqBrowserDom;
	if (!reg) return 0;
	const entry = reg.docs.get(doc_id);
	if (!entry || !entry.observer) return 0;
	const recs = entry.observer.takeRecords();
	return (recs && recs.length > 0) ? 1 : 0;
});

EM_JS(int, js_matches_dynamic_pseudo, (uint32_t doc_id, uint32_t node_id, const char *pseudo_ptr, int pseudo_len), {
	const reg = globalThis.__lxqBrowserDom;
	if (!reg) return 0;
	const el = reg.get(doc_id, node_id);
	if (!el || typeof el.matches !== 'function') return 0;
	const pseudo = UTF8ToString(pseudo_ptr, pseudo_len);
	try {
		return el.matches(':' + pseudo) ? 1 : 0;
	} catch (_) {
		return 0;
	}
});

EM_JS(int, js_pack_dom_tree, (emscripten::EM_VAL root_handle, uint32_t doc_id, uintptr_t dirty_ptr, int observe_mutations, int pierce_shadow_dom, uint32_t *out_meta), {
	const reg = globalThis.__lxqBrowserDom;
	const inputNode = Emval.toValue(root_handle);
	if (!reg || !inputNode) return 0;

	const nt = inputNode.nodeType | 0;
	let jsDoc = null;
	let jsRoot = null;
	if (nt === 9) {
		jsDoc = inputNode;
		jsRoot = inputNode.documentElement || inputNode;
	} else {
		jsDoc = inputNode.ownerDocument || null;
		jsRoot = inputNode;
	}

	let isHtml = 1;
	if (jsDoc && typeof jsDoc.contentType === 'string') {
		const ct = jsDoc.contentType;
		if (ct.indexOf('xml') !== -1 && ct.indexOf('html') === -1) {
			isHtml = 0;
		}
	}

	let nodeCap = 256;
	let attrCap = 256;
	let strCap = 8192;
	let nodeBase = _lxq_browser_grow_nodes(nodeCap);
	let attrBase = _lxq_browser_grow_attrs(attrCap);
	let strBase = _lxq_browser_grow_strings(strCap);
	if (!nodeBase || !attrBase || !strBase) return 0;

	let nodeCount = 1;
	let attrCount = 1;
	let strLen = 0;
	const internMap = new Map();
	const enc = reg.encoder;

	function writeString(str) {
		if (!str || str.length === 0) return [0, 0];
		const maxBytes = str.length * 3;
		if (strLen + maxBytes > strCap) {
			strBase = _lxq_browser_grow_strings(strLen + maxBytes);
			if (!strBase) return [-1, 0];
			strCap = strLen + maxBytes;
		}
		const view = HEAPU8.subarray(strBase + strLen, strBase + strCap);
		const res = enc.encodeInto(str, view);
		const off = strLen;
		strLen += res.written;
		return [off, res.written];
	}

	function internString(str) {
		if (!str || str.length === 0) return [0, 0];
		const cached = internMap.get(str);
		if (cached !== undefined) return cached;
		const pair = writeString(str);
		if (pair[0] >= 0) internMap.set(str, pair);
		return pair;
	}

	function ensureNodeCap(needed) {
		if (needed <= nodeCap) return true;
		const ptr = _lxq_browser_grow_nodes(needed);
		if (!ptr) return false;
		nodeBase = ptr;
		nodeCap = needed;
		return true;
	}

	function ensureAttrCap(needed) {
		if (needed <= attrCap) return true;
		const ptr = _lxq_browser_grow_attrs(needed);
		if (!ptr) return false;
		attrBase = ptr;
		attrCap = needed;
		return true;
	}

	function mapType(jsType) {
		switch (jsType) {
			case 1: return 0; // Element
			case 2: return 1; // Attribute
			case 3: return 2; // Text
			case 4: return 3; // CData
			case 8: return 4; // Comment
			case 9: return isHtml ? 6 : 5; // HtmlDocument / Document
			case 10: return 7; // DocumentType
			case 7: return 8; // ProcessingInstruction
			case 11: return isHtml ? 6 : 5; // DocumentFragment / ShadowRoot
			default: return 10; // Unknown
		}
	}

	const jsNodes = [null];
	const shadowRootsToObserve = [];
	const startNode = (nt === 9) ? inputNode : jsRoot;
	const stack = [{ node: startNode, parentIdx: 0, prevSibIdx: 0 }];
	const lastChildMap = new Map();
	let docNodeIdx = 0;
	let rootNodeIdx = 0;

	while (stack.length > 0) {
		const frame = stack.pop();
		const n = frame.node;
		const idx = nodeCount++;
		if (!ensureNodeCap(nodeCount)) return 0;

		jsNodes.push(n);
		if (n === jsDoc) docNodeIdx = idx;
		if (n === jsRoot) rootNodeIdx = idx;

		const nType = n.nodeType | 0;
		const mappedType = mapType(nType);
		const parentIdx = frame.parentIdx;
		let prevSibIdx = 0;
		if (parentIdx !== 0) {
			const prevLast = lastChildMap.get(parentIdx) || 0;
			if (prevLast === 0) {
				const pOff = (nodeBase >> 2) + parentIdx * 16;
				HEAPU32[pOff + 2] = idx; // first_child_idx
			} else {
				HEAPU32[(nodeBase >> 2) + prevLast * 16 + 4] = idx; // next_sibling_idx
				prevSibIdx = prevLast;
			}
			HEAPU32[(nodeBase >> 2) + parentIdx * 16 + 3] = idx; // last_child_idx
			lastChildMap.set(parentIdx, idx);
		}

		let namePair = [0, 0];
		let prefixPair = [0, 0];
		let nsPair = [0, 0];
		let textPair = [0, 0];
		let firstAttrIdx = 0;
		let aCount = 0;
		let nodeFlags = 0;

		if (nType === 1) {
			nodeFlags = 2; // kNodeFlagLiveStateValid
			if (n.checked) nodeFlags |= 4;
			if (n.selected) nodeFlags |= 8;
			if (n.indeterminate) nodeFlags |= 16;
			if (n.disabled) nodeFlags |= 32;
			if (n.readOnly) nodeFlags |= 64;
			if (typeof n.value === 'string' && n.value.length > 0) nodeFlags |= 128;
			if (n.open) nodeFlags |= 256;

			const ln = n.localName || n.nodeName || '';
			namePair = internString(isHtml ? String(ln).toLowerCase() : String(ln));
			if (n.prefix) prefixPair = internString(String(n.prefix));
			if (n.namespaceURI) nsPair = internString(String(n.namespaceURI));

			const attrs = n.attributes;
			if (attrs && attrs.length > 0) {
				const len = attrs.length | 0;
				if (!ensureAttrCap(attrCount + len)) return 0;
				firstAttrIdx = attrCount;
				aCount = len;
				for (let i = 0; i < len; ++i) {
					const a = attrs[i];
					const aIdx = attrCount++;
					const aName = internString(a.localName || a.name || '');
					const aPfx = a.prefix ? internString(String(a.prefix)) : [0, 0];
					const aNs = a.namespaceURI ? internString(String(a.namespaceURI)) : [0, 0];
					const aVal = writeString(a.value || '');
					if (aName[0] < 0 || aVal[0] < 0) return 0;
					const aOff = (attrBase >> 2) + aIdx * 10;
					HEAPU32[aOff + 0] = idx;
					HEAPU32[aOff + 1] = (i + 1 < len) ? (aIdx + 1) : 0;
					HEAPU32[aOff + 2] = aName[0];
					HEAPU32[aOff + 3] = aName[1];
					HEAPU32[aOff + 4] = aPfx[0];
					HEAPU32[aOff + 5] = aPfx[1];
					HEAPU32[aOff + 6] = aNs[0];
					HEAPU32[aOff + 7] = aNs[1];
					HEAPU32[aOff + 8] = aVal[0];
					HEAPU32[aOff + 9] = aVal[1];
				}
			}
		} else if (nType === 3 || nType === 4 || nType === 8) {
			textPair = writeString(n.nodeValue || '');
		} else if (nType === 7) {
			namePair = internString(n.target || n.nodeName || '');
			textPair = writeString(n.data || n.nodeValue || '');
		}
		if (namePair[0] < 0 || textPair[0] < 0) return 0;

		const nOff = (nodeBase >> 2) + idx * 16;
		HEAPU32[nOff + 0] = (mappedType & 0xFF) | ((nodeFlags & 0xFFFF) << 8);
		HEAPU32[nOff + 1] = parentIdx;
		HEAPU32[nOff + 2] = 0;
		HEAPU32[nOff + 3] = 0;
		HEAPU32[nOff + 4] = 0;
		HEAPU32[nOff + 5] = prevSibIdx;
		HEAPU32[nOff + 6] = firstAttrIdx;
		HEAPU32[nOff + 7] = aCount;
		HEAPU32[nOff + 8] = namePair[0];
		HEAPU32[nOff + 9] = namePair[1];
		HEAPU32[nOff + 10] = prefixPair[0];
		HEAPU32[nOff + 11] = prefixPair[1];
		HEAPU32[nOff + 12] = nsPair[0];
		HEAPU32[nOff + 13] = nsPair[1];
		HEAPU32[nOff + 14] = textPair[0];
		HEAPU32[nOff + 15] = textPair[1];

		if (pierce_shadow_dom && nType === 1 && n.shadowRoot) {
			shadowRootsToObserve.push(n.shadowRoot);
			for (let c = n.shadowRoot.lastChild; c; c = c.previousSibling) {
				stack.push({ node: c, parentIdx: idx, prevSibIdx: 0 });
			}
		}
		if (n.lastChild) {
			for (let c = n.lastChild; c; c = c.previousSibling) {
				stack.push({ node: c, parentIdx: idx, prevSibIdx: 0 });
			}
		}
	}

	if (rootNodeIdx === 0) rootNodeIdx = 1;

	let existing = reg.docs.get(doc_id);
	if (existing && existing.observer) {
		existing.observer.disconnect();
	}
	let observer = null;
	if (observe_mutations && typeof MutationObserver !== 'undefined') {
		observer = new MutationObserver(() => {
			HEAPU8[dirty_ptr] = 1;
		});
		const obsOpts = {
			subtree: true,
			childList: true,
			attributes: true,
			characterData: true
		};
		observer.observe(startNode, obsOpts);
		for (let i = 0; i < shadowRootsToObserve.length; ++i) {
			observer.observe(shadowRootsToObserve[i], obsOpts);
		}
	}
	reg.docs.set(doc_id, {
		root: inputNode,
		nodes: jsNodes,
		observer,
		observe: !!observe_mutations,
		pierceShadow: !!pierce_shadow_dom
	});

	HEAPU32[(out_meta >> 2) + 0] = nodeCount;
	HEAPU32[(out_meta >> 2) + 1] = attrCount;
	HEAPU32[(out_meta >> 2) + 2] = strLen;
	HEAPU32[(out_meta >> 2) + 3] = docNodeIdx;
	HEAPU32[(out_meta >> 2) + 4] = rootNodeIdx;
	HEAPU32[(out_meta >> 2) + 5] = isHtml;
	return 1;
});

EM_JS(emscripten::EM_VAL, js_parse_dom_memory, (const char *ptr, int len, int is_xml), {
	if (typeof DOMParser === 'undefined') return Emval.toHandle(null);
	const str = UTF8ToString(ptr, len);
	const mime = is_xml ? 'application/xml' : 'text/html';
	const doc = new DOMParser().parseFromString(str, mime);
	if (!doc) return Emval.toHandle(null);
	if (is_xml && doc.getElementsByTagName('parsererror').length > 0) {
		return Emval.toHandle(null);
	}
	if (!doc.documentElement) return Emval.toHandle(null);
	return Emval.toHandle(doc);
});
// clang-format on

bool packIntoDoc(BrowserDoc *doc, emscripten::val dom_node, bool observe_mutations, bool pierce_shadow_dom)
{
	if (doc == nullptr || dom_node.isNull() || dom_node.isUndefined())
	{
		return false;
	}
	js_ensure_browser_registry();

	PackContext ctx;
	activePackContext() = &ctx;
	uint32_t meta[6] = {0, 0, 0, 0, 0, 1};
	const int ok = js_pack_dom_tree(dom_node.as_handle(), doc->js_doc_id, reinterpret_cast<uintptr_t>(&doc->dirty_flag),
	                                observe_mutations ? 1 : 0, pierce_shadow_dom ? 1 : 0, meta);
	activePackContext() = nullptr;
	if (ok == 0)
	{
		return false;
	}

	ctx.data.nodes.resize(meta[0]);
	ctx.data.attrs.resize(meta[1]);
	ctx.data.strings.resize(meta[2]);
	ctx.data.doc_node_idx = meta[3];
	ctx.data.root_node_idx = meta[4];
	ctx.data.is_html = (meta[5] != 0);
	return doc->loadFromPacked(std::move(ctx.data));
}

#endif // __EMSCRIPTEN__

} // namespace

namespace browser
{

SnapshotBuilder::SnapshotBuilder(bool is_html)
{
	data_.is_html = is_html;
	data_.nodes.emplace_back();
	data_.attrs.emplace_back();
}

std::pair<uint32_t, uint32_t> SnapshotBuilder::appendString(std::string_view sv)
{
	if (sv.empty())
	{
		return {0u, 0u};
	}
	const uint32_t off = static_cast<uint32_t>(data_.strings.size());
	const uint32_t len = static_cast<uint32_t>(sv.size());
	data_.strings.insert(data_.strings.end(), sv.begin(), sv.end());
	return {off, len};
}

std::pair<uint32_t, uint32_t> SnapshotBuilder::internString(std::string_view sv)
{
	if (sv.empty())
	{
		return {0u, 0u};
	}
	const std::string key(sv);
	if (auto it = interned_.find(key); it != interned_.end())
	{
		return it->second;
	}
	const auto pair = appendString(sv);
	interned_.emplace(key, pair);
	return pair;
}

void SnapshotBuilder::appendNode(uint32_t parent_idx, uint32_t idx)
{
	if (parent_idx == 0 || parent_idx >= data_.nodes.size())
	{
		return;
	}
	PackedNode &parentNode = data_.nodes[parent_idx];
	PackedNode &childNode = data_.nodes[idx];
	childNode.parent_idx = parent_idx;
	if (parentNode.first_child_idx == 0)
	{
		parentNode.first_child_idx = idx;
		parentNode.last_child_idx = idx;
	}
	else
	{
		const uint32_t prev = parentNode.last_child_idx;
		data_.nodes[prev].next_sibling_idx = idx;
		childNode.prev_sibling_idx = prev;
		parentNode.last_child_idx = idx;
	}
}

void SnapshotBuilder::addAttributeInternal(uint32_t owner_idx, std::string_view prefix, std::string_view ns_uri,
                                           std::string_view name, std::string_view value)
{
	const auto aIdx = static_cast<uint32_t>(data_.attrs.size());
	const auto namePair = internString(name);
	const auto pfxPair = internString(prefix);
	const auto nsPair = internString(ns_uri);
	const auto valPair = appendString(value);

	PackedAttr pa;
	pa.owner_idx = owner_idx;
	pa.next_attr_idx = 0;
	pa.name_off = namePair.first;
	pa.name_len = namePair.second;
	pa.prefix_off = pfxPair.first;
	pa.prefix_len = pfxPair.second;
	pa.ns_uri_off = nsPair.first;
	pa.ns_uri_len = nsPair.second;
	pa.value_off = valPair.first;
	pa.value_len = valPair.second;
	data_.attrs.push_back(pa);

	PackedNode &owner = data_.nodes[owner_idx];
	if (owner.first_attr_idx == 0)
	{
		owner.first_attr_idx = aIdx;
	}
	else
	{
		uint32_t tail = owner.first_attr_idx;
		while (data_.attrs[tail].next_attr_idx != 0)
		{
			tail = data_.attrs[tail].next_attr_idx;
		}
		data_.attrs[tail].next_attr_idx = aIdx;
	}
	++owner.attr_count;
}

uint32_t SnapshotBuilder::addNode(NodeType type, uint32_t parent_idx)
{
	const auto idx = static_cast<uint32_t>(data_.nodes.size());
	PackedNode pn;
	pn.type_and_flags = static_cast<uint32_t>(type) & kTypeMask;
	data_.nodes.push_back(pn);
	appendNode(parent_idx, idx);
	return idx;
}

uint32_t SnapshotBuilder::addElement(uint32_t parent_idx, std::string_view local_name,
                                     std::initializer_list<std::pair<std::string_view, std::string_view>> attrs)
{
	return addElementNs(parent_idx, local_name, {}, {}, attrs, {});
}

uint32_t SnapshotBuilder::addElementNs(uint32_t parent_idx, std::string_view local_name, std::string_view prefix,
                                       std::string_view ns_uri,
                                       std::initializer_list<std::pair<std::string_view, std::string_view>> attrs,
                                       std::initializer_list<AttrSpec> ns_attrs)
{
	const uint32_t idx = addNode(NodeType::Element, parent_idx);
	const auto namePair = internString(local_name);
	const auto pfxPair = internString(prefix);
	const auto nsPair = internString(ns_uri);
	PackedNode &pn = data_.nodes[idx];
	pn.name_off = namePair.first;
	pn.name_len = namePair.second;
	pn.prefix_off = pfxPair.first;
	pn.prefix_len = pfxPair.second;
	pn.ns_uri_off = nsPair.first;
	pn.ns_uri_len = nsPair.second;

	for (const auto &kv : attrs)
	{
		addAttributeInternal(idx, {}, {}, kv.first, kv.second);
	}
	for (const auto &spec : ns_attrs)
	{
		addAttributeInternal(idx, spec.prefix, spec.ns_uri, spec.name, spec.value);
	}
	return idx;
}

uint32_t SnapshotBuilder::addText(uint32_t parent_idx, std::string_view text)
{
	const uint32_t idx = addNode(NodeType::Text, parent_idx);
	const auto pair = appendString(text);
	data_.nodes[idx].text_off = pair.first;
	data_.nodes[idx].text_len = pair.second;
	if (isAllAsciiSpace(text))
	{
		data_.nodes[idx].type_and_flags |= kFlagBlankBit;
	}
	return idx;
}

uint32_t SnapshotBuilder::addCData(uint32_t parent_idx, std::string_view text)
{
	const uint32_t idx = addNode(NodeType::CData, parent_idx);
	const auto pair = appendString(text);
	data_.nodes[idx].text_off = pair.first;
	data_.nodes[idx].text_len = pair.second;
	return idx;
}

uint32_t SnapshotBuilder::addComment(uint32_t parent_idx, std::string_view text)
{
	const uint32_t idx = addNode(NodeType::Comment, parent_idx);
	const auto pair = appendString(text);
	data_.nodes[idx].text_off = pair.first;
	data_.nodes[idx].text_len = pair.second;
	return idx;
}

uint32_t SnapshotBuilder::addProcessingInstruction(uint32_t parent_idx, std::string_view target, std::string_view data)
{
	const uint32_t idx = addNode(NodeType::ProcessingInstruction, parent_idx);
	const auto namePair = internString(target);
	const auto dataPair = appendString(data);
	data_.nodes[idx].name_off = namePair.first;
	data_.nodes[idx].name_len = namePair.second;
	data_.nodes[idx].text_off = dataPair.first;
	data_.nodes[idx].text_len = dataPair.second;
	return idx;
}

void SnapshotBuilder::setNodeFlags(uint32_t idx, uint16_t flags) noexcept
{
	if (idx == 0 || idx >= data_.nodes.size())
	{
		return;
	}
	data_.nodes[idx].type_and_flags =
	    (data_.nodes[idx].type_and_flags & kTypeMask) | (static_cast<uint32_t>(flags) << 8u);
}

SnapshotData SnapshotBuilder::build()
{
	SnapshotData out = std::move(data_);
	const bool html = out.is_html;
	data_ = SnapshotData{};
	data_.is_html = html;
	data_.nodes.emplace_back();
	data_.attrs.emplace_back();
	interned_.clear();
	return out;
}

} // namespace browser

namespace
{

[[nodiscard]] bool validateSnapshot(const browser::SnapshotData &snapshot)
{
	if (snapshot.nodes.size() < 2u || snapshot.nodes.size() > browser::kMaxNodes + 1u ||
	    snapshot.attrs.size() > browser::kMaxAttrs + 1u || snapshot.strings.size() > browser::kMaxStringBytes)
	{
		return false;
	}
	if (snapshot.root_node_idx == 0 || snapshot.root_node_idx >= snapshot.nodes.size() ||
	    snapshot.doc_node_idx >= snapshot.nodes.size())
	{
		return false;
	}

	const size_t attrCount = snapshot.attrs.empty() ? 1u : snapshot.attrs.size();
	const size_t strSize = snapshot.strings.size();
	if (!validateNodeLinks(snapshot.nodes, attrCount, strSize) ||
	    (!snapshot.attrs.empty() && !validateAttrLinks(snapshot.attrs, snapshot.nodes.size(), strSize)))
	{
		return false;
	}

	const auto &pNodes = snapshot.nodes;
	if (!validateAcyclicChain(pNodes.size(), browser::kMaxDepth,
	                          [&](uint32_t cur) { return pNodes[cur].parent_idx; }) ||
	    !validateAcyclicChain(pNodes.size(), browser::kMaxNodes,
	                          [&](uint32_t cur) { return pNodes[cur].next_sibling_idx; }))
	{
		return false;
	}
	if (!snapshot.attrs.empty())
	{
		const auto &pAttrs = snapshot.attrs;
		if (!validateAcyclicChain(pAttrs.size(), browser::kMaxAttrs,
		                          [&](uint32_t cur) { return pAttrs[cur].next_attr_idx; }))
		{
			return false;
		}
	}
	return true;
}

void materializeNodes(BrowserDoc *doc, const browser::SnapshotData &snapshot)
{
	const auto &pNodes = snapshot.nodes;
	doc->nodes.clear();
	doc->nodes.resize(pNodes.size());
	for (size_t i = 1; i < pNodes.size(); ++i)
	{
		const auto &pn = pNodes[i];
		BrowserNode &bn = doc->nodes[i];
		bn.doc = doc;
		bn.id = static_cast<uint32_t>(i);
		bn.parent_idx = pn.parent_idx;
		bn.first_child_idx = pn.first_child_idx;
		bn.last_child_idx = pn.last_child_idx;
		bn.next_sibling_idx = pn.next_sibling_idx;
		bn.prev_sibling_idx = pn.prev_sibling_idx;
		bn.first_attr_idx = pn.first_attr_idx;
		bn.attr_count = pn.attr_count;
		bn.name_off = pn.name_off;
		bn.name_len = pn.name_len;
		bn.prefix_off = pn.prefix_off;
		bn.prefix_len = pn.prefix_len;
		bn.ns_uri_off = pn.ns_uri_off;
		bn.ns_uri_len = pn.ns_uri_len;
		bn.text_off = pn.text_off;
		bn.text_len = pn.text_len;
		bn.type = static_cast<NodeType>(pn.type_and_flags & kTypeMask);
		bn.flags = static_cast<uint16_t>((pn.type_and_flags >> 8u) & 0xFFFFu);

		const bool flaggedBlank = (pn.type_and_flags & kFlagBlankBit) != 0;
		if (bn.type == NodeType::Text || bn.type == NodeType::CData)
		{
			const std::string_view txt(bn.text_len > 0 ? snapshot.strings.data() + bn.text_off : "", bn.text_len);
			if (flaggedBlank || isAllAsciiSpace(txt))
			{
				bn.flags |= browser::kNodeFlagBlank;
			}
		}
	}
}

void materializeAttrs(BrowserDoc *doc, const std::vector<browser::PackedAttr> &pAttrs)
{
	doc->attrs.clear();
	if (pAttrs.empty())
	{
		doc->attrs.emplace_back();
		return;
	}
	doc->attrs.resize(pAttrs.size());
	for (size_t i = 1; i < pAttrs.size(); ++i)
	{
		const auto &pa = pAttrs[i];
		BrowserAttr &ba = doc->attrs[i];
		ba.doc = doc;
		ba.owner_idx = pa.owner_idx;
		ba.next_attr_idx = pa.next_attr_idx;
		ba.name_off = pa.name_off;
		ba.name_len = pa.name_len;
		ba.prefix_off = pa.prefix_off;
		ba.prefix_len = pa.prefix_len;
		ba.ns_uri_off = pa.ns_uri_off;
		ba.ns_uri_len = pa.ns_uri_len;
		ba.value_off = pa.value_off;
		ba.value_len = pa.value_len;
	}
}

} // namespace

bool BrowserDoc::loadFromPacked(browser::SnapshotData &&snapshot) noexcept
{
	if (!validateSnapshot(snapshot))
	{
		return false;
	}
	materializeNodes(this, snapshot);
	materializeAttrs(this, snapshot.attrs);
	strings = std::move(snapshot.strings);
	doc_node_idx = snapshot.doc_node_idx;
	root_node_idx = snapshot.root_node_idx;
	is_html = snapshot.is_html;
	dirty_flag = 0;
	return true;
}

namespace browser
{

NativeDocPtr createFromSnapshot(SnapshotData &&snapshot) noexcept
{
	auto doc = std::make_unique<BrowserDoc>();
	if (!doc->loadFromPacked(std::move(snapshot)))
	{
		return nullptr;
	}
	return doc.release();
}

bool isStale(NativeDocPtr doc) noexcept
{
	if (doc == nullptr)
	{
		return false;
	}
	if (doc->dirty_flag != 0)
	{
		return true;
	}
#ifdef __EMSCRIPTEN__
	if (doc->js_doc_id != 0 && js_has_pending_mutations(doc->js_doc_id) != 0)
	{
		doc->dirty_flag = 1;
		return true;
	}
#endif
	return false;
}

void setAutoSync(NativeDocPtr doc, bool enabled) noexcept
{
	if (doc != nullptr)
	{
		doc->auto_sync = enabled;
	}
}

bool autoSync(NativeDocPtr doc) noexcept
{
	return doc != nullptr && doc->auto_sync;
}

void markStale(NativeDocPtr doc) noexcept
{
	if (doc != nullptr)
	{
		doc->dirty_flag = 1;
	}
}

bool sync(NativeDocPtr doc) noexcept
{
	if (doc == nullptr)
	{
		return false;
	}
#ifdef __EMSCRIPTEN__
	if (doc->js_doc_id == 0)
	{
		return false;
	}
	emscripten::val reg = emscripten::val::global("__lxqBrowserDom");
	if (reg.isUndefined() || reg.isNull())
	{
		return false;
	}
	emscripten::val entry = reg["docs"].call<emscripten::val>("get", doc->js_doc_id);
	if (entry.isUndefined() || entry.isNull())
	{
		return false;
	}
	const bool observe = entry["observe"].as<bool>();
	return packIntoDoc(doc, entry["root"], observe, doc->pierce_shadow_dom);
#else
	doc->dirty_flag = 0;
	return true;
#endif
}

#ifdef __EMSCRIPTEN__
NativeDocPtr attachDom(emscripten::val dom_node, bool observe_mutations)
{
	BrowserAttachOptions opts;
	opts.observe_mutations = observe_mutations;
	return attachDom(dom_node, opts);
}

NativeDocPtr attachDom(emscripten::val dom_node, const BrowserAttachOptions &opts)
{
	if (dom_node.isNull() || dom_node.isUndefined())
	{
		throw lxml2::DocumentException("Cannot attach null/undefined DOM node.");
	}
	js_ensure_browser_registry();
	emscripten::val reg = emscripten::val::global("__lxqBrowserDom");
	const uint32_t docId = reg["nextDocId"].as<uint32_t>();
	reg.set("nextDocId", docId + 1u);

	auto doc = std::make_unique<BrowserDoc>();
	doc->js_doc_id = docId;
	doc->auto_sync = opts.auto_sync;
	doc->pierce_shadow_dom = opts.pierce_shadow_dom;
	if (!packIntoDoc(doc.get(), dom_node, opts.observe_mutations, opts.pierce_shadow_dom))
	{
		js_free_browser_doc(docId);
		throw lxml2::DocumentException("Failed to snapshot browser DOM.");
	}
	return doc.release();
}

emscripten::val getNodeVal(NativeNodePtr node)
{
	if (node == nullptr || node->doc == nullptr || node->doc->js_doc_id == 0)
	{
		return emscripten::val::null();
	}
	emscripten::val reg = emscripten::val::global("__lxqBrowserDom");
	if (reg.isUndefined() || reg.isNull())
	{
		return emscripten::val::null();
	}
	return reg.call<emscripten::val>("get", node->doc->js_doc_id, node->id);
}

emscripten::val getDocVal(NativeDocPtr doc)
{
	if (doc == nullptr || doc->js_doc_id == 0)
	{
		return emscripten::val::null();
	}
	emscripten::val reg = emscripten::val::global("__lxqBrowserDom");
	if (reg.isUndefined() || reg.isNull())
	{
		return emscripten::val::null();
	}
	emscripten::val entry = reg["docs"].call<emscripten::val>("get", doc->js_doc_id);
	if (entry.isUndefined() || entry.isNull())
	{
		return emscripten::val::null();
	}
	return entry["root"];
}
#endif

} // namespace browser

namespace dom
{

NativeDocPtr parseHtmlMemory(std::string_view input) noexcept
{
#ifdef __EMSCRIPTEN__
	if (input.empty() || input.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
	{
		return nullptr;
	}
	emscripten::val docVal =
	    emscripten::val::take_ownership(js_parse_dom_memory(input.data(), static_cast<int>(input.size()), 0));
	if (docVal.isNull() || docVal.isUndefined())
	{
		return nullptr;
	}
	try
	{
		return browser::attachDom(docVal, false);
	}
	catch (...)
	{
		return nullptr;
	}
#else
	(void)input;
	return nullptr;
#endif
}

NativeDocPtr parseXmlMemory(std::string_view input) noexcept
{
#ifdef __EMSCRIPTEN__
	if (input.empty() || input.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
	{
		return nullptr;
	}
	emscripten::val docVal =
	    emscripten::val::take_ownership(js_parse_dom_memory(input.data(), static_cast<int>(input.size()), 1));
	if (docVal.isNull() || docVal.isUndefined())
	{
		return nullptr;
	}
	try
	{
		return browser::attachDom(docVal, false);
	}
	catch (...)
	{
		return nullptr;
	}
#else
	(void)input;
	return nullptr;
#endif
}

void freeDoc(NativeDocPtr doc) noexcept
{
	if (doc == nullptr)
	{
		return;
	}
#ifdef __EMSCRIPTEN__
	if (doc->js_doc_id != 0)
	{
		js_free_browser_doc(doc->js_doc_id);
	}
#endif
	delete doc;
}

std::string nodeContent(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	if (node->type == NodeType::Text || node->type == NodeType::CData || node->type == NodeType::Comment ||
	    node->type == NodeType::ProcessingInstruction)
	{
		return std::string(textData(node));
	}

	std::string out;
	std::vector<NativeNodePtr> stack;
	stack.reserve(32);
	for (NativeNodePtr c = lastChild(node); c != nullptr; c = prevSibling(c))
	{
		stack.push_back(c);
	}

	while (!stack.empty())
	{
		NativeNodePtr cur = stack.back();
		stack.pop_back();
		if (cur == nullptr)
		{
			continue;
		}
		if (cur->type == NodeType::Text || cur->type == NodeType::CData)
		{
			out.append(textData(cur));
		}
		else if (cur->type == NodeType::Element)
		{
			for (NativeNodePtr c = lastChild(cur); c != nullptr; c = prevSibling(c))
			{
				stack.push_back(c);
			}
		}
	}
	return out;
}

std::string outerHtml(NativeNodePtr node)
{
	return serializeNodes(node, true, true);
}

std::string innerHtml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return serializeNodes(firstChild(node), false, true);
}

std::string outerXml(NativeNodePtr node)
{
	return serializeNodes(node, true, false);
}

std::string innerXml(NativeNodePtr node)
{
	if (node == nullptr)
	{
		return {};
	}
	return serializeNodes(firstChild(node), false, false);
}

bool matchesDynamicPseudo(NativeNodePtr node, std::string_view pseudo) noexcept
{
#ifdef __EMSCRIPTEN__
	if (node == nullptr || node->doc == nullptr || node->doc->js_doc_id == 0 || pseudo.empty())
	{
		return false;
	}
	return js_matches_dynamic_pseudo(node->doc->js_doc_id, node->id, pseudo.data(), static_cast<int>(pseudo.size())) !=
	       0;
#else
	(void)node;
	(void)pseudo;
	return false;
#endif
}

} // namespace dom
} // namespace lxq
