# AGENTS.md — Engineering & Quality Standards for `lxml2-query`

All AI coding agents and automated contributors working in this repository MUST follow these rules without exception.

## 1. Hard TDD (Red -> Green -> Refactor)
- **Red**: Before writing or modifying production code (`include/`, `source/`), write or update a failing unit, parity, or resource-limit test in `tests/`. Run the test binary and observe the failure.
- **Green**: Write the minimal, clean implementation required to make the failing test(s) pass.
- **Refactor**: Clean up duplication, simplify control flow, and improve naming while keeping all tests green.
- **Parity Mandate**: Any change to DOM traversal, serialization, parsing, or query semantics MUST include or pass cross-backend parity tests (`tests/BackendParityTest.cpp`) across both `LIBXML2` and `LEXBOR`.
- **Resource & Fuzz Safety**: Parser, lexer, and evaluator changes MUST include edge-case and resource-limit tests (depth, node count, memory/regex bounds) and pass ASan/UBSan (`sanitizers-libxml2`, `sanitizers-lexbor`).

## 2. DRY (Don't Repeat Yourself)
- Never duplicate logic across `DomLibXml2.h` / `DomLexbor.h`, CSS selectors, or XPath modules. Extract shared helpers, templates, or internal traits instead.
- Before adding a new helper to `include/Helpers.h` or `include/xpath/detail/`, check if an existing utility already covers it.

## 3. KISS (Keep It Simple, Stupid)
- Keep functions small, single-purpose, and with shallow nesting (use early returns).
- Respect `.clang-tidy` cognitive complexity limits (`readability-function-cognitive-complexity`, threshold <= 25).
- Avoid speculative abstractions; design clean, narrow interfaces.

## 4. Solid Base & Future Expansion Rules
- **Backend Isolation**: Public headers (`Document.h`, `Node.h`, `QueryResult.h`) and query engines (`source/css/`, `source/xpath/`) MUST access the DOM exclusively through `lxq::dom::*` (`include/DomBackend.h`) — never call raw `xmlNodePtr` or `lxb_dom_node_t*` APIs outside `include/backend/`.
- **Zero-Allocation Hot Paths**: Prefer `std::string_view` and visitor/callback APIs over allocating temporary `std::string` or `std::vector` in traversal and matching loops.
- **ABI / API Hygiene**: Mark public APIs with `LXQ_API` (`include/Platform.h`), preserve `[[nodiscard]]` and `noexcept` where appropriate, and keep C++17 compatibility (`cxx_std_17`).

## 5. Mandatory Verification Gate
Before concluding any task, you MUST run:
```bash
./scripts/verify.sh
```
(Or `./scripts/verify.sh --sanitizers` when modifying memory-sensitive parser/DOM/XPath code.)
Do not report a task complete if formatting, `clang-tidy`, strict `-Werror` builds (`strict-libxml2` and `strict-lexbor`), or any `ctest` suite fails.
