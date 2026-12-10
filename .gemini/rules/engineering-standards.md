---
description: Mandatory Hard TDD, DRY, KISS, and architecture rules for lxml2-query
---

# `lxml2-query` Engineering Standards

Read and strictly follow [AGENTS.md](../../AGENTS.md) and [docs/architecture.md](../../docs/architecture.md) for every change in this workspace.

## Non-Negotiable Workflow
1. **Red-Green-Refactor**: Write the failing test in `tests/` first, run it to confirm failure, implement the minimal fix, then refactor.
2. **Backend Parity**: Test every DOM/query change against both `strict-libxml2` and `strict-lexbor` presets.
3. **DRY & KISS**: Keep functions short and flat (cognitive complexity <= 25 per `.clang-tidy`). Extract shared logic instead of duplicating across backends or modules.
4. **DOM Boundary**: Never bypass `lxq::dom::*` (`include/DomBackend.h`) in query engines or public wrappers.
5. **Verification**: Run `./scripts/verify.sh` before finishing. Zero warnings under `-Werror` (`LXML2_QUERY_STRICT=ON`), zero `clang-format` diffs, and zero `clang-tidy` errors on modified files.
