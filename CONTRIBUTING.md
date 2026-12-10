# Contributing to `lxml2-query`

Thank you for contributing! `lxml2-query` enforces strict engineering standards to keep the codebase fast, safe, and easy to extend across backends and query engines.

## Development Setup

We use `CMakePresets.json` for standardized builds:

```bash
# Strict build + tests (libxml2)
cmake --preset strict-libxml2
cmake --build --preset strict-libxml2 --parallel
ctest --preset strict-libxml2

# Strict build + tests (lexbor)
cmake --preset strict-lexbor
cmake --build --preset strict-lexbor --parallel
ctest --preset strict-lexbor
```

## Mandatory Workflow (Hard TDD)

1. **Write a failing test first** in `tests/` (unit test, cross-backend parity test in `tests/BackendParityTest.cpp`, or resource-limit test).
2. **Verify the test fails** for the expected reason.
3. **Implement the minimal change** in `include/` or `source/`.
4. **Refactor** for DRY and KISS while keeping all tests green.

## Quality & Verification Gate

Run the verification script before opening a PR:

```bash
./scripts/verify.sh
```

Options:
- `./scripts/verify.sh --quick` — format/tidy changed files + `strict-libxml2`
- `./scripts/verify.sh --sanitizers` — also runs ASan + UBSan on both `libxml2` and `lexbor`
- `./scripts/verify.sh --coverage` — enforces >= 90% line coverage via `gcovr`
- `./scripts/verify.sh --base origin/main` — checks all files changed relative to `origin/main`

## Code Style & Architecture

- **Formatting**: `.clang-format` (Allman braces, tab indentation, right-aligned pointers/references, 120-column limit).
- **Static Analysis**: `.clang-tidy` (`bugprone-*`, `modernize-*`, `performance-*`, `readability-function-cognitive-complexity` <= 25).
- **Compiler Strictness**: CI builds with `LXML2_QUERY_STRICT=ON` (`-Werror`, `-Wpedantic`, `-Wshadow`, `-Wconversion`).
- **Architecture**: See [docs/architecture.md](docs/architecture.md) for the DOM backend contract, query engine boundaries, and extension guidelines.
