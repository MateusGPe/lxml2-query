# lxml2-query: CSS Selector & XPath 3.1 Query Engine for libxml2

[![CI](https://github.com/MateusGPe/lxml2-query/actions/workflows/ci.yml/badge.svg)](https://github.com/MateusGPe/lxml2-query/actions/workflows/ci.yml)
[![DevSkim](https://github.com/MateusGPe/lxml2-query/actions/workflows/devskim.yml/badge.svg)](https://github.com/MateusGPe/lxml2-query/actions/workflows/devskim.yml)

**lxml2-query** is a modern C++17 library that brings both **CSS Selectors** and **XPath 3.1 (HTML5 Profile)** querying to HTML and XML documents parsed by [libxml2](https://gitlab.gnome.org/GNOME/libxml2). Built upon the foundation of [Cascadia](https://github.com/andybalholm/cascadia) and inspired by [gumbo-query](https://github.com/lazytiger/gumbo-query/) for CSS selectors, and modeled after [goxpath](https://github.com/speedata/goxpath) and [helium](https://github.com/lestrrat-go/helium) for XPath 3.1, lxml2-query provides a single cohesive DOM surface (`Document`, `Node`, `QueryResult`) with UTF-8 support, intuitive DOM navigation, and strong safety bounds.

---

## Key Features

* **Dual Query Engines on One DOM:** Query `Document` and `Node` using CSS selectors (`Find`) or XPath 3.1 (`EvaluateXPath`, `FindXPath`), with clean compile-time separation (`LXML2_QUERY_XPATH3=ON/OFF`).
* **HTML & XML Parsing:** Parse and query HTML documents (`parse`, `parseMemory`) and XML documents (`parseXml`, `parseXmlMemory`) via `libxml2`, respecting HTML ASCII case-insensitivity vs. XML case-sensitivity. Enable `-DLXML2_QUERY_HTML5=ON` (`LXQ_HAS_HTML5`) to use [lexbor](https://github.com/lexbor/lexbor) as a full WHATWG HTML5 parser backend for `parse`/`parseMemory` (including implied `<tbody>`/`<colgroup>`, `<head>`/`<body>`, foster-parenting, adoption agency, `<template>` fragment isolation, and SVG/MathML namespaces).
* **Extensive CSS Selector Coverage:** Implements CSS level 1–4 selectors (plus select CSS5 draft pseudo-classes) including namespaces, universal, type, class, ID, attribute matchers, combinators, `:has()`, `:is()`, `:where()`, `:not()`, `:nth-child(... of S)`, and text regex pseudo-classes.
* **HTML5-Profile XPath 3.1 Engine:** Supports all 13 XPath axes, `NameTest` (wildcards, prefixes, `Q{uri}local` EQNames), `KindTest`, FLWOR (`for`/`let`/`where`), `if`/`then`/`else`, `some`/`every`, `try`/`catch`, `map{}` & `array{}`/`[]`, inline functions & higher-order functions, arrow (`=>`), simple map (`!`), lookup (`?`), partial application, and `instance of`/`treat as`/`cast as`/`castable as`.
* **Built-in XPath 3.1 Functions:** Includes `fn:*` (UTF-8 string functions, `re2`-backed `matches`/`replace`/`tokenize`, `jsoncons`-backed `parse-json`/`xml-to-json`, `utf8proc`-backed `normalize-unicode` & collations, `sort`, `fold-left`/`fold-right`, `for-each-pair`, `apply`, `deep-equal`), `math:*`, `map:*`, `array:*`, and `xs:*` constructors.
* **Full UTF-8 & Unicode Support:** Native handling of non-ASCII identifiers, classes, IDs, attribute values, CSS Unicode escape sequences (e.g. `\0000e7` or `\e7 `), and locale-independent ASCII/UTF-8 helpers.
* **Rich DOM Navigation:** Methods on `Node` for parent, children, siblings, closest ancestor (`Closest`), class list, attributes, normalized/raw text extraction, and scoped sub-queries.
* **Structured Error Handling & DoS Bounds:** Clear exception hierarchy (`lxml2::ParseException` with byte `offset()`, `lxml2::DocumentException`, `lxml2::XPathException` with W3C error `code()`, `lxml2::XPathTypeException`) plus recursion depth guards (`DepthGuard`), operation limits (`OpLimit`), and linear-time regex matching (`re2`).
* **Modern C++17 & CMake:** Clean out-of-source CMake build supporting Linux, macOS, and Windows (MSVC), with ASan/UBSan (`LXML2_QUERY_SANITIZE`), coverage (`LXML2_QUERY_COVERAGE`), clang-tidy, and `find_package` support.

---

## Quick Start (C++ Examples)

### CSS Selectors

```cpp
#include <iostream>
#include <lxml2-query.h>

int main() {
    const std::string html = R"(
        <div id="main" class="container">
            <h1>Product Catalog</h1>
            <ul class="items">
                <li class="item" data-category="electronics">
                    <span class="name">Laptop</span>
                    <span class="price">$999</span>
                </li>
                <li class="item" data-category="books">
                    <span class="name">C++ Programming</span>
                    <span class="price">$45</span>
                </li>
            </ul>
        </div>
    )";

    Document doc;
    if (!doc.parseMemory(html)) {
        std::cerr << "Failed to parse document\n";
        return 1;
    }

    try {
        // Query elements using CSS selectors
        QueryResult items = doc.Find("ul.items > li[data-category='electronics']");

        for (const auto& item : items) {
            auto name = item.Find(".name").front();
            auto price = item.Find(".price").front();

            if (name && price) {
                std::cout << "Product: " << name->Text().value_or("")
                          << " | Price: " << price->Text().value_or("") << "\n";
            }
        }

        // Check attributes and navigate DOM
        if (auto mainDiv = doc.Find("#main").front()) {
            std::cout << "Has class 'container': "
                      << std::boolalpha << mainDiv->HasClass("container") << "\n";
        }
    } catch (const lxml2::ParseException& ex) {
        std::cerr << "Selector parse error: " << ex.what()
                  << " at offset " << ex.offset() << "\n";
    }

    return 0;
}
```

### XPath 3.1

When built with `LXML2_QUERY_XPATH3=ON` (enabled by default, defining `LXQ_HAS_XPATH3`), `Document` and `Node` also expose `FindXPath` and `EvaluateXPath`:

```cpp
#include <iostream>
#include <lxml2-query.h>

int main() {
    const std::string html = R"(
        <ul class="items">
            <li data-price="999">Laptop</li>
            <li data-price="45">C++ Programming</li>
            <li data-price="120">Keyboard</li>
        </ul>
    )";

    Document doc;
    if (!doc.parseMemory(html)) {
        return 1;
    }

    try {
        // 1. Element-only convenience query -> returns QueryResult
        //    (throws lxml2::XPathTypeException if any result item is not an element node)
        QueryResult expensive = doc.FindXPath("//li[xs:integer(@data-price) > 100]");
        for (const auto& node : expensive) {
            std::cout << "Match: " << node.Text().value_or("") << "\n";
        }

        // 2. General XPath 3.1 evaluation -> returns lxml2::xpath::XdmValue
        auto total = doc.EvaluateXPath("sum(//li/@data-price ! xs:integer(.))");
        std::cout << "Total price: " << total.stringValue() << "\n";

        // 3. Using XPathContext with variables and pre-compiled expressions
        lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNode(doc.getRoot()));
        ctx.setVariable("minPrice", lxml2::xpath::XdmValue::fromInteger(50));

        auto filtered = doc.EvaluateXPath(
            "array { //li[xs:integer(@data-price) >= $minPrice]/string(.) }", ctx);
        std::cout << "Array size: " << filtered[0].asArray()->size() << "\n";
    } catch (const lxml2::ParseException& ex) {
        std::cerr << "XPath parse error: " << ex.what()
                  << " at offset " << ex.offset() << "\n";
    } catch (const lxml2::XPathException& ex) {
        std::cerr << "XPath error [" << ex.code() << "]: " << ex.what() << "\n";
    }

    return 0;
}
```

---

## CSS Selector Reference

> [!TIP]
> For the complete CSS Selectors reference—including all pseudo-classes, namespace qualifiers, regex matching, UTF-8 escapes, resource limits, and spec gaps—see **[docs/css.md](docs/css.md)**.

### Basic Selectors

| Selector | Description | Example |
| :--- | :--- | :--- |
| `*` | Universal selector (matches any element) | `*`, `*|*`, `svg|*` |
| `element` | Type selector (supports namespaces) | `div`, `svg|rect`, `|p` |
| `.class` | Class selector (supports UTF-8 & escapes) | `.btn`, `.destaque-área` |
| `#id` | ID selector (supports UTF-8 & escapes) | `#header`, `#cabeçalho` |

### Attribute Selectors

| Selector | Description | Example |
| :--- | :--- | :--- |
| `[attr]` | Attribute existence (supports `ns\|attr`, `*\|attr`, `\|attr`) | `[disabled]`, `[xml\|lang]` |
| `[attr=value]` | Exact value match (case-sensitive by default) | `[type="text"]`, `[lang="en"]` |
| `[attr~=value]` | Whitespace-separated list includes value | `[class~="active"]` |
| `[attr\|=value]` | Prefix match (exact or followed by `-`) | `[lang\|="en"]` |
| `[attr^=value]` | Attribute starts with value | `[href^="https://"]` |
| `[attr$=value]` | Attribute ends with value | `[href$=".pdf"]` |
| `[attr*=value]` | Substring contains value | `[title*="preview"]` |
| `[attr#=/regex/]` | Regular expression match | `[data-id#=/^item-\d+$/]` |
| `[attr=val i]` | Case-insensitive attribute match | `[title*="hello" i]` |
| `[attr=val s]` | Case-sensitive attribute match (explicit) | `[title*="Hello" s]` |

### Combinators

| Combinator | Name | Description | Example |
| :--- | :--- | :--- | :--- |
| `A B` | Descendant | Matches `B` elements that are descendants of `A` | `div.content p` |
| `A > B` | Child | Matches `B` elements that are direct children of `A` | `ul > li` |
| `A + B` | Adjacent Sibling | Matches `B` element immediately preceded by `A` | `h1 + p` |
| `A ~ B` | General Sibling | Matches `B` elements preceded by sibling `A` | `h1 ~ p` |
| `A, B` | Grouping (Union) | Matches elements matching `A` or `B` | `h1, h2, h3` |

### Pseudo-classes

#### Tree-Structural

* `:first-child` / `:last-child`: First / last child of its parent.
* `:first-of-type` / `:last-of-type`: First / last sibling of its tag type.
* `:only-child` / `:only-of-type`: Only child / only sibling of its tag type.
* `:nth-child(An+B [of S])` / `:nth-last-child(An+B [of S])`: Matches elements based on index (supports `2n+1`, `odd`, `even`, and CSS4 `of S` selector filtering).
* `:nth-of-type(An+B)` / `:nth-last-of-type(An+B)`: Matches elements of same tag type based on index.
* `:root` / `:scope`: Root element of the document / current query scope element (`Node::Find` or `Document::Find`).
* `:empty` / `:blank`: Elements with no element or non-whitespace text children (`:blank` also matches empty `<input>`/`<textarea>`).

#### Relational & Functional

* `:is(selector-list)` / `:where(selector-list)`: Forgiving selector list matching.
* `:not(selector-list)`: Negation pseudo-class (strict).
* `:has(relative-selector-list)`: Matches element if any relative selector (`>`, `+`, `~`, or descendant) matches relative to it.
* `:has-child(selector)`: Matches element if any direct child matches `selector`.

#### Text Matching

* `:contains('text')`: Subtree text contains substring (case-insensitive).
* `:contains-own('text')`: Direct text content contains substring (case-insensitive).
* `:matches('regex')`: Regular expression match against element's entire text content.
* `:matches-own('regex')`: Regular expression match against element's direct text content.

#### Form, Linguistic & State

* `:enabled` / `:disabled`: Enabled / disabled form elements.
* `:checked` / `:indeterminate` / `:default`: Checked, indeterminate, or default form controls.
* `:required` / `:optional`: Required or optional form controls.
* `:read-only` / `:read-write`: Read-only or editable elements (including `contenteditable`).
* `:placeholder-shown`: Inputs/textareas currently showing their placeholder.
* `:link` / `:any-link`: Hyperlink elements (`<a>`, `<area>`, `<link>` with `href`).
* `:lang(range, ...)` / `:dir(ltr | rtl)`: Language range matching (`lang` / `xml:lang`, including wildcards like `*-CH`) and text directionality.
* `:open` / `:closed` *(CSS5 Draft)*: Open or closed `<details>` and `<dialog>` elements.
* `:heading` / `:heading(level, ...)` *(CSS5 Draft)*: Heading elements (`h1`–`h6` or `role="heading"`).

---

## XPath 3.1 Overview (HTML5 Profile)

> [!TIP]
> For the complete XPath 3.1 reference—including all axes, node tests, operators, `fn:*`/`math:*`/`map:*`/`array:*`/`xs:*` function signatures and arities, collations, `re2` regex caveats, limits, and spec gaps—see **[docs/xpath.md](docs/xpath.md)**.

The XPath 3.1 module (`namespace lxml2::xpath`, guarded by `LXQ_HAS_XPATH3`) implements an HTML5-focused XPath 3.1 engine over `libxml2`:

* **Axes & Node Tests:** All 13 axes (`child`, `descendant`, `attribute`, `self`, `descendant-or-self`, `following-sibling`, `following`, `namespace`, `parent`, `ancestor`, `preceding-sibling`, `preceding`, `ancestor-or-self`), `NameTest` (`*`, `prefix:*`, `Q{uri}*`, `*:local`, `prefix:local`, `Q{uri}local`), and `KindTest` (`node()`, `text()`, `comment()`, `processing-instruction()`, `element()`, `attribute()`, `document-node()`, `namespace-node()`).
* **Expressions & Operators:** Path expressions (`/` and `//`), predicates (`[...]`), arithmetic (`+`, `-`, `*`, `div`, `idiv`, `mod`), value & general comparisons (`eq`..`ge`, `=`..`>=`), node comparisons (`is`, `<<`, `>>`), set operations (`union`/`|`, `intersect`, `except`), range (`to`), string concatenation (`||`), arrow (`=>`), simple map (`!`), and lookup (`?`).
* **Control Flow & Functional Programming:** `for`/`let`/`where` FLWOR expressions, `if`/`then`/`else`, `some`/`every`, `try`/`catch` (with `$err:*` bindings), inline `function(...) { ... }`, named function references (`name#arity`), partial function application (`?`), `map { ... }`, `array { ... }` / `[ ... ]`, and `instance of` / `treat as` / `cast as` / `castable as`.
* **Built-in Function Namespaces:** `fn:*` (core, UTF-8 string, `re2` regex, `jsoncons` JSON, `utf8proc` Unicode normalization/collations, higher-order sequence functions), `math:*`, `map:*`, `array:*`, and `xs:*` type constructors.
* **Custom Context:** `XPathContext` supports binding variables (`setVariable`), namespace prefixes (`setNamespace`), custom C++ callables (`registerFunction`), and collations (`setDefaultCollation`).

---

## Requirements & Dependencies

* **C++ Compiler:** C++17 compatible compiler (GCC 9+, Clang 10+, MSVC 2019+)
* **Build System:** CMake 3.20+
* **Required Library:**
  * [libxml2](https://gitlab.gnome.org/GNOME/libxml2)
* **XPath 3.1 Dependencies** *(only when `LXML2_QUERY_XPATH3=ON`; automatically fetched via `CPM.cmake` if not already installed on the system)*:
  * [utf8proc](https://github.com/JuliaStrings/utf8proc) (v2.9.0)
  * [fast_float](https://github.com/fastfloat/fast_float) (v6.1.6)
  * [jsoncons](https://github.com/danielaparker/jsoncons) (v0.178.0)
  * [re2](https://github.com/google/re2) (2023-03-01)
* **Optional HTML5 Dependency** *(only when `LXML2_QUERY_HTML5=ON`; automatically fetched via `CPM.cmake` if not already installed on the system)*:
  * [lexbor](https://github.com/lexbor/lexbor) (v2.4.0)
* **Test Dependency** *(automatically fetched by CMake when `LXML2_QUERY_TESTS=ON`)*:
  * [GoogleTest](https://github.com/google/googletest)

### Installing System Dependencies

**Ubuntu / Debian:**
```bash
sudo apt-get update
sudo apt-get install -y cmake build-essential libxml2-dev
```

**macOS (Homebrew):**
```bash
brew install cmake libxml2
```

**Windows (vcpkg):**
```bash
vcpkg install libxml2:x64-windows
```

---

## Building and Testing

### 1. Build the Library

```bash
# Clone the repository
git clone https://github.com/MateusGPe/lxml2-query.git
cd lxml2-query

# Configure build (CSS + XPath 3.1)
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Or configure with full WHATWG HTML5 parsing (lexbor -> libxml2 tree)
# cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_HTML5=ON

# Or configure CSS-only build (zero extra dependencies beyond libxml2)
# cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_XPATH3=OFF

# Build
cmake --build build --config Release
```

### 2. Build and Run Tests

To enable the test suite, pass `-DLXML2_QUERY_TESTS=ON`:

```bash
# Configure with tests enabled
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_TESTS=ON

# Build
cmake --build build --config Release

# Run all unit and E2E tests via CTest
ctest --test-dir build --output-on-failure

# Or execute the unit test runner binary directly
./build/tests/lxml2-query-test
```

### CMake Options

| Option | Default | Description |
| :--- | :--- | :--- |
| `LXML2_QUERY_XPATH3` | `ON` | Build the XPath 3.1 module (`LXQ_HAS_XPATH3`) |
| `LXML2_QUERY_HTML5` | `OFF` | Use `lexbor` HTML5 parser backend in `Document::parse`/`parseMemory` (`LXQ_HAS_HTML5`) |
| `LXML2_QUERY_PUBLIC_XPATH_DEPS` | `OFF` | Link XPath third-party dependencies publicly instead of privately |
| `LXML2_QUERY_TESTS` | `OFF` | Build GoogleTest unit & E2E test suites |
| `LXML2_QUERY_SANITIZE` | `OFF` | Enable Address and Undefined Behavior Sanitizers |
| `LXML2_QUERY_COVERAGE` | `OFF` | Enable `gcov` code coverage instrumentation (non-MSVC) |
| `LXML2_QUERY_CLANG_TIDY` | `OFF` | Enable Clang-Tidy static analysis |
| `LXML2_QUERY_INSTALL` | `OFF` | Generate installation targets and CMake package files |
| `LXML2_QUERY_FUZZING` | `OFF` | Build parser fuzzing target (`fuzz-parser`) |
| `BUILD_SHARED_LIBS` | `OFF` | Build as a shared library (`.so`/`.dylib`/`.dll`) instead of static |

---

## Integration in CMake Projects

### Using `add_subdirectory` or `FetchContent`

```cmake
# Using add_subdirectory
add_subdirectory(lxml2-query)

# Link to your target
target_link_libraries(my_app PRIVATE lxml2-query)
# Or using the alias target:
# target_link_libraries(my_app PRIVATE mgp::lxml2-query)
```

### Using Installed Package (`find_package`)

If built and installed with `-DLXML2_QUERY_INSTALL=ON`:

```cmake
find_package(lxml2-query REQUIRED)

target_link_libraries(my_app PRIVATE lxml2-query::lxml2-query)
```

---

## License & Acknowledgments

This project is licensed under the MIT License. All third-party dependencies use permissive, MIT-compatible licenses (`MIT`, `BSD-3-Clause`, `BSL-1.0`, and optional `Apache-2.0` for `lexbor` when `LXML2_QUERY_HTML5=ON`). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party attribution, `NOTICE` text, and license compatibility details.

* Built with [libxml2](https://gitlab.gnome.org/GNOME/libxml2).
* CSS selector engine inspired by [gumbo-query](https://github.com/lazytiger/gumbo-query/) and [Cascadia](https://github.com/andybalholm/cascadia).
* XPath 3.1 engine modeled after [goxpath](https://github.com/speedata/goxpath) (BSD-3-Clause) and [helium](https://github.com/lestrrat-go/helium) (MIT).
