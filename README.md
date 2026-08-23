# lxml2-query: Robust CSS Selector Engine for libxml2

[![CMake Multi-Platform CI](https://github.com/MateusGPe/lxml2-query/actions/workflows/cmake-single-platform.yml/badge.svg)](https://github.com/MateusGPe/lxml2-query/actions/workflows/cmake-single-platform.yml)

**lxml2-query** is a high-performance, modern C++17 library that brings comprehensive CSS selector querying to HTML and XML documents parsed by [libxml2](https://gitlab.gnome.org/GNOME/libxml2). Built upon the foundation of [Cascadia](https://github.com/andybalholm/cascadia) and inspired by [gumbo-query](https://github.com/lazytiger/gumbo-query/), lxml2-query provides a reliable, actively maintained solution with extensive selector coverage, UTF-8 support, and intuitive DOM navigation.

---

## Key Features

* **HTML & XML Parsing:** Full support for parsing and querying both HTML documents (`parse`, `parseMemory`) and XML documents (`parseXml`, `parseXmlMemory`) via libxml2.
* **Extensive CSS Selector Coverage:** Implements CSS level 1–4 selectors including universal, type, class, ID, attribute matchers, combinators, and pseudo-classes.
* **Full UTF-8 & Unicode Escape Support:** Native handling of non-ASCII identifiers, classes, IDs, attribute values (e.g. accented characters, CJK characters) and standard CSS Unicode escape sequences (e.g. `\0000e7` or `\e7 `).
* **Rich DOM Navigation:** Methods on `Node` for parent, children, siblings, closest ancestor (`Closest`), class list, attributes, text extraction, and scoped sub-queries.
* **Regex Matching:** Supports regex attribute matching via `[attr#=/regex/]` as well as text regex pseudo-classes `:matches('regex')` and `:matches-own('regex')`.
* **Enhanced Error Handling:** Clear, structured exception hierarchy (`lxml2::ParseException`, `lxml2::DocumentException`) with parse offset locations for invalid selectors.
* **Modern C++17 & CMake:** Clean build configuration supporting Linux, macOS, and Windows (MSVC), with sanitizers (`-fsanitize=address,undefined`), clang-tidy integration, and CMake package exports (`find_package`).

---

## Quick Start (C++ Example)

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

---

## Selector Reference

### Basic Selectors

| Selector | Description | Example |
| :--- | :--- | :--- |
| `*` | Universal selector (matches any element) | `*` |
| `element` | Type selector | `div`, `h1`, `p` |
| `.class` | Class selector (supports UTF-8 & escapes) | `.btn`, `.destaque-área` |
| `#id` | ID selector (supports UTF-8 & escapes) | `#header`, `#cabeçalho` |

### Attribute Selectors

| Selector | Description | Example |
| :--- | :--- | :--- |
| `[attr]` | Attribute existence | `[disabled]`, `[required]` |
| `[attr=value]` | Exact value match | `[type="text"]`, `[lang="en"]` |
| `[attr~=value]` | Whitespace-separated list includes value | `[class~="active"]` |
| `[attr\|=value]` | Prefix match (exact or followed by `-`) | `[lang\|="en"]` |
| `[attr^=value]` | Attribute starts with value | `[href^="https://"]` |
| `[attr$=value]` | Attribute ends with value | `[href$=".pdf"]` |
| `[attr*=value]` | Substring contains value | `[title*="preview"]` |
| `[attr#=/regex/]` | Regular expression match | `[data-id#=/^item-\d+$/]` |
| `[attr=val i]` | Case-insensitive attribute match | `[title*="hello" i]` |
| `[attr=val s]` | Case-sensitive attribute match | `[title*="Hello" s]` |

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
* `:nth-child(An+B)` / `:nth-last-child(An+B)`: Matches elements based on index (supports formula like `2n+1`, `odd`, `even`).
* `:nth-of-type(An+B)` / `:nth-last-of-type(An+B)`: Matches elements of same tag type based on index.
* `:root`: Root element of the document.
* `:empty`: Elements with no element or text children.

#### Relational & Functional

* `:not(selector)`: Negation pseudo-class.
* `:has(selector)`: Matches element if any descendant matches `selector`.
* `:has-child(selector)`: Matches element if any direct child matches `selector`.

#### Text Matching

* `:contains('text')`: Subtree text contains substring (case-insensitive).
* `:contains-own('text')`: Direct text content contains substring (case-insensitive).
* `:matches('regex')`: Regular expression match against element's entire text content.
* `:matches-own('regex')`: Regular expression match against element's direct text content.

#### Form & Link State

* `:enabled` / `:disabled`: Enabled / disabled form elements.
* `:checked`: Checked checkboxes or radio buttons.
* `:link` / `:any-link`: Hyperlink elements (`<a>`, `<area>`, `<link>` with `href`).
* `:lang(code)`: Matches elements based on `lang` attribute or document language.

---

## Requirements & Dependencies

* **C++ Compiler:** C++17 compatible compiler (GCC 9+, Clang 10+, MSVC 2019+)
* **Build System:** CMake 3.20+
* **Libraries:**
  * [libxml2](https://gitlab.gnome.org/GNOME/libxml2)
  * [GoogleTest](https://github.com/google/googletest) (automatically fetched by CMake when tests are enabled)

### Installing Dependencies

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

# Configure build
cmake -B build -DCMAKE_BUILD_TYPE=Release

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

# Run tests via CTest
ctest --test-dir build --output-on-failure

# Or execute the test runner binary directly
./build/tests/lxml2-query-test
```

### CMake Options

| Option | Default | Description |
| :--- | :--- | :--- |
| `LXML2_QUERY_TESTS` | `OFF` | Build GoogleTest test suite (`lxml2-query-test`) |
| `LXML2_QUERY_SANITIZE` | `OFF` | Enable Address and Undefined Behavior Sanitizers |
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

This project is licensed under the MIT License.

* Built with [libxml2](https://gitlab.gnome.org/GNOME/libxml2).
* Inspired by [gumbo-query](https://github.com/lazytiger/gumbo-query/) and [Cascadia](https://github.com/andybalholm/cascadia).