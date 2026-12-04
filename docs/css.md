[← README](../README.md) · [API Reference](api.md) · **CSS Selectors** · [XPath 3.1](xpath.md) · [Standards Conformance](conformance.md) · [DOM Backends](backends.md)

# CSS Selectors Reference

**lxml2-query** implements a CSS Selectors engine (Levels 1–4 plus select CSS5 draft and non-standard text-matching pseudo-classes) over `libxml2` and `lexbor` HTML/XML DOM trees.

> [!NOTE]
> Verified against **346** vendored pure-DOM conformance cases from WPT, `soupsieve`, and `css-select` (**249 passing**, 92 tracked xfails, 5 skipped). See [Standards Conformance](conformance.md) for details.

---

## Table of Contents

1. [C++ Entry Points & Lifecycle](#c-entry-points--lifecycle)
2. [Basic & Namespace Selectors](#basic--namespace-selectors)
3. [Attribute Selectors](#attribute-selectors)
4. [Combinators](#combinators)
5. [Pseudo-classes](#pseudo-classes)
6. [Escaping & UTF-8 Support](#escaping--utf-8-support)
7. [Limits & Resource Bounds](#limits--resource-bounds)
8. [Caveats & Behavioral Notes](#caveats--behavioral-notes)
9. [Unsupported Features (Spec Gaps)](#unsupported-features-spec-gaps)

---

## C++ Entry Points & Lifecycle

| Entry Point | Description |
| :--- | :--- |
| `Document::Find(std::string_view)` | Evaluates a CSS selector string from the document root (`root_`), returning a `QueryResult` in document order (deduplicated). Throws `lxml2::DocumentException` if the document is not initialized. |
| `Document::Find(const SelectorPtr&)` | Evaluates a pre-compiled selector from the document root. |
| `Document::FindFirst(std::string_view)` / `(const SelectorPtr&)` | Short-circuiting search returning `std::optional<Node>` for the first matching element in document order. |
| `Node::Find(std::string_view)` | Evaluates a CSS selector scoped to the subtree rooted at this `Node`. `:scope` matches this `Node`. |
| `Node::Find(const SelectorPtr&)` | Evaluates a pre-compiled selector scoped to this `Node`. |
| `Node::FindFirst(std::string_view)` / `(const SelectorPtr&)` | Short-circuiting scoped search returning the first matching descendant `std::optional<Node>`. |
| `Node::Matches(std::string_view)` / `(const SelectorPtr&)` | Returns `true` if this `Node` matches the selector (zero-allocation predicate check). |
| `Node::Closest(std::string_view)` / `Node::Closest(const SelectorPtr&)` | Walks upward from the `Node` (inclusive) through its ancestors and returns the first `std::optional<Node>` matching the selector. |
| `SelectorParser::Create(std::string_view)` | Compiles a selector string into a reusable `SelectorPtr` (`std::shared_ptr<Selector>`). |
| `QueryResult::Find(...)` | Runs a sub-query across all nodes currently in the `QueryResult`, returning deduplicated matches in traversal order. |

### Error Handling

* **`lxml2::ParseException`**: Thrown on invalid selector syntax, unsupported pseudo-classes, empty selectors, or exceeding `MAX_SELECTOR_LENGTH` / `MAX_RECURSION_DEPTH`. Exposes `offset()` (0-based byte offset in the selector string).
* **`lxml2::InvalidSelectorException`**: Thrown when an attribute or text regex pattern exceeds `MAX_REGEX_LENGTH`, fails regex compilation (`std::regex_error` or RE2 error), or uses unsupported ECMAScript constructs (backreferences, lookarounds) when `LXQ_CSS_USE_RE2` is enabled.
* **`lxml2::DocumentException`**: Thrown when calling `Document::Find` on an uninitialized/invalid `Document`.

---

## Basic & Namespace Selectors

| Selector | Syntax | Description | Example |
| :--- | :--- | :--- | :--- |
| Universal | `*` | Matches any element node. | `*`, `div > *` |
| Type | `element` | Matches elements with the given tag name. | `div`, `li`, `svg` |
| Class | `.class` | Matches elements whose `class` attribute whitespace-separated list includes `class`. Equivalent to `[class~="class"]` (case-sensitive). | `.btn`, `.destaque-área` |
| ID | `#id` | Matches elements whose `id` attribute equals `id`. Equivalent to `[id="id"]` (case-sensitive). | `#header`, `#cabeçalho` |
| Namespace (any) | `*|element`, `*|*` | Matches elements with any or no XML namespace. | `*|div`, `*|*` |
| Namespace (none) | `|element`, `|*` | Matches elements with no namespace (`node->ns == nullptr`). | `|p` |
| Namespace (prefix) | `prefix|element`, `prefix|*` | Matches elements whose XML namespace prefix equals `prefix`. | `svg|rect`, `xhtml|a` |

> [!NOTE]
> Namespace prefixes in CSS selectors match against the element/attribute's `xmlNs::prefix` string as parsed by `libxml2` (there is no separate CSS `@namespace` registry).

---

## Attribute Selectors

Attribute selectors support optional namespace qualifiers (`[ns|attr]`, `[*|attr]`, `[|attr]`) and CSS4 case-sensitivity modifiers (`i` and `s`).

| Operator | Syntax | Description | Example |
| :--- | :--- | :--- | :--- |
| Existence | `[attr]` | Element has attribute `attr` (any value, including empty). | `[disabled]`, `[xml|lang]` |
| Exact match | `[attr=val]` | Attribute value equals `val`. | `[type="text"]` |
| Whitespace list | `[attr~=val]` | Whitespace-separated tokens in attribute value include `val`. | `[class~="active"]` |
| Dash prefix | `[attr\|=val]` | Attribute value is exactly `val` or starts with `val-`. | `[lang\|="en"]` |
| Prefix | `[attr^=val]` | Attribute value starts with `val`. | `[href^="https://"]` |
| Suffix | `[attr$=val]` | Attribute value ends with `val`. | `[href$=".pdf"]` |
| Substring | `[attr*=val]` | Attribute value contains `val`. | `[title*="preview"]` |
| Regex *(extension)* | `[attr#=/regex/]` | `std::regex_search` against the attribute value. | `[data-id#=/^item-\d+$/]` |

### Case-Sensitivity Modifiers

* **`[attr op val i]`**: ASCII case-insensitive value comparison (also applies `std::regex::icase` for `[attr#=/regex/ i]`).
* **`[attr op val s]`**: Explicit case-sensitive value comparison (the default behavior).
* Attribute **names** are always matched ASCII case-insensitively.

---

## Combinators

| Combinator | Syntax | Description | Example |
| :--- | :--- | :--- | :--- |
| Descendant | `A B` | `B` is any descendant of `A`. | `div.content p` |
| Child | `A > B` | `B` is a direct child of `A`. | `ul > li` |
| Adjacent sibling | `A + B` | `B` immediately follows element `A` among element siblings. | `h1 + p` |
| General sibling | `A ~ B` | `B` follows element `A` (not necessarily immediately) among element siblings. | `h1 ~ p` |
| Selector list (Union) | `A, B` | Elements matching `A` or `B`. | `h1, h2, h3` |

---

## Pseudo-classes

### Tree-Structural Pseudo-classes

| Pseudo-class | Description |
| :--- | :--- |
| `:first-child` | First element child of its parent. |
| `:last-child` | Last element child of its parent. |
| `:first-of-type` | First element sibling of the same tag name. |
| `:last-of-type` | Last element sibling of the same tag name. |
| `:only-child` | Only element child of its parent. |
| `:only-of-type` | Only element sibling of the same tag name. |
| `:nth-child(An+B [of S])` | 1-based index among element children (supports `odd`, `even`, `An+B`, and CSS4 `of S` selector list filtering). |
| `:nth-last-child(An+B [of S])` | 1-based index counting backward from the last element child (supports `of S`). |
| `:nth-of-type(An+B)` | 1-based index among element siblings of the same tag name. |
| `:nth-last-of-type(An+B)` | 1-based index counting backward among element siblings of the same tag name. |
| `:root` | Document root element (`xmlDocGetRootElement`). |
| `:scope` | Current query scope element (`Node::Find` target, or document root for `Document::Find`). |
| `:empty` | Element with no element children and no non-blank text nodes (comments are ignored). |
| `:blank` | Empty `<input>` (missing/empty `value`), empty `<textarea>` (no text), or otherwise `:empty`. |

### Relational & Functional Pseudo-classes

| Pseudo-class | Description | Forgiving? |
| :--- | :--- | :--- |
| `:is(selector-list)` | Matches if any selector in the list matches. | Yes (invalid arguments in the comma-separated list are ignored unless the entire list fails). |
| `:where(selector-list)` | Same matching semantics as `:is(...)` (specificity is not applicable in a matching-only engine). | Yes |
| `:not(selector-list)` | Matches if none of the selectors in the list match. | No (strict: invalid inner selector throws `ParseException`). |
| `:has(relative-selector-list)` | Matches if at least one relative selector (`> ...`, `+ ...`, `~ ...`, or descendant `...`) matches relative to the element. | No (throws `ParseException` on empty/invalid relative selector). |
| `:has-child(selector)` | Non-standard shorthand: matches if any direct element child matches `selector`. | No |

### Text-Matching Pseudo-classes *(Non-Standard Extensions)*

| Pseudo-class | Target Text | Matching Semantics |
| :--- | :--- | :--- |
| `:contains('text')` | Full subtree text (`NodeText`, whitespace-normalized) | Case-insensitive substring search. |
| `:contains-own('text')` | Direct text children only (`NodeOwnText`, whitespace-normalized) | Case-insensitive substring search. |
| `:matches('regex')` | Full subtree text (`NodeText`) | `std::regex_search` (`ECMAScript` flavor, case-sensitive by default). |
| `:matches-own('regex')` | Direct text children only (`NodeOwnText`) | `std::regex_search` (`ECMAScript` flavor, case-sensitive by default). |

### Form, Linguistic, State & CSS5 Draft Pseudo-classes

| Pseudo-class | Matching Semantics |
| :--- | :--- |
| `:enabled` | Form controls (`button`, `input`, `select`, `textarea`, `optgroup`, `option`, `menuitem`, `fieldset`) that are not `:disabled`. |
| `:disabled` | Form controls with a `disabled` attribute, or inside a disabled `<fieldset>` (outside its first `<legend>`), or `<option>` inside a disabled `<optgroup>`. |
| `:checked` | `<input type="checkbox\|radio">` or `<menuitem>` with `checked`, or `<option>` with `selected`. |
| `:indeterminate` | `<progress>` without `value`, `<input type="checkbox">` with `indeterminate` attribute, or `<input type="radio">` in a radio group (same `name` & form/document scope) with no `checked` radio. |
| `:default` | Checked checkboxes/radios/selected options, or the first submit button (`<button type="submit">` / `<input type="submit\|image">`) in its `<form>` (or document). |
| `:required` / `:optional` | `<select>`, `<textarea>`, or `<input>` (excluding `hidden`, `button`, `submit`, `reset`, `image`) with / without the `required` attribute. |
| `:read-write` / `:read-only` | `:read-write` matches enabled `<textarea>` / text-like `<input>` without `readonly`, or elements inheriting `contenteditable="" \| "true" \| "plaintext-only"` (not `"false"`). `:read-only` matches all other elements. |
| `:placeholder-shown` | `<input>` (with non-empty `placeholder` and missing/empty `value`) or `<textarea>` (with non-empty `placeholder` and empty text). |
| `:link` / `:any-link` | `<a>`, `<area>`, or `<link>` elements that have an `href` attribute. |
| `:lang(range, ...)` | Inherits `lang` or `xml:lang` from ancestors and performs BCP 47 extended language range matching (supports wildcards such as `*-CH`). |
| `:dir(ltr \| rtl)` | Inherits the nearest ancestor `dir` attribute (`ltr` or `rtl`, case-insensitive). |
| `:open` / `:closed` *(CSS5 Draft)* | `<details>` or `<dialog>` elements with / without the `open` attribute. |
| `:heading` / `:heading(lvl, ...)` *(CSS5 Draft)* | `<h1>`–`<h6>` elements, or elements with `role="heading"` (using `aria-level`, defaulting to `2` if omitted). |

---

## Escaping & UTF-8 Support

* Native UTF-8 identifiers are supported in type names, `.class`, `#id`, and attribute names/values.
* CSS escape sequences are decoded in identifiers and strings:
  * Hexadecimal escapes: `\` followed by 1–6 hex digits and an optional single trailing whitespace character (e.g., `\0000e7` or `\e7 ` for `ç`).
  * Character escapes: `\` followed by any non-hex, non-newline character (e.g., `\.`, `\:`, `\#`, `\[`).

---

## Limits & Resource Bounds

Defined in [Parser.h](../include/css/Parser.h), [AttributeSelector.cpp](../source/css/AttributeSelector.cpp), and [TextSelector.cpp](../source/css/TextSelector.cpp):

| Limit | Value | Error on Exceeding |
| :--- | :--- | :--- |
| `SelectorParser::MAX_SELECTOR_LENGTH` | `2048` bytes | `lxml2::ParseException` |
| `SelectorParser::MAX_RECURSION_DEPTH` | `64` levels (nested `:is`, `:where`, `:has`, `:not`, chained combinators) | `lxml2::ParseException` |
| `SelectorParser::MAX_REGEX_LENGTH` | `512` bytes (for `[attr#=/regex/]`, `:matches()`, `:matches-own()`) | `lxml2::InvalidSelectorException` |

---

## Caveats & Behavioral Notes

1. **Tag and attribute names are always matched ASCII case-insensitively**, even when the document was parsed with `Document::parseXml` / `Document::parseXmlMemory`. If you need strict XML case-sensitivity for tag or attribute names, use XPath (`EvaluateXPath` / `FindXPath`).
2. **Regex engine (`std::regex` / optional `re2`)**: By default, CSS regex selectors (`[attr#=/regex/]`, `:matches()`, `:matches-own()`) use C++ `std::regex` with `std::regex::ECMAScript` (avoid catastrophic backtracking patterns in untrusted CSS regexes). Configuring CMake with `-DLXML2_QUERY_CSS_RE2=ON` (defining `LXQ_CSS_USE_RE2`) switches CSS regexes to Google `re2` for guaranteed linear-time matching:
   * **Autodetected ECMAScript translations**: Exclusive ECMAScript syntax (`\uXXXX`, `\u{...}`, `\cX`, `(?<name>...)`, `[]`, `[^]`) is automatically translated to RE2 syntax; patterns without these constructs are passed directly to RE2.
   * **Unsupported RE2 constructs & workarounds**: Because RE2 uses a finite-automata engine (no backtracking), **backreferences** (`\1`–`\9`), **lookahead/lookbehind assertions** (`(?=...)`, `(?!...)`, `(?<=...)`, `(?<!...)`), and **possessive quantifiers** (`*+`, `++`, `?+`) are not supported and throw `lxml2::InvalidSelectorException` (and counted repetitions `{n,m}` are capped at `1000` by RE2).
     * *Lookaround workarounds*: Combine multiple CSS selectors or `:not(...)` instead of a single regex lookaround — for example, `[attr#=/^foo/]:not([attr#=/foobar/])` instead of `^foo(?!bar)`, or `[attr#=/a/][attr#=/b/]` instead of `(?=.*a)(?=.*b)`.
     * *Backreference workarounds*: Match the outer structure with RE2 (e.g. `[attr#=/^(\w+)-(\w+)$/]`) and check equality of captured values in C++ on the returned `QueryResult`.
     * *Possessive quantifier workarounds*: Replace `x*+`, `x++`, `x?+` with standard `x*`, `x+`, `x?` (RE2 already executes in linear time without backtracking).
3. **Document order & deduplication**: `Document::Find`, `Node::Find`, and `QueryResult::Find` return `QueryResult` with deduplicated elements in traversal order.
4. **`:has()` scoping**: Relative selectors inside `:has(...)` (such as `:has(> li)` or `:has(+ p)`) are evaluated relative to the candidate element, while `:scope` inside `:has(...)` still refers to the outer query's scope node.

---

## Unsupported Features (Spec Gaps)

The following standard CSS selector features are **not** implemented:

* **Pseudo-elements**: `::before`, `::after`, `::first-line`, `::first-letter`, `::selection`, `::placeholder`, `::part()`, `::slotted()`, etc. (this is a DOM-element query engine, not a layout/render tree).
* **User-action & UA-state pseudo-classes**: `:hover`, `:active`, `:focus`, `:focus-visible`, `:focus-within`, `:visited`, `:target`, `:fullscreen`, `:modal`, `:valid`, `:invalid`, `:in-range`, `:out-of-range`, `:user-invalid`.
* **Column combinator (`||`) & grid/table pseudo-classes**: `:nth-col()`, `:nth-last-col()`.
* **CSS `@namespace` declarations**: Namespace matching uses the XML prefix present on the `libxml2` node rather than URI-to-prefix bindings.
* **Specificity & cascade**: `lxml2-query` is a matching-only engine and does not compute selector specificity or cascade rules.
