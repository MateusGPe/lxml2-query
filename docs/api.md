# `Node` and `QueryResult` API Reference

This document covers the C++ DOM wrapper and query-result types declared in [Node.h](file:///c:/Users/gu255518/lxml2-query/include/Node.h) and [QueryResult.h](file:///c:/Users/gu255518/lxml2-query/include/QueryResult.h).

---

## `Node`

`Node` is a lightweight, non-owning wrapper around a `libxml2` `xmlNodePtr`. All methods are safe to call on an empty/null `Node` (`Node(nullptr)`): methods returning `std::optional` return `std::nullopt`, count methods return `0`, boolean methods return `false`, and query methods return an empty `QueryResult`.

> [!NOTE]
> `Node` does not own the underlying `xmlNodePtr`; the parent `Document` must outlive any `Node` or `QueryResult` referencing its tree.

### Validity & Raw Access

| Method | Signature | Description |
| :--- | :--- | :--- |
| `valid()` | `bool valid() const noexcept` | Returns `true` if the underlying `xmlNodePtr` is non-null. |
| `getRaw()` | `xmlNodePtr getRaw() const noexcept` | Returns the underlying `xmlNodePtr`. |
| `operator xmlNodePtr()` | `operator xmlNodePtr() const noexcept` | Implicit conversion to `xmlNodePtr`. |
| `operator()()` | `xmlNodePtr operator()() const noexcept` | Function-call shorthand returning the underlying `xmlNodePtr`. |
| `operator==` / `operator!=` | `bool operator==(const Node &) const noexcept` | Compares underlying `xmlNodePtr` pointers for identity equality. |

### Node Type & Predicates

| Method | Signature | Description |
| :--- | :--- | :--- |
| `NodeType()` | `std::optional<xmlElementType> NodeType() const noexcept` | `libxml2` node type enum (`XML_ELEMENT_NODE`, `XML_TEXT_NODE`, etc.), or `std::nullopt` if null. |
| `IsElement()` | `bool IsElement() const noexcept` | Returns `true` if `NodeType() == XML_ELEMENT_NODE`. |
| `IsText()` | `bool IsText() const noexcept` | Returns `true` if `NodeType() == XML_TEXT_NODE`. |
| `IsComment()` | `bool IsComment() const noexcept` | Returns `true` if `NodeType() == XML_COMMENT_NODE`. |
| `IsCData()` | `bool IsCData() const noexcept` | Returns `true` if `NodeType() == XML_CDATA_SECTION_NODE`. |
| `IsDocument()` | `bool IsDocument() const noexcept` | Returns `true` if the node is an XML or HTML document node. |
| `IsEmpty()` | `bool IsEmpty() const` | Returns `true` if null or an element with no element/non-blank text children (`NodeIsEmpty`). |

### Tree Navigation

Element-centric navigation methods filter for `XML_ELEMENT_NODE` siblings/children (text and comment nodes are skipped), except `Parent()`, which returns `node_->parent` directly if non-null. Raw node-level methods (`FirstChild`, `LastChild`, `NextNode`, `PrevNode`, `ChildNodes`) include all DOM node types (text, comments, CDATA, elements).

| Method | Signature | Description |
| :--- | :--- | :--- |
| `Parent()` | `std::optional<Node> Parent() const` | Parent node, or `std::nullopt` if null/root. |
| `ParentElement()` | `std::optional<Node> ParentElement() const` | Parent node only if it is an `XML_ELEMENT_NODE`, else `std::nullopt`. |
| `Root()` | `std::optional<Node> Root() const` | Document root element (`xmlDocGetRootElement`), or `std::nullopt` if null. |
| `Ancestors()` | `QueryResult Ancestors() const` | All ancestor elements from immediate parent element up to root. |
| `Descendants()` | `QueryResult Descendants() const` | All descendant elements in pre-order traversal. |
| `NextSibling()` | `std::optional<Node> NextSibling() const` | Next element sibling. |
| `PrevSibling()` | `std::optional<Node> PrevSibling() const` | Previous element sibling. |
| `NextSiblings()` | `QueryResult NextSiblings() const` | All following element siblings. |
| `PrevSiblings()` | `QueryResult PrevSiblings() const` | All preceding element siblings. |
| `Siblings()` | `QueryResult Siblings() const` | All element siblings (excluding `this`). |
| `Children()` | `QueryResult Children() const` | All direct element children. |
| `ChildAt(i)` | `std::optional<Node> ChildAt(std::size_t i) const` | 0-based `i`-th direct element child. |
| `ChildNum()` | `unsigned long ChildNum() const` | Number of direct element children (`xmlChildElementCount`). |
| `FirstElementChild()` | `std::optional<Node> FirstElementChild() const` | First direct element child. |
| `LastElementChild()` | `std::optional<Node> LastElementChild() const` | Last direct element child. |
| `FirstChild()` | `std::optional<Node> FirstChild() const` | First direct child of any node type. |
| `LastChild()` | `std::optional<Node> LastChild() const` | Last direct child of any node type. |
| `NextNode()` | `std::optional<Node> NextNode() const` | Next sibling of any node type. |
| `PrevNode()` | `std::optional<Node> PrevNode() const` | Previous sibling of any node type. |
| `ChildNodes()` | `QueryResult ChildNodes() const` | All direct children of any node type. |
| `Closest(selector)` | `std::optional<Node> Closest(std::string_view) const` / `(const SelectorPtr &) const` | Walks upward from `this` (inclusive) through ancestors and returns the first matching `Node`. |

### Text, Tag, Namespaces, Attributes & Serialization

| Method | Signature | Description |
| :--- | :--- | :--- |
| `TagName()` | `std::optional<std::string> TagName() const` | Lowercased element tag name (returns `std::nullopt` for non-element or null nodes). |
| `LocalName()` | `std::optional<std::string> LocalName() const` | Element local name preserving original case (returns `std::nullopt` for non-element or null nodes). |
| `Prefix()` | `std::optional<std::string> Prefix() const` | Namespace prefix if present on the element. |
| `NamespaceUri()` | `std::optional<std::string> NamespaceUri() const` | Namespace URI if present on the element. |
| `Text()` | `std::optional<std::string> Text() const` | Full subtree text content (`NodeText`). |
| `OwnText()` | `std::optional<std::string> OwnText() const` | Direct child text nodes only (`NodeOwnText`). |
| `TextNormalized()` | `std::optional<std::string> TextNormalized() const` | `Text()` with HTML whitespace normalized (`normalizeHtmlText`). |
| `OwnTextNormalized()` | `std::optional<std::string> OwnTextNormalized() const` | `OwnText()` with HTML whitespace normalized (`normalizeHtmlText`). |
| `Content()` | `std::optional<std::string> Content() const` | Raw `xmlNodeGetContent` string for any node type (text, comment, CDATA, element, etc.). |
| `OuterHtml()` | `std::optional<std::string> OuterHtml() const` | Serialized markup of this node and its subtree (HTML or XML depending on document type). |
| `InnerHtml()` | `std::optional<std::string> InnerHtml() const` | Serialized markup of all direct child nodes. |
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
| `EvaluateXPath(expr, ...)` | `XdmValue EvaluateXPath(...) const` | *(When `LXQ_HAS_XPATH3` is defined)* Evaluates an XPath 3.1 expression with `this` as the context item. |
| `FindXPath(expr)` | `QueryResult FindXPath(...) const` | *(When `LXQ_HAS_XPATH3` is defined)* Evaluates an XPath 3.1 expression and converts node results to `QueryResult`. |

---

## `QueryResult`

`QueryResult` is an ordered, non-owning collection of `xmlNodePtr` results returned by `Document::Find`, `Node::Find`, `Node::Children`, `Node::Siblings`, `Document::FindXPath`, etc.

### Element Access & Size

| Method | Signature | Description |
| :--- | :--- | :--- |
| `size()` | `std::size_t size() const noexcept` | Number of matched nodes. |
| `empty()` | `bool empty() const noexcept` | Returns `true` if `size() == 0`. |
| `front()` | `std::optional<Node> front() const` | First matched `Node`, or `std::nullopt` if empty. |
| `back()` | `std::optional<Node> back() const` | Last matched `Node`, or `std::nullopt` if empty. |
| `at(i)` / `operator[](i)` | `std::optional<Node> at(std::size_t i) const` | Bounds-checked access returning `std::nullopt` if `i >= size()`. |
| `toVector()` | `std::vector<Node> toVector() const` | Materializes all results as a `std::vector<Node>`. |
| `operator()()` | `const NodeSet &operator()() const` | Lazily builds and returns a `std::set<xmlNodePtr>` (`NodeSet`) of matched pointers. |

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
| `QueryResult::Find(node, selector)` | `static QueryResult Find(xmlNodePtr, ...)` | Static helper to run a CSS selector on a raw `xmlNodePtr`. |
