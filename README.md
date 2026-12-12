# lxml2-query

**Modern C++17 CSS Selectors (Levels 1–4/5) & XPath 3.1 (HTML5 Profile) Query Engine for `libxml2` and `lexbor`**

[![CI](https://github.com/MateusGPe/lxml2-query/actions/workflows/ci.yml/badge.svg)](https://github.com/MateusGPe/lxml2-query/actions/workflows/ci.yml)
[![DevSkim](https://github.com/MateusGPe/lxml2-query/actions/workflows/devskim.yml/badge.svg)](https://github.com/MateusGPe/lxml2-query/actions/workflows/devskim.yml)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![CMake](https://img.shields.io/badge/CMake-3.20%2B-064F8C.svg)](https://cmake.org/)
[![W3C QT3](https://img.shields.io/badge/W3C%20QT3%20XPath%203.1-15%2C258%20passing-brightgreen.svg)](docs/conformance.md)
[![CSS Conformance](https://img.shields.io/badge/CSS%20WPT%20%2F%20Suites-268%20passing-brightgreen.svg)](docs/conformance.md)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](THIRD_PARTY_NOTICES.md)

[API Reference](docs/api.md) · [CSS Selectors](docs/css.md) · [XPath 3.1](docs/xpath.md) · [Standards Conformance](docs/conformance.md) · [DOM Backends](docs/backends.md)

---

**lxml2-query** brings both **CSS Selectors** and **XPath 3.1 (HTML5 Profile)** querying to HTML and XML documents over a single cohesive, zero-allocation-friendly C++17 DOM surface (`Document`, `Node`, `QueryResult`). Choose between [libxml2](https://gitlab.gnome.org/GNOME/libxml2) (optionally paired with [lexbor](https://github.com/lexbor/lexbor) WHATWG HTML5 parsing) or standalone `lexbor` as a compile-time backend, backed by **16,200+ passing automated tests** including vendored W3C and Web Platform Tests conformance suites.

```mermaid
flowchart LR
    Input["HTML5 / XML Input"] --> Backend
    subgraph Backend["Compile-Time DOM Backend"]
        direction TB
        B1["libxml2 (Default)"]
        B2["libxml2 + lexbor HTML5"]
        B3["lexbor Standalone"]
    end
    Backend --> DOM["Unified DOM Surface\nDocument · Node · QueryResult"]
    DOM --> CSS["CSS Selectors Engine\nLevels 1–4 + CSS5 Draft"]
    DOM --> XPath["XPath 3.1 Engine\nHTML5 Profile · XDM"]
    DOM --> ZeroAlloc["Zero-Alloc Traversal\nForEach* · Views · Xml/Html"]
```

---

## Key Features

* **Standards-Verified Conformance:** Continuously tested against **20,975** vendored W3C `qt3tests` XPath 3.1 cases (**15,258 passing**) and **346** pure-DOM CSS selector cases from WPT, `soupsieve`, and `css-select` (**268 passing**), alongside **706** native unit, backend-parity, and E2E tests. See [Standards Conformance](docs/conformance.md).
* **Dual Query Engines on One DOM:** Query `Document` and `Node` using CSS selectors (`Find`, `FindFirst`, `Matches`) or XPath 3.1 (`EvaluateXPath`, `FindXPath`), with clean compile-time separation (`LXML2_QUERY_XPATH3=ON/OFF`).
* **Pluggable Compile-Time DOM Backends:** Build against `libxml2` (`LXML2_QUERY_BACKEND=LIBXML2`), `libxml2` + WHATWG `lexbor` HTML5 parsing (`LXML2_QUERY_HTML5=ON`), or standalone `lexbor` (`LXML2_QUERY_BACKEND=LEXBOR`) with zero external system dependencies. See [DOM Backends](docs/backends.md).
* **Zero-Allocation Traversal & Views:** High-throughput scraping primitives on `Node` and `Helpers.h` (`ForEachElementChild`, `ForEachDescendant`, `ForEachAttribute`, `LocalNameView`, `TextData`, `IsTag`, `FindFirst`, `Matches`, `OuterXml`, `InnerXml`) avoid intermediate allocations and raw handle unwrapping.
* **Extensive CSS Selector Coverage:** Implements CSS Levels 1–4 selectors (plus select CSS5 draft pseudo-classes) including namespaces, universal, type, class, ID, attribute matchers, combinators, `:has()`, `:is()`, `:where()`, `:not()`, `:nth-child(... of S)`, and text/regex pseudo-classes (`std::regex` or linear-time `RE2` via `LXML2_QUERY_CSS_RE2=ON`).
* **HTML5-Profile XPath 3.1 Engine:** Supports all 13 XPath axes, `NameTest` (wildcards, prefixes, `Q{uri}local` EQNames), `KindTest`, FLWOR (`for`/`let`/`where`), `if`/`then`/`else`, `some`/`every`, `try`/`catch`, `map{}` & `array{}`/`[]`, inline/higher-order functions, arrow (`=>`), simple map (`!`), lookup (`?`), partial application, and `fn:*`/`math:*`/`map:*`/`array:*`/`xs:*` built-ins.
* **Full UTF-8 & Unicode Support:** Native handling of non-ASCII identifiers, classes, IDs, attribute values, CSS Unicode escapes (`\0000e7`), and `utf8proc`-backed Unicode normalization/collations.
* **Structured Error Handling & DoS Bounds:** Typed exception hierarchy (`lxml2::ParseException` with byte `offset()`, `lxml2::DocumentException`, `lxml2::XPathException` with W3C error `code()`, `lxml2::XPathTypeException`), `DepthGuard`, `OpLimit`, and `re2` linear-time regex matching.

---

## Standards Conformance & Testing

| Test Suite | Target / Runner | Verified Coverage | Reference |
| :--- | :--- | :--- | :--- |
| **W3C QT3 (XPath 3.1)** | `lxml2-query-conformance` (`Qt3Conformance.RunXP31Suite`) | **15,258 passing** / 20,975 vendored XP31+ cases (5,717 tracked xfails) | [docs/conformance.md](docs/conformance.md) |
| **CSS Selectors (WPT / soupsieve / css-select)** | `lxml2-query-conformance` (`CssConformance.RunExternalSuites`) | **268 passing** / 346 vendored pure-DOM cases (73 tracked xfails, 5 skipped) | [docs/conformance.md](docs/conformance.md) |
| **Unit, Parity & E2E Tiers 1–5** | `lxml2-query-test` | **706 passing** CTest cases (CSS, XPath 3.1, DOM, backend parity, DoS/limits) | [tests/](tests/) |
| **Sanitizers & Fuzzing** | `LXML2_QUERY_SANITIZE=ON`, `LXML2_QUERY_FUZZING=ON` | ASan + UBSan clean across CI; `fuzz-parser` target | [FuzzParser.cpp](tests/FuzzParser.cpp) |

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
        QueryResult items = doc.Find("ul.items > li[data-category='electronics']");

        for (const auto& item : items) {
            auto name = item.FindFirst(".name");
            auto price = item.FindFirst(".price");

            if (name && price) {
                std::cout << "Product: " << name->Text().value_or("")
                          << " | Price: " << price->Text().value_or("") << "\n";
            }
        }

        if (auto mainDiv = doc.FindFirst("#main")) {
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

When built with `LXML2_QUERY_XPATH3=ON` (enabled by default, defining `LXQ_HAS_XPATH3`), `Document` and `Node` expose `FindXPath` and `EvaluateXPath`:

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
        QueryResult expensive = doc.FindXPath("//li[xs:integer(@data-price) > 100]");
        for (const auto& node : expensive) {
            std::cout << "Match: " << node.Text().value_or("") << "\n";
        }

        // 2. General XPath 3.1 evaluation -> returns lxml2::xpath::XdmValue
        auto total = doc.EvaluateXPath("sum(//li/@data-price ! xs:integer(.))");
        std::cout << "Total price: " << total.stringValue() << "\n";

        // 3. Using XPathContext with variables
        lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNode(doc.getNativeRoot()));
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

### Zero-Allocation DOM Traversal

For crawlers and high-throughput scrapers, `Node` provides callback-based traversal and `std::string_view` accessors with no intermediate `std::vector` or `std::string` allocations (see [API Reference](docs/api.md)):

```cpp
if (auto root = doc.root()) {
    root->ForEachElementDescendant([](const Node& el) {
        if (el.IsTag("a")) {
            el.ForEachAttribute([](std::string_view name, std::string_view val) {
                if (name == "href") {
                    std::cout << val << "\n";
                }
            });
        }
        return true; // return false to short-circuit traversal
    });
}
```

---

## CSS Selector Reference

> [!TIP]
> For the complete CSS Selectors reference—including all pseudo-classes, namespace qualifiers, regex matching, UTF-8 escapes, resource limits, and spec gaps—see **[docs/css.md](docs/css.md)**.

### Basic & Attribute Selectors

| Selector | Description | Example |
| :--- | :--- | :--- |
| `*`, `element`, `.class`, `#id` | Universal, type (with namespaces), class, and ID selectors (UTF-8 & escapes) | `svg\|rect`, `.destaque-área`, `#cabeçalho` |
| `[attr]`, `[attr=val]`, `[attr~=val]`, `[attr\|=val]` | Existence, exact, whitespace-token, and dash-prefix matchers | `[xml\|lang]`, `[class~="active"]`, `[lang\|="en"]` |
| `[attr^=val]`, `[attr$=val]`, `[attr*=val]` | Prefix, suffix, and substring matchers | `[href^="https://"]`, `[href$=".pdf"]` |
| `[attr#=/regex/]`, `[attr=val i \| s]` | Regex attribute matcher and ASCII case-sensitivity flags | `[data-id#=/^item-\d+$/]`, `[title*="hello" i]` |

### Combinators & Pseudo-classes

* **Combinators:** `A B` (descendant), `A > B` (child), `A + B` (adjacent sibling), `A ~ B` (general sibling), `A, B` (union).
* **Tree-Structural:** `:first-child`, `:last-child`, `:first-of-type`, `:last-of-type`, `:only-child`, `:only-of-type`, `:nth-child(An+B [of S])`, `:nth-last-child(An+B [of S])`, `:nth-of-type(An+B)`, `:nth-last-of-type(An+B)`, `:root`, `:scope`, `:empty`, `:blank`.
* **Relational & Functional:** `:is(...)`, `:where(...)`, `:not(...)`, `:has(...)`, `:has-child(...)`.
* **Text Matching:** `:contains('text')`, `:contains-own('text')`, `:matches('regex')`, `:matches-own('regex')`.
* **Form, Linguistic & CSS5 Draft:** `:enabled`, `:disabled`, `:checked`, `:indeterminate`, `:default`, `:required`, `:optional`, `:read-only`, `:read-write`, `:placeholder-shown`, `:link`, `:any-link`, `:lang(...)`, `:dir(ltr | rtl)`, `:open`, `:closed`, `:heading(...)`.

---

## XPath 3.1 Overview (HTML5 Profile)

> [!TIP]
> For the complete XPath 3.1 reference—including all axes, node tests, operators, `fn:*`/`math:*`/`map:*`/`array:*`/`xs:*` function signatures and arities, collations, `re2` regex caveats, limits, and spec gaps—see **[docs/xpath.md](docs/xpath.md)**.

* **Axes & Node Tests:** All 13 axes (`child`, `descendant`, `attribute`, `self`, `descendant-or-self`, `following-sibling`, `following`, `namespace`, `parent`, `ancestor`, `preceding-sibling`, `preceding`, `ancestor-or-self`), `NameTest` (`*`, `prefix:*`, `Q{uri}*`, `*:local`, `prefix:local`, `Q{uri}local`), and `KindTest`.
* **Expressions & Control Flow:** `/`, `//`, `[...]`, arithmetic (`+`, `-`, `*`, `div`, `idiv`, `mod`), comparisons (`eq`..`ge`, `=`..`>=`, `is`, `<<`, `>>`), set ops (`union`/`|`, `intersect`, `except`), `to`, `||`, `=>`, `!`, `?`, FLWOR (`for`/`let`/`where`), `if`/`then`/`else`, `some`/`every`, `try`/`catch`, inline/higher-order functions, `map{}`, `array{}`/`[]`, and type expressions (`instance of`/`treat as`/`cast as`/`castable as`).
* **Built-in Namespaces:** `fn:*` (UTF-8 strings, `re2` regex, `jsoncons` JSON, `utf8proc` Unicode normalization/collations, higher-order sequence functions), `math:*`, `map:*`, `array:*`, and `xs:*` constructors.

---

## Requirements & Dependencies

* **C++ Compiler:** C++17 compatible compiler (GCC 9+, Clang 10+, MSVC 2019+)
* **Build System:** CMake 3.20+
* **DOM Backend:**
  * [libxml2](https://gitlab.gnome.org/GNOME/libxml2) *(required when `LXML2_QUERY_BACKEND=LIBXML2`, the default)*
  * [lexbor](https://github.com/lexbor/lexbor) (v2.4.0) *(auto-fetched via `CPM.cmake` when `LXML2_QUERY_BACKEND=LEXBOR` or `LXML2_QUERY_HTML5=ON`)*
* **XPath 3.1 Dependencies** *(only when `LXML2_QUERY_XPATH3=ON`; auto-fetched via `CPM.cmake` if not installed)*:
  * [utf8proc](https://github.com/JuliaStrings/utf8proc) (v2.9.0), [fast_float](https://github.com/fastfloat/fast_float) (v6.1.6), [jsoncons](https://github.com/danielaparker/jsoncons) (v0.178.0), [re2](https://github.com/google/re2) (2023-03-01)
* **Test Dependencies** *(auto-fetched via `CPM.cmake` when `LXML2_QUERY_TESTS=ON`)*:
  * [GoogleTest](https://github.com/google/googletest) (v1.15.2), [jsoncons](https://github.com/danielaparker/jsoncons) (v1.3.0 for conformance runner)

### Installing System Dependencies (for default `LIBXML2` backend)

```bash
# Ubuntu / Debian
sudo apt-get update && sudo apt-get install -y cmake build-essential libxml2-dev

# macOS (Homebrew)
brew install cmake libxml2

# Windows (vcpkg)
vcpkg install libxml2:x64-windows
```

---

## Building and Testing

### 1. Build the Library

```bash
git clone https://github.com/MateusGPe/lxml2-query.git
cd lxml2-query

# Default: libxml2 backend + CSS + XPath 3.1
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Optional: libxml2 + WHATWG HTML5 parser (lexbor -> libxml2 tree)
# cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_HTML5=ON

# Optional: standalone lexbor backend (zero external system dependencies)
# cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_BACKEND=LEXBOR

# Optional: CSS-only build (no XPath 3.1 dependencies)
# cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_XPATH3=OFF

cmake --build build --config Release --parallel
```

### 2. Run Unit, E2E & Conformance Tests

```bash
# Configure with tests and vendored conformance suites enabled
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_TESTS=ON
cmake --build build --config Release --parallel

# Run all 709 CTest targets (unit, E2E, QT3 XPath 3.1, CSS, and HTML5 conformance)
ctest --test-dir build --output-on-failure

# Or print detailed conformance metrics
LXQ_CONFORMANCE_REPORT=1 ./build/bin/lxml2-query-conformance
```

### CMake Options

| Option | Default | Description |
| :--- | :--- | :--- |
| `LXML2_QUERY_BACKEND` | `LIBXML2` | Compile-time DOM backend: `LIBXML2` (`LXQ_BACKEND_LIBXML2`) or `LEXBOR` (`LXQ_BACKEND_LEXBOR`) |
| `LXML2_QUERY_XPATH3` | `ON` | Build the XPath 3.1 module (`LXQ_HAS_XPATH3`) |
| `LXML2_QUERY_HTML5` | `OFF` | Use `lexbor` HTML5 parser in `Document::parse`/`parseMemory` when using `LIBXML2` backend (`LXQ_HAS_HTML5`) |
| `LXML2_QUERY_CSS_RE2` | `OFF` | Use linear-time Google RE2 instead of `std::regex` in CSS selectors (`LXQ_CSS_USE_RE2`) |
| `LXML2_QUERY_PUBLIC_XPATH_DEPS` | `OFF` | Link XPath third-party dependencies publicly instead of privately |
| `LXML2_QUERY_TESTS` | `OFF` | Build GoogleTest unit, parity & E2E test suites |
| `LXML2_QUERY_CONFORMANCE_TESTS` | `ON` *(when tests ON)* | Build vendored W3C QT3 & CSS conformance runners (`lxml2-query-conformance`) |
| `LXML2_QUERY_SANITIZE` | `OFF` | Enable Address and Undefined Behavior Sanitizers |
| `LXML2_QUERY_COVERAGE` | `OFF` | Enable `gcov` code coverage instrumentation (non-MSVC) |
| `LXML2_QUERY_CLANG_TIDY` | `OFF` | Enable Clang-Tidy static analysis |
| `LXML2_QUERY_INSTALL` | `OFF` | Generate installation targets and CMake package files |
| `LXML2_QUERY_FUZZING` | `OFF` | Build parser fuzzing target (`fuzz-parser`) |
| `BUILD_SHARED_LIBS` | `OFF` | Build as a shared library (`.so`/`.dylib`/`.dll`) instead of static |

---

## Integration in CMake Projects

```cmake
# Using add_subdirectory or FetchContent
add_subdirectory(lxml2-query)
target_link_libraries(my_app PRIVATE lxml2-query)
# Or via alias: target_link_libraries(my_app PRIVATE mgp::lxml2-query)
```

```cmake
# Using an installed package (-DLXML2_QUERY_INSTALL=ON)
find_package(lxml2-query REQUIRED)
target_link_libraries(my_app PRIVATE lxml2-query::lxml2-query)
```

---

## License & Acknowledgments

Licensed under the MIT License. All third-party dependencies and vendored conformance test suites use permissive or W3C-compatible licenses. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for full attribution, pinned commits, `NOTICE` text, and license compatibility details.

* DOM backends: [libxml2](https://gitlab.gnome.org/GNOME/libxml2) and [lexbor](https://github.com/lexbor/lexbor).
* CSS selector engine inspired by [gumbo-query](https://github.com/lazytiger/gumbo-query/) and [Cascadia](https://github.com/andybalholm/cascadia).
* XPath 3.1 engine modeled after [goxpath](https://github.com/speedata/goxpath) (BSD-3-Clause) and [helium](https://github.com/lestrrat-go/helium) (MIT).
* Conformance suites: [w3c/qt3tests](https://github.com/w3c/qt3tests), [web-platform-tests/wpt](https://github.com/web-platform-tests/wpt), [soupsieve](https://github.com/facelessuser/soupsieve), and [css-select](https://github.com/fb55/css-select).
