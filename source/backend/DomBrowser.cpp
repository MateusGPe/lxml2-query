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

	EMSCRIPTEN_KEEPALIVE uintptr_t lxq_browser_grow_scratch(uint32_t needed)
	{
		static std::vector<char> scratch;
		if (needed > browser::kMaxStringBytes)
		{
			return 0;
		}
		if (needed > scratch.size())
		{
			const size_t target = std::min<size_t>(
			    browser::kMaxStringBytes, std::max<size_t>(needed, std::max<size_t>(4096u, scratch.size() * 2u)));
			scratch.resize(target);
		}
		return reinterpret_cast<uintptr_t>(scratch.data());
	}

	EMSCRIPTEN_KEEPALIVE int lxq_browser_patch_text(uintptr_t doc_ptr, uint32_t node_idx, const char *ptr, uint32_t len)
	{
		auto *doc = reinterpret_cast<BrowserDoc *>(doc_ptr);
		if (doc == nullptr)
		{
			return 0;
		}
		const std::string_view sv(len > 0 && ptr != nullptr ? ptr : "", len);
		return doc->patchNodeText(node_idx, sv) ? 1 : 0;
	}

	EMSCRIPTEN_KEEPALIVE int lxq_browser_patch_attr(uintptr_t doc_ptr, uint32_t node_idx, const char *name_ptr,
	                                                uint32_t name_len, const char *pfx_ptr, uint32_t pfx_len,
	                                                const char *ns_ptr, uint32_t ns_len, const char *val_ptr,
	                                                int32_t val_len, uint32_t live_flags)
	{
		auto *doc = reinterpret_cast<BrowserDoc *>(doc_ptr);
		if (doc == nullptr)
		{
			return 0;
		}
		const std::string_view name(name_len > 0 && name_ptr != nullptr ? name_ptr : "", name_len);
		const std::string_view pfx(pfx_len > 0 && pfx_ptr != nullptr ? pfx_ptr : "", pfx_len);
		const std::string_view ns(ns_len > 0 && ns_ptr != nullptr ? ns_ptr : "", ns_len);
		std::optional<std::string_view> val;
		if (val_len >= 0)
		{
			const uint32_t ulen = static_cast<uint32_t>(val_len);
			val = std::string_view(ulen > 0 && val_ptr != nullptr ? val_ptr : "", ulen);
		}
		return doc->patchNodeAttr(node_idx, name, pfx, ns, val, static_cast<uint16_t>(live_flags)) ? 1 : 0;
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
			scratchCap: 0,
			scratchPtr: 0,
			get(docId, nodeId) {
				const entry = this.docs.get(docId);
				if (!entry || nodeId <= 0 || nodeId >= entry.nodes.length) return null;
				return entry.nodes[nodeId];
			},
			computeLiveFlags(el) {
				let nodeFlags = 2; // kNodeFlagLiveStateValid
				if (el.checked) nodeFlags |= 4;
				if (el.selected) nodeFlags |= 8;
				if (el.indeterminate) nodeFlags |= 16;
				if (el.disabled) nodeFlags |= 32;
				if (el.readOnly) nodeFlags |= 64;
				if (typeof el.value === 'string' && el.value.length > 0) nodeFlags |= 128;
				if (el.open) nodeFlags |= 256;
				return nodeFlags;
			},
			enqueueRecords(entry, recs) {
				if (!entry || !recs || recs.length === 0) return;
				HEAPU8[entry.dirtyPtr] = 1;
				if (entry.needsFullRebuild) return;
				const maxDirty = Math.max(64, Math.floor(entry.nodes.length * 0.10));
				for (let i = 0; i < recs.length; ++i) {
					const r = recs[i];
					if (r.type === 'childList' || !entry.nodeToIdx.has(r.target)) {
						entry.needsFullRebuild = true;
						entry.dirtyQueue.length = 0;
						return;
					}
					entry.dirtyQueue.push(r);
					if (entry.dirtyQueue.length > 64 || entry.dirtyQueue.length > maxDirty) {
						entry.needsFullRebuild = true;
						entry.dirtyQueue.length = 0;
						return;
					}
				}
			},
			writeScratch(str, offset) {
				if (!str || str.length === 0) return [offset, 0];
				const maxBytes = str.length * 3;
				const needed = offset + maxBytes;
				if (needed > this.scratchCap) {
					const ptr = _lxq_browser_grow_scratch(needed);
					if (!ptr) return [-1, 0];
					this.scratchPtr = ptr;
					this.scratchCap = Math.max(needed, this.scratchCap * 2, 4096);
				}
				const view = HEAPU8.subarray(this.scratchPtr + offset, this.scratchPtr + this.scratchCap);
				const res = this.encoder.encodeInto(str, view);
				return [offset, res.written];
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
	if (!entry) return 0;
	if (entry.observer) {
		const recs = entry.observer.takeRecords();
		if (recs && recs.length > 0) {
			reg.enqueueRecords(entry, recs);
			return 1;
		}
	}
	return (entry.needsFullRebuild || entry.dirtyQueue.length > 0) ? 1 : 0;
});

EM_JS(int, js_try_incremental_sync, (uint32_t doc_id, uintptr_t doc_ptr), {
	const reg = globalThis.__lxqBrowserDom;
	if (!reg) return 0;
	const entry = reg.docs.get(doc_id);
	if (!entry) return 0;
	if (entry.observer) {
		const recs = entry.observer.takeRecords();
		if (recs && recs.length > 0) {
			reg.enqueueRecords(entry, recs);
		}
	}
	if (entry.needsFullRebuild) return 0;
	if (entry.dirtyQueue.length === 0) return 1;

	const textTargets = new Set();
	const attrTargets = new Map();
	for (let i = 0; i < entry.dirtyQueue.length; ++i) {
		const r = entry.dirtyQueue[i];
		const idx = entry.nodeToIdx.get(r.target);
		if (!idx) {
			entry.needsFullRebuild = true;
			entry.dirtyQueue.length = 0;
			return 0;
		}
		if (r.type === 'characterData') {
			textTargets.add(idx);
		} else if (r.type === 'attributes') {
			const aName = r.attributeName || '';
			const aNs = r.attributeNamespace || '';
			const key = idx + '\0' + aName + '\0' + aNs;
			attrTargets.set(key, { idx, el: r.target, name: aName, ns: aNs });
		} else {
			entry.needsFullRebuild = true;
			entry.dirtyQueue.length = 0;
			return 0;
		}
	}
	entry.dirtyQueue.length = 0;

	for (const idx of textTargets) {
		const n = entry.nodes[idx];
		if (!n) return 0;
		const val = n.nodeValue || '';
		const pair = reg.writeScratch(val, 0);
		if (pair[0] < 0) return 0;
		const ptr = pair[1] > 0 ? (reg.scratchPtr + pair[0]) : 0;
		if (!_lxq_browser_patch_text(doc_ptr, idx, ptr, pair[1])) return 0;
	}

	for (const item of attrTargets.values()) {
		const el = item.el;
		if (!el || el.nodeType !== 1) return 0;
		let attrNode = null;
		if (item.ns && typeof el.getAttributeNodeNS === 'function') {
			attrNode = el.getAttributeNodeNS(item.ns, item.name);
		} else if (typeof el.getAttributeNode === 'function') {
			attrNode = el.getAttributeNode(item.name);
		}
		const aName = attrNode ? (attrNode.localName || attrNode.name || item.name) : item.name;
		const aPfx = attrNode && attrNode.prefix ? String(attrNode.prefix) : '';
		const aNs = attrNode && attrNode.namespaceURI ? String(attrNode.namespaceURI) : item.ns;
		const hasVal = attrNode !== null && attrNode !== undefined;
		const aVal = hasVal ? (attrNode.value || '') : '';

		let off = 0;
		const pName = reg.writeScratch(aName, off);
		if (pName[0] < 0) return 0;
		off += pName[1];
		const pPfx = reg.writeScratch(aPfx, off);
		if (pPfx[0] < 0) return 0;
		off += pPfx[1];
		const pNs = reg.writeScratch(aNs, off);
		if (pNs[0] < 0) return 0;
		off += pNs[1];
		const pVal = hasVal ? reg.writeScratch(aVal, off) : [0, 0];
		if (pVal[0] < 0) return 0;

		const liveFlags = reg.computeLiveFlags(el);
		const ok = _lxq_browser_patch_attr(
			doc_ptr, item.idx,
			pName[1] > 0 ? (reg.scratchPtr + pName[0]) : 0, pName[1],
			pPfx[1] > 0 ? (reg.scratchPtr + pPfx[0]) : 0, pPfx[1],
			pNs[1] > 0 ? (reg.scratchPtr + pNs[0]) : 0, pNs[1],
			(hasVal && pVal[1] > 0) ? (reg.scratchPtr + pVal[0]) : 0, hasVal ? pVal[1] : -1,
			liveFlags
		);
		if (!ok) return 0;
	}
	return 1;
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

EM_JS(int, js_pack_dom_tree, (emscripten::EM_VAL root_handle, uint32_t doc_id, uintptr_t dirty_ptr, int observe_mutations, int pierce_shadow_dom, int filter_flags, uint32_t *out_meta), {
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
	let tmpOff = 0;
	let tmpLen = 0;

	function writeString(str) {
		if (!str || str.length === 0) {
			tmpOff = 0;
			tmpLen = 0;
			return true;
		}
		const maxBytes = str.length * 3;
		const needed = strLen + maxBytes;
		if (needed > strCap) {
			strBase = _lxq_browser_grow_strings(needed);
			if (!strBase) return false;
			strCap = Math.min(256 * 1024 * 1024, Math.max(needed, strCap * 2, 4096));
		}
		const view = HEAPU8.subarray(strBase + strLen, strBase + strCap);
		const res = enc.encodeInto(str, view);
		tmpOff = strLen;
		tmpLen = res.written;
		strLen += tmpLen;
		return true;
	}

	function internString(str) {
		if (!str || str.length === 0) {
			tmpOff = 0;
			tmpLen = 0;
			return true;
		}
		const cached = internMap.get(str);
		if (cached !== undefined) {
			tmpLen = cached & 0xFFFFFF;
			tmpOff = (cached - tmpLen) / 16777216;
			return true;
		}
		if (!writeString(str)) return false;
		if (tmpLen < 0x1000000) {
			internMap.set(str, tmpOff * 16777216 + tmpLen);
		}
		return true;
	}

	function ensureNodeCap(needed) {
		if (needed <= nodeCap) return true;
		const ptr = _lxq_browser_grow_nodes(needed);
		if (!ptr) return false;
		nodeBase = ptr;
		nodeCap = Math.min(2000001, Math.max(needed, nodeCap * 2, 64));
		return true;
	}

	function ensureAttrCap(needed) {
		if (needed <= attrCap) return true;
		const ptr = _lxq_browser_grow_attrs(needed);
		if (!ptr) return false;
		attrBase = ptr;
		attrCap = Math.min(8000001, Math.max(needed, attrCap * 2, 64));
		return true;
	}

	function isAsciiBlank(s) {
		for (let i = 0; i < s.length; ++i) {
			const c = s.charCodeAt(i);
			if (c !== 32 && c !== 9 && c !== 10 && c !== 13 && c !== 12) return false;
		}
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

	const skipScriptStyle = (filter_flags & 1) !== 0;
	const skipSvg = (filter_flags & 2) !== 0;
	const skipWhitespace = (filter_flags & 4) !== 0;
	const trackNodes = observe_mutations !== 0;

	const jsNodes = [null];
	const nodeToIdx = trackNodes ? new WeakMap() : null;
	const shadowRootsToObserve = [];
	const startNode = (nt === 9) ? inputNode : jsRoot;
	const nodeStack = [startNode];
	const parentStack = [0];
	let sp = 1;
	let docNodeIdx = 0;
	let rootNodeIdx = 0;

	while (sp > 0) {
		--sp;
		const n = nodeStack[sp];
		const parentIdx = parentStack[sp];
		const nType = n.nodeType | 0;

		if (skipWhitespace && nType === 3) {
			const txt = n.nodeValue || '';
			if (isAsciiBlank(txt)) continue;
		}
		if (nType === 1 && (skipScriptStyle || skipSvg)) {
			const rawLn = n.localName || n.nodeName || '';
			const lc = String(rawLn).toLowerCase();
			if (skipScriptStyle && (lc === 'script' || lc === 'style')) continue;
			if (skipSvg && (lc === 'svg' || n.namespaceURI === 'http://www.w3.org/2000/svg')) continue;
		}

		const idx = nodeCount++;
		if (!ensureNodeCap(nodeCount)) return 0;

		jsNodes.push(n);
		if (trackNodes) nodeToIdx.set(n, idx);
		if (n === jsDoc) docNodeIdx = idx;
		if (n === jsRoot) rootNodeIdx = idx;

		const mappedType = mapType(nType);
		let prevSibIdx = 0;
		if (parentIdx !== 0) {
			const pOff = (nodeBase >> 2) + parentIdx * 16;
			const prevLast = HEAPU32[pOff + 3]; // last_child_idx
			if (prevLast === 0) {
				HEAPU32[pOff + 2] = idx; // first_child_idx
			} else {
				HEAPU32[(nodeBase >> 2) + prevLast * 16 + 4] = idx; // next_sibling_idx
				prevSibIdx = prevLast;
			}
			HEAPU32[pOff + 3] = idx; // last_child_idx
		}

		let nameOff = 0, nameLen = 0;
		let pfxOff = 0, pfxLen = 0;
		let nsOff = 0, nsLen = 0;
		let txtOff = 0, txtLen = 0;
		let firstAttrIdx = 0;
		let aCount = 0;
		let nodeFlags = 0;

		if (nType === 1) {
			nodeFlags = reg.computeLiveFlags(n);
			const ln = n.localName || n.nodeName || '';
			if (!internString(isHtml ? String(ln).toLowerCase() : String(ln))) return 0;
			nameOff = tmpOff; nameLen = tmpLen;
			if (n.prefix) {
				if (!internString(String(n.prefix))) return 0;
				pfxOff = tmpOff; pfxLen = tmpLen;
			}
			if (n.namespaceURI) {
				if (!internString(String(n.namespaceURI))) return 0;
				nsOff = tmpOff; nsLen = tmpLen;
			}

			const attrs = n.attributes;
			if (attrs && attrs.length > 0) {
				const len = attrs.length | 0;
				if (!ensureAttrCap(attrCount + len)) return 0;
				firstAttrIdx = attrCount;
				aCount = len;
				for (let i = 0; i < len; ++i) {
					const a = attrs[i];
					const aIdx = attrCount++;
					const aOff = (attrBase >> 2) + aIdx * 10;
					HEAPU32[aOff + 0] = idx;
					HEAPU32[aOff + 1] = (i + 1 < len) ? (aIdx + 1) : 0;

					if (!internString(a.localName || a.name || '')) return 0;
					HEAPU32[aOff + 2] = tmpOff;
					HEAPU32[aOff + 3] = tmpLen;

					if (a.prefix) {
						if (!internString(String(a.prefix))) return 0;
						HEAPU32[aOff + 4] = tmpOff;
						HEAPU32[aOff + 5] = tmpLen;
					} else {
						HEAPU32[aOff + 4] = 0;
						HEAPU32[aOff + 5] = 0;
					}

					if (a.namespaceURI) {
						if (!internString(String(a.namespaceURI))) return 0;
						HEAPU32[aOff + 6] = tmpOff;
						HEAPU32[aOff + 7] = tmpLen;
					} else {
						HEAPU32[aOff + 6] = 0;
						HEAPU32[aOff + 7] = 0;
					}

					if (!writeString(a.value || '')) return 0;
					HEAPU32[aOff + 8] = tmpOff;
					HEAPU32[aOff + 9] = tmpLen;
				}
			}
		} else if (nType === 3 || nType === 4 || nType === 8) {
			if (!writeString(n.nodeValue || '')) return 0;
			txtOff = tmpOff; txtLen = tmpLen;
		} else if (nType === 7) {
			if (!internString(n.target || n.nodeName || '')) return 0;
			nameOff = tmpOff; nameLen = tmpLen;
			if (!writeString(n.data || n.nodeValue || '')) return 0;
			txtOff = tmpOff; txtLen = tmpLen;
		}

		const nOff = (nodeBase >> 2) + idx * 16;
		HEAPU32[nOff + 0] = (mappedType & 0xFF) | ((nodeFlags & 0xFFFF) << 8);
		HEAPU32[nOff + 1] = parentIdx;
		HEAPU32[nOff + 2] = 0;
		HEAPU32[nOff + 3] = 0;
		HEAPU32[nOff + 4] = 0;
		HEAPU32[nOff + 5] = prevSibIdx;
		HEAPU32[nOff + 6] = firstAttrIdx;
		HEAPU32[nOff + 7] = aCount;
		HEAPU32[nOff + 8] = nameOff;
		HEAPU32[nOff + 9] = nameLen;
		HEAPU32[nOff + 10] = pfxOff;
		HEAPU32[nOff + 11] = pfxLen;
		HEAPU32[nOff + 12] = nsOff;
		HEAPU32[nOff + 13] = nsLen;
		HEAPU32[nOff + 14] = txtOff;
		HEAPU32[nOff + 15] = txtLen;

		if (pierce_shadow_dom && nType === 1 && n.shadowRoot) {
			shadowRootsToObserve.push(n.shadowRoot);
			for (let c = n.shadowRoot.lastChild; c; c = c.previousSibling) {
				nodeStack[sp] = c;
				parentStack[sp] = idx;
				++sp;
			}
		}
		if (n.lastChild) {
			for (let c = n.lastChild; c; c = c.previousSibling) {
				nodeStack[sp] = c;
				parentStack[sp] = idx;
				++sp;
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
		observer = new MutationObserver((recs) => {
			reg.enqueueRecords(reg.docs.get(doc_id), recs);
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
		nodeToIdx,
		dirtyQueue: [],
		needsFullRebuild: false,
		dirtyPtr: dirty_ptr,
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
	                                observe_mutations ? 1 : 0, pierce_shadow_dom ? 1 : 0,
	                                static_cast<int>(doc->filter_flags), meta);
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
	return doc->loadFromPackedTrusted(std::move(ctx.data));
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
		bn.subtree_end_idx = static_cast<uint32_t>(i + 1);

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

	bool preorder = (doc->nodes.size() >= 2u);
	for (size_t i = doc->nodes.size(); i > 1u; --i)
	{
		const size_t idx = i - 1u;
		const BrowserNode &bn = doc->nodes[idx];
		if (bn.parent_idx >= idx)
		{
			preorder = false;
			break;
		}
		if (bn.parent_idx != 0)
		{
			BrowserNode &parent = doc->nodes[bn.parent_idx];
			if (bn.subtree_end_idx > parent.subtree_end_idx)
			{
				parent.subtree_end_idx = bn.subtree_end_idx;
			}
		}
	}
	if (preorder)
	{
		for (size_t i = 1; i < doc->nodes.size(); ++i)
		{
			const BrowserNode &bn = doc->nodes[i];
			if ((bn.first_child_idx != 0 && bn.first_child_idx != i + 1u) ||
			    (bn.next_sibling_idx != 0 && bn.next_sibling_idx != bn.subtree_end_idx))
			{
				preorder = false;
				break;
			}
		}
		if (preorder && doc->nodes[1].subtree_end_idx != doc->nodes.size())
		{
			preorder = false;
		}
	}
	doc->is_preorder_contiguous = preorder;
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

bool appendStringToDoc(BrowserDoc *doc, std::string_view sv, uint32_t &outOff, uint32_t &outLen) noexcept
{
	if (sv.empty())
	{
		outOff = 0;
		outLen = 0;
		return true;
	}
	if (sv.size() > browser::kMaxStringBytes || doc->strings.size() > browser::kMaxStringBytes - sv.size())
	{
		return false;
	}
	try
	{
		outOff = static_cast<uint32_t>(doc->strings.size());
		outLen = static_cast<uint32_t>(sv.size());
		doc->strings.insert(doc->strings.end(), sv.begin(), sv.end());
		return true;
	}
	catch (...)
	{
		return false;
	}
}

uint32_t findMatchingAttr(const BrowserDoc *doc, const BrowserNode &bn, std::string_view name, std::string_view ns_uri,
                          uint32_t &outPrevIdx) noexcept
{
	outPrevIdx = 0;
	uint32_t cur = bn.first_attr_idx;
	while (cur != 0 && cur < doc->attrs.size())
	{
		const BrowserAttr &ba = doc->attrs[cur];
		const std::string_view curName = dom::detail::slice(doc, ba.name_off, ba.name_len);
		const std::string_view curNs = dom::detail::slice(doc, ba.ns_uri_off, ba.ns_uri_len);
		if (curName == name && curNs == ns_uri)
		{
			return cur;
		}
		outPrevIdx = cur;
		cur = ba.next_attr_idx;
	}
	return 0;
}

bool commitSnapshot(BrowserDoc *doc, browser::SnapshotData &&snapshot) noexcept
{
	materializeNodes(doc, snapshot);
	materializeAttrs(doc, snapshot.attrs);
	doc->strings = std::move(snapshot.strings);
	doc->doc_node_idx = snapshot.doc_node_idx;
	doc->root_node_idx = snapshot.root_node_idx;
	doc->initial_string_bytes = static_cast<uint32_t>(doc->strings.size());
	doc->initial_attr_count = static_cast<uint32_t>(doc->attrs.size());
	doc->is_html = snapshot.is_html;
	doc->dirty_flag = 0;
	return true;
}

} // namespace

bool BrowserDoc::loadFromPacked(browser::SnapshotData &&snapshot) noexcept
{
	if (!validateSnapshot(snapshot))
	{
		return false;
	}
	return commitSnapshot(this, std::move(snapshot));
}

bool BrowserDoc::loadFromPackedTrusted(browser::SnapshotData &&snapshot) noexcept
{
	if (snapshot.nodes.size() < 2u || snapshot.nodes.size() > browser::kMaxNodes + 1u ||
	    snapshot.attrs.size() > browser::kMaxAttrs + 1u || snapshot.strings.size() > browser::kMaxStringBytes ||
	    snapshot.root_node_idx == 0 || snapshot.root_node_idx >= snapshot.nodes.size() ||
	    snapshot.doc_node_idx >= snapshot.nodes.size())
	{
		return false;
	}
	return commitSnapshot(this, std::move(snapshot));
}

bool BrowserDoc::patchNodeText(uint32_t node_idx, std::string_view new_text) noexcept
{
	if (node_idx == 0 || node_idx >= nodes.size())
	{
		return false;
	}
	BrowserNode &bn = nodes[node_idx];
	if (bn.type != NodeType::Text && bn.type != NodeType::CData && bn.type != NodeType::Comment &&
	    bn.type != NodeType::ProcessingInstruction)
	{
		return false;
	}
	uint32_t off = 0;
	uint32_t len = 0;
	if (!appendStringToDoc(this, new_text, off, len))
	{
		return false;
	}
	bn.text_off = off;
	bn.text_len = len;
	if (bn.type == NodeType::Text || bn.type == NodeType::CData)
	{
		if (isAllAsciiSpace(new_text))
		{
			bn.flags |= browser::kNodeFlagBlank;
		}
		else
		{
			bn.flags &= static_cast<uint16_t>(~browser::kNodeFlagBlank);
		}
	}
	return true;
}

bool BrowserDoc::patchNodeAttr(uint32_t node_idx, std::string_view name, std::string_view prefix,
                               std::string_view ns_uri, std::optional<std::string_view> new_value,
                               uint16_t live_flags) noexcept
{
	if (node_idx == 0 || node_idx >= nodes.size() || name.empty())
	{
		return false;
	}
	BrowserNode &bn = nodes[node_idx];
	if (bn.type != NodeType::Element)
	{
		return false;
	}
	bn.flags = static_cast<uint16_t>((bn.flags & browser::kNodeFlagBlank) |
	                                 (live_flags & static_cast<uint16_t>(~browser::kNodeFlagBlank)));

	uint32_t prevIdx = 0;
	const uint32_t matchIdx = findMatchingAttr(this, bn, name, ns_uri, prevIdx);
	if (!new_value.has_value())
	{
		if (matchIdx != 0)
		{
			const uint32_t nextIdx = attrs[matchIdx].next_attr_idx;
			if (prevIdx == 0)
			{
				bn.first_attr_idx = nextIdx;
			}
			else
			{
				attrs[prevIdx].next_attr_idx = nextIdx;
			}
			if (bn.attr_count > 0)
			{
				--bn.attr_count;
			}
		}
		return true;
	}

	uint32_t valOff = 0;
	uint32_t valLen = 0;
	if (!appendStringToDoc(this, *new_value, valOff, valLen))
	{
		return false;
	}
	if (matchIdx != 0)
	{
		attrs[matchIdx].value_off = valOff;
		attrs[matchIdx].value_len = valLen;
		return true;
	}

	if (attrs.size() >= browser::kMaxAttrs + 1u)
	{
		return false;
	}
	uint32_t nameOff = 0;
	uint32_t nameLen = 0;
	uint32_t pfxOff = 0;
	uint32_t pfxLen = 0;
	uint32_t nsOff = 0;
	uint32_t nsLen = 0;
	if (!appendStringToDoc(this, name, nameOff, nameLen) || !appendStringToDoc(this, prefix, pfxOff, pfxLen) ||
	    !appendStringToDoc(this, ns_uri, nsOff, nsLen))
	{
		return false;
	}
	try
	{
		if (attrs.empty())
		{
			attrs.emplace_back();
		}
		const uint32_t newIdx = static_cast<uint32_t>(attrs.size());
		BrowserAttr ba;
		ba.doc = this;
		ba.owner_idx = node_idx;
		ba.next_attr_idx = bn.first_attr_idx;
		ba.name_off = nameOff;
		ba.name_len = nameLen;
		ba.prefix_off = pfxOff;
		ba.prefix_len = pfxLen;
		ba.ns_uri_off = nsOff;
		ba.ns_uri_len = nsLen;
		ba.value_off = valOff;
		ba.value_len = valLen;
		attrs.push_back(ba);
		bn.first_attr_idx = newIdx;
		++bn.attr_count;
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool BrowserDoc::exceedsArenaBloatLimit() const noexcept
{
	const size_t strLimit = std::max<size_t>(static_cast<size_t>(initial_string_bytes) * 2u, 65536u);
	const size_t attrLimit = std::max<size_t>(static_cast<size_t>(initial_attr_count) * 2u, 1024u);
	return strings.size() > strLimit || attrs.size() > attrLimit;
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
	if (js_try_incremental_sync(doc->js_doc_id, reinterpret_cast<uintptr_t>(doc)) != 0 &&
	    !doc->exceedsArenaBloatLimit())
	{
		doc->dirty_flag = 0;
		return true;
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
	doc->filter_flags = static_cast<uint8_t>((opts.skip_script_style ? 1u : 0u) | (opts.skip_svg ? 2u : 0u) |
	                                         (opts.skip_whitespace_text ? 4u : 0u));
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
