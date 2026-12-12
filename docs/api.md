[← README](../README.md) · **API Reference** · [CSS Selectors](css.md) · [XPath 3.1](xpath.md) · [Standards Conformance](conformance.md) · [DOM Backends](backends.md)

# `Document`, `Node`, `QueryResult` & `Helpers` API Reference

This document covers the C++ DOM wrapper, query-result, and zero-allocation traversal APIs declared in [Document.h](../include/Document.h), [Node.h](../include/Node.h), [QueryResult.h](../include/QueryResult.h), and [Helpers.h](../include/Helpers.h).

---

## Table of Contents

- [`Document`](#document)
- [`Node`](#node)
- [`QueryResult`](#queryresult)
- [Zero-Allocation Low-Level Helpers (`Helpers.h`)](#zero-allocation-low-level-helpers-helpersh)

---

## `Document`

`Document` owns the underlying native DOM tree (`lxq::NativeDocPtr`: `xmlDocPtr` under `LXQ_BACKEND_LIBXML2`, `lxb_dom_document_t*` under `LXQ_BACKEND_LEXBOR`, or `lxq::BrowserDoc*` under `LXQ_BACKEND_BROWSER`). It is non-copyable and movable.

### Parsing & Validity

| Method | Signature | Description |
| :--- | :--- | :--- |
| `parse` / `parseMemory` | `bool parse(std::string_view input)` | Parses an HTML document (uses WHATWG `lexbor` when `LXQ_HAS_HTML5` or `LXQ_BACKEND_LEXBOR` is enabled). |
| `parseXml` / `parseXmlMemory` | `bool parseXml(std::string_view input)` | Parses an XML document (preserving case-sensitivity and XML namespaces). |
| `isValid` | `bool isValid() const noexcept` | Returns `true` if the document and its root element are non-null. |
| `isHtml` | `bool isHtml() const noexcept` | Returns `true` if the parsed tree is an HTML document. |

### Root, Document Node & Native Handles

| Method | Signature | Description |
| :--- | :--- | :--- |
| `root` | `std::optional<Node> root() const noexcept` | Returns the root element as a `Node`, or `std::nullopt` if uninitialized. Triggers `autoSync` when enabled under `LXQ_BACKEND_BROWSER`. |
| `documentNode` | `std::optional<Node> documentNode() const noexcept` | Returns the document node itself (`lxq::NodeType::Document` / `HtmlDocument`) as a `Node`. Triggers `autoSync` when enabled under `LXQ_BACKEND_BROWSER`. |
| `getNativeRoot` | `lxq::NativeNodePtr getNativeRoot() const noexcept` | Portable raw pointer to the root element (non-syncing). |
| `getNativeDoc` | `lxq::NativeDocPtr getNativeDoc() const noexcept` | Portable raw pointer to the native document (non-syncing). |
| `getRoot` / `getDoc` | `xmlNodePtr getRoot()` / `xmlDocPtr getDoc()` | *(Only when `LXQ_BACKEND_LIBXML2` is defined)* `libxml2`-typed raw accessors. |

### Querying

| Method | Signature | Description |
| :--- | :--- | :--- |
| `Find` | `QueryResult Find(std::string_view) const` / `(const SelectorPtr &) const` | Evaluates a CSS selector from the document root. |
| `FindFirst` | `std::optional<Node> FindFirst(std::string_view) const` / `(const SelectorPtr &) const` | Short-circuiting CSS query returning the first matching element in document order. |
| `EvaluateXPath` | `XdmValue EvaluateXPath(std::string_view, ...) const` | *(When `LXQ_HAS_XPATH3`)* Evaluates an XPath 3.1 expression with the document node as context. |
| `FindXPath` | `QueryResult FindXPath(std::string_view) const` / `(const XPathExprPtr &) const` | *(When `LXQ_HAS_XPATH3`)* Evaluates an XPath 3.1 expression and converts element results to `QueryResult`. |

### Browser Backend Lifecycle & Sync (`LXQ_BACKEND_BROWSER`)

| Method | Signature | Description |
| :--- | :--- | :--- |
| `fromBrowserDom` | `static Document fromBrowserDom(emscripten::val dom_node, const BrowserAttachOptions &opts)` | *(Emscripten)* Snapshots a live browser DOM node with mutation observation, shadow-DOM piercing, `autoSync`, and subtree filtering options. |
| `fromBrowserSnapshot` | `static Document fromBrowserSnapshot(lxq::browser::SnapshotData &&snapshot)` | Materializes a `Document` from a packed snapshot after full structural/cycle validation. |
| `isStale` | `bool isStale() const noexcept` | Returns `true` if `MutationObserver` (including synchronous `takeRecords()`) or `markStale()` recorded pending changes. |
| `sync` / `syncIfStale` | `bool sync()` / `bool syncIfStale()` | Synchronizes the snapshot with the live DOM (patching `characterData` / `attributes` in-place when eligible, or rebuilding on `childList` / threshold overflow). |
| `setAutoSync` / `autoSync` | `void setAutoSync(bool) noexcept` / `bool autoSync() const noexcept` | Enables or queries automatic `syncIfStale()` on `Find`, `FindFirst`, `EvaluateXPath`, `FindXPath`, `root()`, and `documentNode()`. |
| `toJsVal` | `emscripten::val toJsVal() const` | *(Emscripten)* Returns the underlying live JS `Document` / root `Node`. |

---

## `Node`

`Node` is a lightweight, non-owning wrapper around an `lxq::NativeNodePtr`. All methods are safe to call on an empty/null `Node` (`Node(nullptr)`): methods returning `std::optional` return `std::nullopt`, count methods return `0`, boolean methods return `false`, `std::string_view` getters return `{}` (`empty()`), and query methods return an empty `QueryResult`.

> [!NOTE]
> `Node` does not own the underlying native pointer; the parent `Document` must outlive any `Node` or `QueryResult` referencing its tree.

### Validity & Raw Access

| Method | Signature | Description |
| :--- | :--- | :--- |
| `valid()` | `bool valid() const noexcept` | Returns `true` if the underlying `lxq::NativeNodePtr` is non-null. |
| `getRaw()` | `lxq::NativeNodePtr getRaw() const noexcept` | Returns the underlying native node pointer. |
| `operator lxq::NativeNodePtr()` | `operator lxq::NativeNodePtr() const noexcept` | Implicit conversion to `lxq::NativeNodePtr`. |
| `operator()()` | `lxq::NativeNodePtr operator()() const noexcept` | Function-call shorthand returning the underlying native pointer. |
| `operator==` / `operator!=` | `bool operator==(const Node &) const noexcept` | Identity comparison (also supports direct comparison with `lxq::NativeNodePtr`). |

### Node Type & Zero-Allocation Predicates

| Method | Signature | Description |
| :--- | :--- | :--- |
| `GetNodeType()` | `lxq::NodeType GetNodeType() const noexcept` | Portable backend-agnostic node type enum (`Element`, `Text`, `Comment`, `CData`, `Document`, `HtmlDocument`, `Namespace`, etc.). |
| `NodeType()` | `std::optional<xmlElementType> NodeType() const noexcept` | *(Only when `LXQ_BACKEND_LIBXML2`)* `libxml2` node type enum, or `std::nullopt` if null. |
| `IsElement()` | `bool IsElement() const noexcept` | Returns `true` if `GetNodeType() == lxq::NodeType::Element`. |
| `IsText()` | `bool IsText() const noexcept` | Returns `true` if `GetNodeType() == lxq::NodeType::Text`. |
| `IsComment()` | `bool IsComment() const noexcept` | Returns `true` if `GetNodeType() == lxq::NodeType::Comment`. |
| `IsCData()` | `bool IsCData() const noexcept` | Returns `true` if `GetNodeType() == lxq::NodeType::CData`. |
| `IsDocument()` | `bool IsDocument() const noexcept` | Returns `true` if the node is an XML or HTML document node. |
| `IsNamespace()` | `bool IsNamespace() const noexcept` | Returns `true` if `GetNodeType() == lxq::NodeType::Namespace`. |
| `IsBlank()` | `bool IsBlank() const noexcept` | Zero-alloc check returning `true` for whitespace-only text/blank nodes. |
| `IsHtml()` | `bool IsHtml() const noexcept` | Returns `true` if the owning document is an HTML document. |
| `IsTag(name)` | `bool IsTag(std::string_view name) const noexcept` | Zero-alloc tag name comparison (ASCII case-insensitive in HTML). |
| `HasChildren()` | `bool HasChildren() const noexcept` | Returns `true` if the node has any direct child node. |
| `HasElementChildren()` | `bool HasElementChildren() const noexcept` | Returns `true` if the node has at least one direct element child. |
| `IsEmpty()` | `bool IsEmpty() const` | Returns `true` if null or an element with no element/non-blank text children (`NodeIsEmpty`). |

### Tree Navigation & Structural Helpers

Element-centric navigation methods filter for element nodes (text and comment nodes are skipped), except `Parent()`, which returns the immediate parent node directly. Raw node-level methods (`FirstChild`, `LastChild`, `NextNode`, `PrevNode`, `ChildNodes`) include all DOM node types (text, comments, CDATA, elements).

| Method | Signature | Description |
| :--- | :--- | :--- |
| `Parent()` | `std::optional<Node> Parent() const` | Parent node, or `std::nullopt` if null/root. |
| `ParentElement()` | `std::optional<Node> ParentElement() const` | Parent node only if it is an element, else `std::nullopt`. |
| `Root()` | `std::optional<Node> Root() const` | Document root element, or `std::nullopt` if null. |
| `DocumentNode()` | `std::optional<Node> DocumentNode() const noexcept` | Owning document node (`Document` / `HtmlDocument`), or `std::nullopt`. |
| `Ancestors()` | `QueryResult Ancestors() const` | All ancestor elements from immediate parent element up to root. |
| `Descendants()` | `QueryResult Descendants() const` | All descendant elements in pre-order traversal. |
| `NextSibling()` | `std::optional<Node> NextSibling() const` | Next element sibling. |
| `PrevSibling()` | `std::optional<Node> PrevSibling() const` | Previous element sibling. |
| `NextSiblings()` | `QueryResult NextSiblings() const` | All following element siblings. |
| `PrevSiblings()` | `QueryResult PrevSiblings() const` | All preceding element siblings. |
| `Siblings()` | `QueryResult Siblings() const` | All element siblings (excluding `this`). |
| `Children()` | `QueryResult Children() const` | All direct element children. |
| `ChildAt(i)` | `std::optional<Node> ChildAt(std::size_t i) const` | 0-based `i`-th direct element child. |
| `ChildNum()` | `unsigned long ChildNum() const` | Number of direct element children. |
| `ElementIndex()` | `std::optional<std::size_t> ElementIndex() const noexcept` | 0-based index of this element among its parent's element children. |
| `Depth()` | `std::size_t Depth() const noexcept` | Nesting depth from the document root (returns `0` if null). |
| `FirstElementChild()` | `std::optional<Node> FirstElementChild() const` | First direct element child. |
| `LastElementChild()` | `std::optional<Node> LastElementChild() const` | Last direct element child. |
| `FirstChild()` | `std::optional<Node> FirstChild() const` | First direct child of any node type. |
| `LastChild()` | `std::optional<Node> LastChild() const` | Last direct child of any node type. |
| `NextNode()` | `std::optional<Node> NextNode() const` | Next sibling of any node type. |
| `PrevNode()` | `std::optional<Node> PrevNode() const` | Previous sibling of any node type. |
| `ChildNodes()` | `QueryResult ChildNodes() const` | All direct children of any node type. |
| `Closest(selector)` | `std::optional<Node> Closest(std::string_view) const` / `(const SelectorPtr &) const` | Walks upward from `this` (inclusive) through ancestors and returns the first matching `Node`. |

### Zero-Allocation Traversal & Attribute Iteration

All `ForEach*` methods accept a callable `fn`. If `fn` returns a `bool`-convertible value, returning `false` short-circuits traversal immediately; `void` callbacks visit every matching item without allocating intermediate containers.

| Method | Signature | Description |
| :--- | :--- | :--- |
| `ForEachChild(fn)` | `template <typename Fn> void ForEachChild(Fn &&fn) const` | Iterates direct child nodes of any type (`fn(Node)`). |
| `ForEachChildReverse(fn)` | `template <typename Fn> void ForEachChildReverse(Fn &&fn) const` | Iterates direct child nodes in reverse order (`fn(Node)`). |
| `ForEachElementChild(fn)` | `template <typename Fn> void ForEachElementChild(Fn &&fn) const` | Iterates direct element children (`fn(Node)`). |
| `ForEachElementChildReverse(fn)` | `template <typename Fn> void ForEachElementChildReverse(Fn &&fn) const` | Iterates direct element children in reverse order (`fn(Node)`). |
| `ForEachDescendant(fn)` | `template <typename Fn> void ForEachDescendant(Fn &&fn) const` | Pre-order traversal of all descendant nodes of any type (`fn(Node)`). |
| `ForEachElementDescendant(fn)` | `template <typename Fn> void ForEachElementDescendant(Fn &&fn) const` | Pre-order traversal of all descendant element nodes (`fn(Node)`). |
| `ForEachAttribute(fn)` | `template <typename Fn> void ForEachAttribute(Fn &&fn) const` | Iterates element attributes as `(std::string_view name, std::string_view value)` without allocating `std::string`s. |

### Text, Tag, Namespaces, Attributes & Serialization

| Method | Signature | Description |
| :--- | :--- | :--- |
| `TagName()` | `std::optional<std::string> TagName() const` | Lowercased element tag name (returns `std::nullopt` for non-element or null nodes). |
| `LocalName()` | `std::optional<std::string> LocalName() const` | Element local name preserving original case (returns `std::nullopt` for non-element or null nodes). |
| `LocalNameView()` | `std::string_view LocalNameView() const noexcept` | Zero-alloc view of the element's local name (`{}` if non-element or null). |
| `Prefix()` | `std::optional<std::string> Prefix() const` | Namespace prefix if present on the element. |
| `NamespaceUri()` | `std::optional<std::string> NamespaceUri() const` | Namespace URI if present on the element. |
| `Text()` | `std::optional<std::string> Text() const` | Full subtree text content (`NodeText`). |
| `OwnText()` | `std::optional<std::string> OwnText() const` | Direct child text nodes only (`NodeOwnText`). |
| `TextNormalized()` | `std::optional<std::string> TextNormalized() const` | `Text()` with HTML whitespace normalized (`normalizeHtmlText`). |
| `OwnTextNormalized()` | `std::optional<std::string> OwnTextNormalized() const` | `OwnText()` with HTML whitespace normalized (`normalizeHtmlText`). |
| `Content()` | `std::optional<std::string> Content() const` | Raw text/content string for any node type (text, comment, CDATA, element, etc.). |
| `TextData()` | `std::string_view TextData() const noexcept` | Zero-alloc view of a text/comment/CDATA node's character data. |
| `OuterHtml()` | `std::optional<std::string> OuterHtml() const` | Serialized markup of this node and its subtree (HTML or XML depending on document type). |
| `InnerHtml()` | `std::optional<std::string> InnerHtml() const` | Serialized markup of all direct child nodes. |
| `OuterXml()` | `std::optional<std::string> OuterXml() const` | Explicit XML serialization of this node and its subtree. |
| `InnerXml()` | `std::optional<std::string> InnerXml() const` | Explicit XML serialization of all direct child nodes. |
| `Attribute(key)` | `std::optional<std::string> Attribute(std::string_view key) const` | Value of attribute `key` (or `std::nullopt` if absent). |
| `Id()` | `std::optional<std::string> Id() const` | Shorthand for `Attribute("id")`. |
| `Attributes()` | `AttributeList Attributes() const` | `std::unordered_map<std::string, std::string>` of all attributes on the element. |
| `HasAttribute(key)` | `bool HasAttribute(std::string_view key) const` | Returns `true` if attribute `key` is present. |
| `HasClass(className)` | `bool HasClass(std::string_view className) const` | Returns `true` if the `class` attribute includes `className`. |
| `Classes()` | `std::vector<std::string> Classes() const` | Whitespace-split tokens of the `class` attribute. |

### Querying

| Method | Signature | Description |
| :--- | :--- | :--- |
| `Find(selector)` | `QueryResult Find(std::string_view) const` / `(const SelectorPtr &) const` | Evaluates a CSS selector scoped to this node (`:scope` matches `this`). |
| `FindFirst(selector)` | `std::optional<Node> FindFirst(std::string_view) const` / `(const SelectorPtr &) const` | Short-circuiting scoped CSS search returning the first matching descendant. |
| `Matches(selector)` | `bool Matches(std::string_view) const` / `(const SelectorPtr &) const` | Returns `true` if this node itself matches the CSS selector. |
| `EvaluateXPath(expr, ...)` | `XdmValue EvaluateXPath(...) const` | *(When `LXQ_HAS_XPATH3` is defined)* Evaluates an XPath 3.1 expression with `this` as the context item. |
| `FindXPath(expr)` | `QueryResult FindXPath(...) const` | *(When `LXQ_HAS_XPATH3` is defined)* Evaluates an XPath 3.1 expression and converts node results to `QueryResult`. |

---

## `QueryResult`

`QueryResult` is an ordered, non-owning collection of `lxq::NativeNodePtr` results returned by `Document::Find`, `Node::Find`, `Node::Children`, `Node::Siblings`, `Document::FindXPath`, etc.

### Element Access & Size

| Method | Signature | Description |
| :--- | :--- | :--- |
| `size()` | `std::size_t size() const noexcept` | Number of matched nodes. |
| `empty()` | `bool empty() const noexcept` | Returns `true` if `size() == 0`. |
| `front()` | `std::optional<Node> front() const` | First matched `Node`, or `std::nullopt` if empty. |
| `back()` | `std::optional<Node> back() const` | Last matched `Node`, or `std::nullopt` if empty. |
| `at(i)` / `operator[](i)` | `std::optional<Node> at(std::size_t i) const` | Bounds-checked access returning `std::nullopt` if `i >= size()`. |
| `toVector()` | `std::vector<Node> toVector() const` | Materializes all results as a `std::vector<Node>`. |
| `operator()()` | `const NodeSet &operator()() const` | Lazily builds and returns a `std::set<lxq::NativeNodePtr>` (`NodeSet`) of matched pointers. |

### Iteration

`QueryResult` provides a `std::random_access_iterator_tag` const iterator (`begin()`, `end()`, `cbegin()`, `cend()`). Dereferencing (`*it` or `it[n]`) yields a `Node` value (`Node(*iter_)`).

```cpp
for (Node node : doc.Find("div.item > a")) {
    if (auto href = node.Attribute("href")) {
        // ...
    }
}
```

### Sub-Querying

| Method | Signature | Description |
| :--- | :--- | :--- |
| `Find(selector)` | `QueryResult Find(std::string_view) const` / `(const SelectorPtr &) const` | Runs a CSS selector across every node in this `QueryResult`, returning deduplicated matches in traversal order. |
| `QueryResult::Find(node, selector)` | `static QueryResult Find(lxq::NativeNodePtr, ...)` | Static helper to run a CSS selector on a raw `lxq::NativeNodePtr`. |

---

## Zero-Allocation Low-Level Helpers (`Helpers.h`)

For crawlers, serializers, and high-throughput pipelines operating directly on `lxq::NativeNodePtr` without constructing `Node` wrappers, [Helpers.h](../include/Helpers.h) exposes inline traversal and string-view primitives:

* `forEachChild(node, fn)` / `forEachChildReverse(node, fn)`
* `forEachElementChild(node, fn)` / `forEachElementChildReverse(node, fn)`
* `forEachDescendant(root, fn)` / `forEachElementDescendant(root, fn)`
* `forEachAttribute(node, fn)` — invokes `fn(std::string_view name, std::string_view value)`
* `pushElementChildrenReverse(cur, stack)` — stack helper for custom iterative DFS traversals
* `forEachAsciiToken(text, fn)` — zero-allocation ASCII whitespace tokenizer
