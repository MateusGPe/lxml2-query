[← README](../README.md) · [API Reference](api.md) · [CSS Selectors](css.md) · [XPath 3.1](xpath.md) · **Standards Conformance** · [DOM Backends](backends.md)

# Standards Conformance & Verification

`lxml2-query` treats standards conformance as a first-class engineering invariant. In addition to its native unit, end-to-end, adversarial, and fuzzing suites, the repository vendors and executes thousands of official W3C and industry-standard conformance test cases directly in CTest.

---

## Table of Contents

- [Verification Overview](#verification-overview)
- [XPath 3.1 Conformance (`w3c/qt3tests`)](#xpath-31-conformance-w3cqt3tests)
- [CSS Selectors Conformance (`WPT`, `soupsieve`, `css-select`)](#css-selectors-conformance-wpt-soupsieve-css-select)
- [Running Conformance Tests](#running-conformance-tests)
- [Manifest & XFail Governance](#manifest--xfail-governance)
- [Reproducing & Updating Vendored Suites](#reproducing--updating-vendored-suites)

---

## Verification Overview

```mermaid
flowchart TB
    subgraph External["Vendored Standards Suites (lxml2-query-conformance)"]
        QT3["W3C QT3 XPath 3.1\n13,273 passing · 7,701 xfail"]
        CSS["WPT / soupsieve / css-select\n249 passing · 92 xfail · 5 skipped"]
    end
    subgraph Internal["Native Test Suites (lxml2-query-test)"]
        Unit["Unit & Adversarial Tests\nCSS, XPath, DOM, Resource Limits"]
        Parity["Cross-Backend Parity\nlibxml2 vs. lexbor"]
        E2E["XPath E2E Tiers 1–5\nReal-world HTML5/XML & DoS"]
    end
    subgraph Hardening["Continuous Hardening"]
        San["ASan + UBSan\n(LXML2_QUERY_SANITIZE)"]
        Fuzz["LibFuzzer / Parser Fuzz\n(LXML2_QUERY_FUZZING)"]
        CI["Multi-OS CI Matrix\nLinux · macOS · Windows"]
    end
```

| Suite / Layer | Runner Binary / Target | Coverage & Metrics | Source |
| :--- | :--- | :--- | :--- |
| **W3C QT3 (XPath 3.1)** | `lxml2-query-conformance` (`Qt3Conformance.RunXP31Suite`) | **13,273 passing** / 20,975 vendored XP31+ cases (7,701 tracked xfails) | [w3c/qt3tests](https://github.com/w3c/qt3tests) |
| **CSS Selectors** | `lxml2-query-conformance` (`CssConformance.RunExternalSuites`) | **249 passing** / 346 vendored pure-DOM cases (92 tracked xfails, 5 skipped) | [WPT](https://github.com/web-platform-tests/wpt), [soupsieve](https://github.com/facelessuser/soupsieve), [css-select](https://github.com/fb55/css-select) |
| **Unit, Parity & E2E** | `lxml2-query-test` | **695 CTest cases** across CSS, XPath 3.1, DOM, backend parity, resource limits, and E2E Tiers 1–5 | `tests/*Test.cpp`, `tests/e2e/` |
| **Sanitizers & Fuzzing** | `lxml2-query-test`, `fuzz-parser` | AddressSanitizer + UndefinedBehaviorSanitizer (`LXML2_QUERY_SANITIZE=ON`), parser fuzzing (`LXML2_QUERY_FUZZING=ON`) | [FuzzParser.cpp](../tests/FuzzParser.cpp) |

---

## XPath 3.1 Conformance (`w3c/qt3tests`)

The XPath 3.1 conformance runner ([Qt3ConformanceTest.cpp](../tests/conformance/Qt3ConformanceTest.cpp)) executes **20,975** vendored `XP31+` test cases extracted from the official W3C [qt3tests](https://github.com/w3c/qt3tests) repository (commit `201a6e466940cdfc727f4babfedcde5332b9f578`, W3C Test Suite License).

* **Passing Cases:** **13,273** verified passing assertions covering core path navigation, all 13 axes, `NameTest`/`KindTest`, arithmetic, comparisons, sequence expressions, FLWOR (`for`/`let`/`where`), quantified expressions, `try`/`catch`, maps, arrays, inline/higher-order functions, arrow/simple-map/lookup operators, `fn:*`, `math:*`, `map:*`, `array:*`, and `xs:*` constructors.
* **Tracked Expected Failures (`xfail`):** **7,701** cases are tracked in [qt3_manifest.json](../tests/conformance/qt3_manifest.json). These represent features outside the library's HTML5-profile scope (such as XML Schema-aware typing, XSLT/XQuery-specific environment dependencies, or unimplemented optional specs—see [XPath 3.1 Spec Gaps](xpath.md#unsupported-features-spec-gaps)).
* **Fixture Documents:** Associated W3C XML fixtures are vendored under `tests/conformance/data/qt3_docs/`.

---

## CSS Selectors Conformance (`WPT`, `soupsieve`, `css-select`)

The CSS conformance runner ([CssConformanceTest.cpp](../tests/conformance/CssConformanceTest.cpp)) executes **346** pure-DOM selector cases aggregated from three industry-standard suites:

1. **Web Platform Tests (`wpt`):** `css/selectors/` (W3C 3-Clause BSD / W3C Test Suite License).
2. **Soup Sieve (`soupsieve`):** CSS1–4 selector suite (MIT License).
3. **css-select (`css-select`):** Sizzle, Qwery, and NWMatcher selector suites (BSD-2-Clause License).

* **Passing Cases:** **249** verified passing cases.
* **Tracked Expected Failures (`xfail`):** **92** cases tracked in [css_manifest.json](../tests/conformance/css_manifest.json) (e.g., browser-layout pseudo-classes like `:hover`/`:focus`, pseudo-elements, or unimplemented CSS4/5 features—see [CSS Spec Gaps](css.md#unsupported-features-spec-gaps)).
* **Skipped Cases:** **5** cases skipped at runtime by the runner.

---

## Running Conformance Tests

Conformance tests are **enabled automatically** whenever `LXML2_QUERY_TESTS=ON` (controlled by `LXML2_QUERY_CONFORMANCE_TESTS`, which defaults to `ON` when `LXML2_QUERY_TESTS=ON`).

```bash
# Configure and build with tests + conformance suites
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLXML2_QUERY_TESTS=ON
cmake --build build --config Release --parallel

# Run all 697 CTest targets (695 unit/E2E + 2 conformance suites)
ctest --test-dir build --output-on-failure
```

### Filtering & Reporting

To run only the conformance suites or print detailed pass/xfail/xpass summaries, set `LXQ_CONFORMANCE_REPORT=1`:

```bash
# Run only the conformance binary directly
LXQ_CONFORMANCE_REPORT=1 ./build/bin/lxml2-query-conformance

# Or run via CTest with verbose output
LXQ_CONFORMANCE_REPORT=1 ctest --test-dir build -R Conformance -V
```

To disable the vendored conformance runner (for example, in fast inner-loop unit test builds or CSS-only builds where `LXML2_QUERY_XPATH3=OFF`):

```bash
cmake -B build -DLXML2_QUERY_TESTS=ON -DLXML2_QUERY_CONFORMANCE_TESTS=OFF
```

> [!NOTE]
> When `LXML2_QUERY_XPATH3=OFF`, `Qt3ConformanceTest.cpp` is automatically excluded from `lxml2-query-conformance`, leaving only `CssConformanceTest.cpp`.

---

## Manifest & XFail Governance

Both runners enforce strict regression control via JSON manifests ([qt3_manifest.json](../tests/conformance/qt3_manifest.json) and [css_manifest.json](../tests/conformance/css_manifest.json)):

* **`xfail`:** Known unsupported cases. If a previously failing case starts passing (`xpass`), or if a non-manifested case fails (`unexpected_fail`), the runner flags it so manifests stay exact and regressions are caught immediately.
* **`skip`:** Cases excluded before execution (currently `0` in both manifests).

---

## Reproducing & Updating Vendored Suites

The vendored datasets under `tests/conformance/data/` are generated reproducibly by three Python scripts in [scripts/](../scripts/):

1. **[fetch_conformance_tests.py](../scripts/fetch_conformance_tests.py):** Shallow-clones (and sparse-checkouts `wpt/css/selectors`) upstream suites into the gitignored `tests/external/` directory.
2. **[extract_qt3_conformance.py](../scripts/extract_qt3_conformance.py):** Filters `w3c/qt3tests` to `XP31+` cases (excluding XQuery-only, schema-aware, and unsupported optional features) and emits `qt3_conformance.json` + `qt3_docs/`.
3. **[extract_css_conformance.py](../scripts/extract_css_conformance.py):** Extracts pure-DOM selector test cases from `soupsieve`, `css-select`, and `wpt` into `css_conformance.json`.

See [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) for full upstream attribution, pinned commits, and license compatibility details.
