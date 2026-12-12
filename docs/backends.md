[← README](../README.md) · [API Reference](api.md) · [CSS Selectors](css.md) · [XPath 3.1](xpath.md) · [Standards Conformance](conformance.md) · **DOM Backends**

# DOM Backends & Build Configurations

`lxml2-query` abstracts its underlying DOM representation behind [DomBackend.h](../include/DomBackend.h), allowing you to choose the DOM and HTML5 parser backend at compile time without changing your application's query or traversal code.

---

## Table of Contents

- [Backend Matrix](#backend-matrix)
- [Selecting a Backend](#selecting-a-backend)
- [Backend-Specific API & Handle Access](#backend-specific-api--handle-access)
- [CSS Regex Engine (`std::regex` vs. `RE2`)](#css-regex-engine-stdregex-vs-re2)

---

## Backend Matrix

| Configuration | CMake Flags | Preprocessor Macro | HTML5 Parsing | XML & Namespaces | System Dependencies |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **libxml2 (Default)** | `-DLXML2_QUERY_BACKEND=LIBXML2` | `LXQ_BACKEND_LIBXML2` | `libxml2` HTML4/lenient parser | Full XML 1.0 + namespaces | `libxml2` |
| **libxml2 + lexbor HTML5** | `-DLXML2_QUERY_BACKEND=LIBXML2 -DLXML2_QUERY_HTML5=ON` | `LXQ_BACKEND_LIBXML2`, `LXQ_HAS_HTML5` | Full WHATWG HTML5 (`lexbor` → `libxml2` tree) | Full XML 1.0 + namespaces | `libxml2` (`lexbor` auto-fetched via CPM) |
| **lexbor (Standalone)** | `-DLXML2_QUERY_BACKEND=LEXBOR` | `LXQ_BACKEND_LEXBOR` | Native WHATWG HTML5 (`lexbor` DOM) | HTML5 / basic XML | **Zero system deps** (`lexbor` auto-fetched via CPM) |
| **Browser / WASM** | `-DLXML2_QUERY_BACKEND=BROWSER` | `LXQ_BACKEND_BROWSER` | Browser `DOMParser` / live DOM snapshot | Full XML + namespaces via `DOMParser` / live DOM | **Zero native deps** (Emscripten WASM + browser DOM) |

---

## Selecting a Backend

### 1. Default `libxml2` Backend

Best when you need full XML 1.0 support, DTD/PI handling, XML namespaces, or already link against `libxml2`.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
```

### 2. `libxml2` + WHATWG HTML5 Parser (`LXML2_QUERY_HTML5=ON`)

Uses `lexbor` as a spec-compliant WHATWG HTML5 parser in `Document::parse` / `Document::parseMemory`, then materializes a `libxml2` DOM tree so all `libxml2`-specific APIs, XML parsing (`parseXml` / `parseXmlMemory`), and full XPath 3.1 features remain available.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_HTML5=ON
```

Handles WHATWG edge cases automatically: implied `<tbody>`/`<colgroup>`, `<head>`/`<body>` normalization, foster-parenting, adoption agency algorithm, `<template>` fragment isolation, and foreign SVG/MathML namespaces.

### 3. Standalone `lexbor` Backend (`LXML2_QUERY_BACKEND=LEXBOR`)

Replaces `libxml2` at compile time with `lexbor` as the native DOM storage and parser. Ideal for HTML5-first pipelines or environments where you want zero external system library dependencies (`lexbor` is fetched automatically via CPM if not installed).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_BACKEND=LEXBOR
```

> [!TIP]
> Cross-backend behavioral parity is continuously verified by [BackendParityTest.cpp](../tests/BackendParityTest.cpp) and CI's `lexbor-backend` job.

### 4. Browser / WebAssembly Backend (`LXML2_QUERY_BACKEND=BROWSER`)

Packs a live browser DOM (or `DOMParser` output) into a cache-contiguous flat snapshot arena (`BrowserDoc`) inside WASM linear memory, avoiding repeated JS/WASM boundary crossings during CSS and XPath queries.

```bash
emcmake cmake -S tests/browser_e2e -B build-browser-e2e -DCMAKE_BUILD_TYPE=Release
cmake --build build-browser-e2e --parallel
```

- **Embind JS Bindings (`-DLXML2_QUERY_BROWSER_EMBIND=ON`)**: Exposes `LxqDocument` (`attach`, `parseHtml`, `parseXml`, `root`, `find`, `findFirst`, `findXPath`, `evaluateXPathString`, `isStale`, `sync`, `syncIfStale`, `setAutoSync`, `autoSync`) and `LxqNode` (`toJsVal`, `shadowRoot`, `text`, `tagName`, `attribute`, `find`, `findFirst`, `findXPath`, etc.).
- **Attach & Subtree Filtering Options (`BrowserAttachOptions` / JS options object)**:
  - `observe_mutations` / `observeMutations` (default `true`): Tracks DOM mutations via `MutationObserver` + synchronous `takeRecords()`.
  - `pierce_shadow_dom` / `pierceShadowDom` (default `false`): Traverses and observes open `shadowRoot` trees.
  - `auto_sync` / `autoSync` (default `false`): Automatically syncs stale snapshots on `Document::Find`, `FindFirst`, `EvaluateXPath`, `FindXPath`, `root()`, `documentNode()`, and `LxqDocument.root()`.
  - `skip_script_style` / `skipScriptStyle` (default `false`): Excludes `<script>` and `<style>` subtrees from the snapshot.
  - `skip_svg` / `skipSvg` (default `false`): Excludes `<svg>` / SVG-namespace subtrees from the snapshot.
  - `skip_whitespace_text` / `skipWhitespaceText` (default `false`): Excludes ASCII-whitespace-only text nodes from the snapshot.
- **Incremental Dirty-Subtree Sync**: `characterData` and `attributes` mutations are queued with a JS `WeakMap` (`jsNode → nodeIdx`) and patched in-place into `BrowserDoc` (preserving node indices and pre-order layout). Mutations involving `childList`, `> 64` dirty records, `> 10%` of snapshot nodes, or `> 2x` arena growth fall back cleanly to a full snapshot rebuild.
- **Snapshot Validation**: Untrusted snapshots passed to `Document::fromBrowserSnapshot()` undergo full structural and cycle validation (`validateSnapshot()`), while internal `attachDom()` / `sync()` packs use a fast trusted bounds-checked path.
- **XPath Fast Paths**: Uses zero-allocation `std::string_view` node-test matching, inline simple attribute predicates (`[@attr='val']`, `[@attr]`), O(1) pre-order document-order comparison, and linear flat-array descendant scans (`forEachDescendant`).
- **Headless Chrome E2E & Benchmarks**:

```bash
node tests/browser_e2e/run_browser_e2e.mjs build-browser-e2e
node tests/browser_e2e/run_browser_bench.mjs build-browser-e2e
```

Measured headless Chrome median latencies across structured card subtrees:

| Operation | ~180 nodes | ~1,800 nodes | ~9,000 nodes |
|---|---:|---:|---:|
| `attach` + `delete` | 0.300 ms | 2.500 ms | 15.600 ms |
| Warm CSS (`lxq` / native) | 0.100 / 0.000 ms | 0.300 / 0.000 ms | 1.100 / 0.000 ms |
| Warm XPath elem (`lxq` / native) | 0.100 / 0.000 ms | 0.300 / 0.300 ms | 1.100 / 2.100 ms |
| Warm XPath text (`lxq` / native) | 0.100 / 0.100 ms | 0.200 / 0.300 ms | 0.600 / 1.100 ms |
| `charData` mut + `syncIfStale` + CSS | 0.000 ms | 0.200 ms | 0.700 ms |
| `attr` mut + `syncIfStale` + CSS | 0.000 ms | 0.200 ms | 0.700 ms |

---

## Backend-Specific API & Handle Access

The public `Document`, `Node`, `QueryResult`, and `Helpers.h` APIs are backend-agnostic. When you need raw pointer access, prefer the portable `lxq::NativeDocPtr` / `lxq::NativeNodePtr` aliases:

```cpp
lxq::NativeDocPtr nativeDoc = doc.getNativeDoc();
lxq::NativeNodePtr nativeRoot = doc.getNativeRoot();
lxq::NativeNodePtr rawNode = node.getRaw();
```

`libxml2`-typed convenience accessors (`Document::getDoc()`, `Document::getRoot()`, `Node::NodeType()`, `EnsureLibXmlInit()`) are guarded by `#ifdef LXQ_BACKEND_LIBXML2`. Use `Node::GetNodeType()` (`lxq::NodeType` enum) for portable node-type checks across both backends.

---

## CSS Regex Engine (`std::regex` vs. `RE2`)

By default, CSS regex pseudo-classes and attribute matchers (`:matches()`, `:matches-own()`, `[attr#=/regex/]`) use `std::regex`. To guarantee linear-time ($O(n)$) matching and eliminate catastrophic backtracking (ReDoS) on untrusted patterns, enable Google RE2 for CSS selectors:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_CSS_RE2=ON
```

This defines `LXQ_CSS_USE_RE2` (XPath 3.1 `fn:matches` / `fn:replace` / `fn:tokenize` always use `re2` when `LXML2_QUERY_XPATH3=ON`).
