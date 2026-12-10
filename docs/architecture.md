# `lxml2-query` Architecture & Extension Guide

This document defines the architectural boundaries that keep `lxml2-query` modular, DRY, and extensible.

## 1. Layered Architecture

```
+-------------------------------------------------------+
| Public C++17 API (include/Document.h, Node.h,         |
| QueryResult.h, Exceptions.h, Helpers.h)               |
+---------------------------+---------------------------+
                            |
            +---------------+---------------+
            v                               v
+-----------------------+       +-----------------------+
| CSS Selector Engine   |       | XPath 3.1 Engine      |
| (include/css/,        |       | (include/xpath/,      |
|  source/css/)         |       |  source/xpath/)       |
+-----------+-----------+       +-----------+-----------+
            |                               |
            +---------------+---------------+
                            v
+-------------------------------------------------------+
| DOM Backend Abstraction (include/DomBackend.h)        |
| lxq::NativeDocPtr, lxq::NativeNodePtr, lxq::dom::*    |
+---------------------------+---------------------------+
                            |
            +---------------+---------------+
            v                               v
+-----------------------+       +-----------------------+
| DomLibXml2            |       | DomLexbor             |
| (include/backend/     |       | (include/backend/     |
|  DomLibXml2.h)        |       |  DomLexbor.h)         |
+-----------------------+       +-----------------------+
```

## 2. Pluggable DOM Backend Contract

All DOM access MUST go through `lxq::dom::*` defined in `include/DomBackend.h` and implemented by backend headers in `include/backend/`.

To add a new DOM backend:
1. Implement the `lxq::dom::*` contract (`NativeDocPtr`, `NativeNodePtr`, node type, traversal, attribute/text/namespace access, serialization, and memory management) in `include/backend/Dom<Backend>.h`.
2. Wire the backend option in `CMakeLists.txt` and `include/DomBackend.h`.
3. Add a strict preset in `CMakePresets.json` and sanitizer/build jobs in `.github/workflows/ci.yml`.
4. Verify 100% pass rate on `tests/BackendParityTest.cpp` and conformance suites (`tests/conformance/`).

## 3. Query Engine Extension Points

- **CSS Selectors** (`include/css/`, `source/css/`): Lexer -> Parser -> `Selector` AST -> `matches()` / `MatchAllOrdered()`. New CSS4 pseudo-classes or combinators should extend `UnarySelector` / `BinarySelector` without coupling to a specific DOM backend.
- **XPath 3.1+** (`include/xpath/`, `source/xpath/`): Lexer -> Parser -> AST -> `XPathEval` + `XPathNodeAdapter` + `XPathFunctions*`. New functions register cleanly in the function dispatch tables; node operations go through `XPathNodeAdapter` -> `lxq::dom::*`.
- **DOM Mutation** (future): Mutation primitives should be added to `lxq::dom::*` first, verified for cross-backend parity, and then exposed on `Node` / `Document`.

## 4. Performance & Resource-Safety Invariants

- **Zero-Allocation Hot Paths**: Prefer `std::string_view` and callback/visitor APIs (`ForEachChild`, `ForEachAttribute`, etc.) in traversal and selector matching.
- **Bounded Execution**: Parsers and evaluators must enforce configurable recursion depth, node/step limits, and safe regex evaluation (`source/css/RegexEngine.cpp` / RE2). Every limit must have regression tests in `tests/ResourceLimitsAuditTest.cpp` and `tests/SecurityAndStabilityTest.cpp`.

## 5. Language Bindings & Packaging Readiness

- Keep public headers C++17-clean and symbol visibility controlled via `LXQ_API` (`include/Platform.h`) for both shared (`BUILD_SHARED_LIBS=ON`) and static (`LXQ_STATIC_DEFINE`) builds.
- Future C ABI (`lxml2_query_c.h`) or Python/Node/Rust bindings should wrap `Document`, `Node`, and `QueryResult` via opaque handles without leaking backend-specific pointers.

## 6. Phase 2 Refactoring Backlog (Tracked Hotspots)

Large files targeted for incremental DRY/KISS decomposition under full test coverage:
- `source/xpath/XPathAtomicValue.cpp`
- `source/xpath/XPathEval.cpp`
- `source/xpath/XPathParser.cpp`
- `source/xpath/XPathTemporal.cpp`
- `source/xpath/XPathNumeric.cpp`
- `source/css/Parser.cpp`
- `include/Helpers.h`
