[← README](../README.md) · [API Reference](api.md) · [CSS Selectors](css.md) · **XPath 3.1** · [Standards Conformance](conformance.md) · [DOM Backends](backends.md)

# XPath 3.1 (HTML5 Profile) Reference

**lxml2-query** includes an HTML5-profile XPath 3.1 engine (`namespace lxml2::xpath`) built over `libxml2` and `lexbor` DOM trees.

> [!NOTE]
> Verified against **20,975** vendored `XP31+` cases from the W3C [qt3tests](https://github.com/w3c/qt3tests) suite (**13,273 passing**, 7,701 tracked xfails for schema-aware/XQuery/unsupported optional features). See [Standards Conformance](conformance.md) for details.

---

## Table of Contents

1. [Build Toggle & C++ Entry Points](#build-toggle--c-entry-points)
2. [XDM Data Model & Type System](#xdm-data-model--type-system)
3. [Axes & Node Tests](#axes--node-tests)
4. [Expressions, Operators & Control Flow](#expressions-operators--control-flow)
5. [Built-in Functions](#built-in-functions)
6. [Collations & Regex Engine](#collations--regex-engine)
7. [Limits & Resource Bounds](#limits--resource-bounds)
8. [Error Handling & Codes](#error-handling--codes)
9. [Unsupported Features (Spec Gaps)](#unsupported-features-spec-gaps)

---

## Build Toggle & C++ Entry Points

The XPath 3.1 engine is enabled by default via CMake (`LXML2_QUERY_XPATH3=ON`, which defines `LXQ_HAS_XPATH3`). Disabling it (`-DLXML2_QUERY_XPATH3=OFF`) builds a CSS-only library with no extra dependencies beyond the selected DOM backend (`libxml2` or `lexbor`; see [DOM Backends](backends.md)).

| Entry Point | Description |
| :--- | :--- |
| `Document::EvaluateXPath(expr)` | Evaluates an XPath 3.1 expression with the document node as context, returning `lxml2::xpath::XdmValue`. |
| `Document::EvaluateXPath(expr, ctx)` | Evaluates using a custom `XPathContext` (variables, namespaces, custom functions, collation). |
| `Document::FindXPath(expr)` | Convenience wrapper returning `QueryResult` of element nodes. Throws `lxml2::XPathTypeException` (`XPTY0004`) if any result item is not an element node. |
| `Node::EvaluateXPath(expr)` / `(expr, ctx)` | Evaluates an XPath 3.1 expression with this `Node` as the context item (`.`). |
| `Node::FindXPath(expr)` | Element-only convenience wrapper scoped to this `Node`. |
| `XPathParser::Create(expr)` | Pre-compiles an expression into a reusable `XPathExprPtr`. |

### `XPathContext` Customization

* `setVariable(name, XdmValue)`: Binds `$name` in the evaluation environment.
* `setNamespace(prefix, uri)`: Registers a namespace prefix for `NameTest`s, `QName`s, and `xs:*` casts.
* `registerFunction(name, arity, callable)`: Registers a custom C++ `XdmFunction::Callable`.
* `setDefaultCollation(uri)`: Sets the default collation URI.

---

## XDM Data Model & Type System

### Node Kinds

`NodeHandle` adapts `libxml2` nodes into XDM:
* `document-node()`, `element()`, `attribute()`, `text()`, `comment()`, `processing-instruction()`, `namespace-node()`.

### Atomic Types & `xs:*` Constructors

All `xs:*` types below are supported as arity-1 constructor functions (`xs:integer("42")`) and in `cast as` / `castable as` / `instance of` / `treat as`:

* **Strings & URIs**: `xs:string`, `xs:untypedAtomic`, `xs:anyURI`, `xs:normalizedString`, `xs:token`, `xs:language`, `xs:NMTOKEN`, `xs:Name`, `xs:NCName`, `xs:ID`, `xs:IDREF`, `xs:ENTITY`
* **Numeric**: `xs:integer` (arbitrary-precision `BigInt`), `xs:decimal`, `xs:double`, `xs:float`, `xs:numeric` (union type test), plus integer subtypes: `xs:long`, `xs:int`, `xs:short`, `xs:byte`, `xs:unsignedLong`, `xs:unsignedInt`, `xs:unsignedShort`, `xs:unsignedByte`, `xs:nonNegativeInteger`, `xs:nonPositiveInteger`, `xs:positiveInteger`, `xs:negativeInteger`
* **Boolean & QName**: `xs:boolean`, `xs:QName`
* **Temporal & Duration**: `xs:date`, `xs:dateTime`, `xs:dateTimeStamp` (requires timezone), `xs:time`, `xs:duration`, `xs:yearMonthDuration`, `xs:dayTimeDuration`
* **Gregorian**: `xs:gYear`, `xs:gYearMonth`, `xs:gMonth`, `xs:gMonthDay`, `xs:gDay`
* **Binary**: `xs:hexBinary`, `xs:base64Binary`

### Collections & Function Items

* **Maps**: `map { "k": $v, ... }` (arbitrary atomic keys; lookup via `$m?k` or `map:get($m, "k")`, or `$m("k")`).
* **Arrays**: `array { expr }` (evaluates `expr` and puts each item as a member) and `[ e1, e2, ... ]` (each expression is one member). Lookup via `$a?1`, `array:get($a, 1)`, or `$a(1)`.
* **Function Items**: Inline `function($a, $b) { ... }` (lexical closures), named function references (`fn:upper-case#1`, `local#2`), and partial function application (`fn:substring(?, 2, 3)`).

---

## Axes & Node Tests

### Supported Axes (All 13)

| Forward Axes | Reverse Axes |
| :--- | :--- |
| `child` (default for bare `NameTest`), `descendant`, `attribute` (`@`), `self` (`.`), `descendant-or-self` (`//`), `following-sibling`, `following`, `namespace` | `parent` (`..`), `ancestor`, `preceding-sibling`, `preceding`, `ancestor-or-self` |

### `NameTest` & HTML5 Case-Sensitivity

* Supported forms: `*`, `prefix:*`, `Q{uri}*`, `*:local`, `prefix:local`, `Q{uri}local`.
* **HTML5 Profile**: On HTML documents (`Document::parse` / `parseMemory`), unprefixed element and attribute `NameTest`s are matched **ASCII case-insensitively**. On XML documents (`Document::parseXml` / `parseXmlMemory`), `NameTest`s are **case-sensitive**.

### `KindTest`

* `node()`, `text()`, `comment()`, `processing-instruction([target])`, `element([name [, type]])`, `attribute([name [, type]])`, `document-node([element(...)])`, `namespace-node()`.

---

## Expressions, Operators & Control Flow

| Category | Supported Syntax |
| :--- | :--- |
| **Path & Predicates** | `/`, `//`, `[...]`, positional predicates (`[1]`, `[last()]`) |
| **Arithmetic** | `+`, `-`, `*`, `div`, `idiv`, `mod`, unary `+` / `-` |
| **Value Comparisons** | `eq`, `ne`, `lt`, `le`, `gt`, `ge` (require singleton operands) |
| **General Comparisons** | `=`, `!=`, `<`, `<=`, `>`, `>=` (existential over sequences) |
| **Node Comparisons** | `is` (node identity), `<<` (precedes in doc order), `>>` (follows in doc order) |
| **Set Operations** | `union` / `|`, `intersect`, `except` |
| **Range & Concat** | `to` (integer range), `||` (string concatenation) |
| **XPath 3.0 / 3.1 Operators** | `=>` (arrow), `!` (simple map), `?` (map/array lookup, including `?*` and `?(k1, k2)`) |
| **FLWOR** | `for $x [at $pos] in ...`, `let $x := ...`, `where ...`, `return ...` |
| **Conditionals & Quantifiers** | `if (...) then ... else ...`, `some $x in ... satisfies ...`, `every $x in ... satisfies ...` |
| **Error Handling** | `try { ... } catch * \| QName { ... }` (binds `$err:code` and `$err:description`; `$err:value`, `$err:module`, `$err:line-number`, `$err:column-number`, `$err:additional` are bound to `()`) |
| **Sequence Types** | `instance of`, `treat as`, `cast as`, `castable as` (with `?`, `*`, `+` occurrence indicators) |

---

## Built-in Functions

All `fn:*` functions can be called either unprefixed (e.g. `string-length(.)`) or with the `fn:` prefix (`fn:string-length(.)`).

### Context & Node Functions (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `position`, `last` | `0` | Focus position and context size. |
| `name`, `local-name`, `namespace-uri` | `0`, `1` | Node QName inspection (defaults to `.`). |
| `root`, `has-children`, `generate-id` | `0`, `1` | Tree root, child check, unique node ID. |
| `QName` | `2` | Constructs `xs:QName($paramURI, $paramQName)`. |
| `local-name-from-QName`, `namespace-uri-from-QName`, `prefix-from-QName` | `1` | QName component accessors. |
| `data` | `0`, `1` | Atomizes nodes/arrays to atomic values. |

### Boolean & Logical (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `true`, `false` | `0` | Boolean literals. |
| `not`, `boolean` | `1` | Effective Boolean Value (EBV). |

### String Functions (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `concat` | `2+` | Variadic (2 or more arguments). |
| `string` | `0`, `1` | String value of item (defaults to `.`). |
| `string-join` | `1`, `2` | Joins sequence (separator defaults to `""`). |
| `normalize-space` | `0`, `1` | Collapses ASCII whitespace. |
| `normalize-unicode` | `1`, `2` | `utf8proc`-backed (`NFC`, `NFD`, `NFKC`, `NFKD`). |
| `upper-case`, `lower-case` | `1` | Full UTF-8 case mapping via `utf8proc`. |
| `string-length` | `0`, `1` | Unicode codepoint count. |
| `substring` | `2`, `3` | 1-based codepoint slicing. |
| `compare` | `2`, `3` | Collation-aware string comparison (`-1`, `0`, `1`). |
| `contains`, `starts-with`, `ends-with` | `2`, `3` | Optional 3rd collation URI argument. |
| `substring-before`, `substring-after` | `2`, `3` | Optional 3rd collation URI argument. |
| `translate` | `3` | Character-by-character codepoint translation. |

### Regular Expressions & JSON (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `matches` | `2`, `3` | `re2`-backed regex match (`$input, $pattern [, $flags]`). |
| `replace` | `3`, `4` | `re2`-backed regex replacement (`$input, $pattern, $replacement [, $flags]`). |
| `tokenize` | `1`, `2`, `3` | Splits string on whitespace (arity 1) or `re2` regex (arity 2/3). |
| `parse-json` | `1`, `2` | `jsoncons`-backed JSON parser returning XDM `map`/`array`/atomic items. |
| `xml-to-json` | `1`, `2` | Serializes W3C XPath-JSON XML representation to a JSON string. |

### Numeric & Aggregate Functions (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `number` | `0`, `1` | Converts to `xs:double` (`NaN` on failure). |
| `abs`, `ceiling`, `floor` | `1` | Numeric rounding/magnitude. |
| `round` | `1`, `2` | Optional `$precision` argument. |
| `count` | `1` | Sequence item count. |
| `sum` | `1`, `2` | Optional `$zero` value for empty sequences. |
| `avg` | `1` | Arithmetic mean. |
| `min`, `max` | `1`, `2` | Optional collation URI argument. |

### Sequence, Higher-Order & Error Functions (`fn:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `empty`, `exists`, `head`, `tail`, `reverse` | `1` | Sequence inspection and slicing. |
| `distinct-values` | `1`, `2` | Optional collation URI. |
| `index-of` | `2`, `3` | Optional collation URI. |
| `deep-equal` | `2`, `3` | Recursive structural equality (optional collation). |
| `sort` | `1`, `2`, `3` | `sort($input [, $collation [, $key]])`. |
| `exactly-one`, `zero-or-one`, `one-or-more` | `1` | Cardinality assertions (throw `FORG0005` / `FORG0003` / `FORG0004`). |
| `error` | `0`, `1`, `2` | Raises `XPathException` with optional `$code` (`QName`) and `$description`. |
| `for-each`, `filter` | `2` | Higher-order sequence mapping and filtering. |
| `fold-left`, `fold-right`, `for-each-pair` | `3` | Higher-order folds and pairwise zipping. |
| `apply` | `2` | Calls a function item with arguments from an `array`. |

### Math Functions (`math:*`)

| Function | Arities |
| :--- | :--- |
| `math:pi` | `0` |
| `math:exp`, `math:exp10`, `math:log`, `math:log10`, `math:sqrt`, `math:sin`, `math:cos`, `math:tan`, `math:asin`, `math:acos`, `math:atan` | `1` |
| `math:pow`, `math:atan2` | `2` |

### Map Functions (`map:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `map:size`, `map:keys` | `1` | Entry count and key sequence. |
| `map:merge` | `1`, `2` | Merges maps; arity 2 accepts options map (`duplicates`: `use-first`, `use-last`, `use-any`, `combine`, `reject`). |
| `map:contains`, `map:get`, `map:entry`, `map:remove`, `map:for-each`, `map:find` | `2` | Standard XPath 3.1 map operations. |
| `map:put` | `3` | Returns a new map with `(key, value)` inserted/updated. |

### Array Functions (`array:*`)

| Function | Arities | Notes |
| :--- | :--- | :--- |
| `array:size`, `array:head`, `array:tail`, `array:reverse`, `array:join`, `array:flatten` | `1` | Standard XPath 3.1 array operations. |
| `array:get`, `array:append`, `array:remove`, `array:filter`, `array:for-each` | `2` | 1-based indexing and higher-order ops. |
| `array:subarray` | `2`, `3` | `array:subarray($array, $start [, $length])`. |
| `array:put`, `array:insert-before`, `array:fold-left`, `array:fold-right`, `array:for-each-pair` | `3` | Mutation-free updates and folds. |
| `array:sort` | `1`, `2`, `3` | `array:sort($array [, $collation [, $key]])`. |

---

## Collations & Regex Engine

### Supported Collations

| Collation URI | Behavior |
| :--- | :--- |
| `http://www.w3.org/2005/xpath-functions/collation/codepoint` | Default. Exact UTF-8 / Unicode codepoint comparison. |
| `http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive` | ASCII `A-Z` / `a-z` case-insensitive comparison. |
| `http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind` | Full Unicode case-folding via `utf8proc`. |

### Regex (`re2`) Caveats

* Supported flags: `i` (case-insensitive), `m` (multiline), `s` (dot matches newline), `x` (ignore unescaped whitespace outside `[...]`), `q` (literal mode). Any other flag throws `FORX0001`.
* **Backreferences (`\1`–`\9`) are not supported** by Google `re2` and throw `FORX0002`.
* XSD character class escapes `\i`, `\I`, `\c`, `\C` are translated to ASCII approximations (`[_:A-Za-z]`, `[-._:A-Za-z0-9]`, etc.).
* XSD character class subtraction `[base-[sub]]` is expanded for ASCII character ranges.
* Patterns matching zero-length strings in `fn:replace` / `fn:tokenize` throw `FORX0003`.

---

## Limits & Resource Bounds

| Limit | Value | Error on Exceeding |
| :--- | :--- | :--- |
| `XPathLexer::MAX_XPATH_LENGTH` | `16384` bytes | `lxml2::ParseException` |
| `XPathParser::MAX_RECURSION_DEPTH` | `128` levels | `lxml2::ParseException` |
| `XPathContext::MAX_EVAL_DEPTH` | `256` levels | `lxml2::XPathException` |
| `XPathContext::MAX_OPS` | `1000000` operations (including range `a to b` length) | `lxml2::XPathException` (`FOER0000`) |
| `BigInt::kMaxLimbs` | `48` base-$10^9$ limbs (~432 decimal digits) | `lxml2::XPathException` |

---

## Error Handling & Codes

* **`lxml2::ParseException`**: Syntax errors, lexer errors, or parser limits exceeded. Exposes `offset()`.
* **`lxml2::XPathException`**: Runtime/dynamic errors with W3C error `code()` (e.g., `FOER0000`, `FORG0001`, `FORX0001`–`FORX0003`, `FOAR0001` division by zero, `FOAY0001` array index out of bounds, `XPST0003`, `XPST0008`, `XPST0017`, `XPDY0002`).
* **`lxml2::XPathTypeException`** (subclass of `XPathException`): Type mismatches (default code `XPTY0004`) and invalid casts (`FORG0001`, `FOCA0002`).

---

## Unsupported Features (Spec Gaps)

The following W3C XPath 3.1 / F&O 3.1 features are **not** implemented:

* **Schema-aware XPath**: No XML Schema loading, validation, or `schema-element()` / `schema-attribute()` kind tests.
* **Static type checking phase**: All type checks are performed dynamically at evaluation time.
* **XQuery-only FLWOR clauses**: `order by`, `group by`, `count`, `window` are not part of XPath 3.1 (use `fn:sort()` instead).
* **Unimplemented F&O 3.1 functions**: External/environment/formatting functions such as `fn:doc`, `fn:doc-available`, `fn:collection`, `fn:uri-collection`, `fn:unparsed-text`, `fn:format-number`, `fn:format-integer`, `fn:format-date*`, `fn:analyze-string`, `fn:json-to-xml`, `fn:transform`, `fn:load-xquery-module`, `fn:environment-variable`, and `fn:id` / `fn:idref` / `fn:element-with-id`.
