#!/usr/bin/env python3
"""Extract pure-DOM CSS selector test cases from external suites into JSON.

Sources:
  - tests/external/soupsieve/tests/
  - tests/external/css-select/test/
  - tests/external/wpt/css/selectors/

Output:
  tests/conformance/generated/css_conformance.json
"""

from __future__ import annotations

import ast
import json
import re
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional


BROWSER_ONLY_TOKENS = (
    ":hover",
    ":active",
    ":focus",
    ":visited",
    ":focus-visible",
    ":focus-within",
    ":target-within",
    ":playing",
    ":paused",
    ":muted",
    ":volume-locked",
    ":buffering",
    ":stalled",
    ":seeking",
    ":picture-in-picture",
    ":fullscreen",
    ":modal",
    ":popover-open",
    "::before",
    "::after",
    "::first-line",
    "::first-letter",
    "::part",
    "::slotted",
    ":host",
    ":host-context",
)


def is_browser_only(selector: str) -> bool:
    low = selector.lower()
    return any(tok in low for tok in BROWSER_ONLY_TOKENS)


def eval_str_node(node: ast.AST, env: Dict[str, str]) -> Optional[str]:
    if isinstance(node, ast.Constant) and isinstance(node.value, str):
        return node.value
    if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name):
        if node.value.id == "self" and node.attr in env:
            return env[node.attr]
    if isinstance(node, ast.Name) and node.id in env:
        return env[node.id]
    if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Add):
        left = eval_str_node(node.left, env)
        right = eval_str_node(node.right, env)
        if left is not None and right is not None:
            return left + right
    return None


def eval_str_list(node: ast.AST) -> Optional[List[str]]:
    if not isinstance(node, (ast.List, ast.Tuple)):
        return None
    out: List[str] = []
    for elt in node.elts:
        if isinstance(elt, ast.Constant) and isinstance(elt.value, str):
            out.append(elt.value)
        else:
            return None
    return out


def extract_soupsieve(root: Path) -> List[Dict[str, Any]]:
    cases: List[Dict[str, Any]] = []
    tests_dir = root / "tests"
    if not tests_dir.exists():
        return cases

    subdirs = [
        "test_level1",
        "test_level2",
        "test_level3",
        "test_level4",
        "test_extra",
        "test_nesting_1",
    ]
    for sub in subdirs:
        sub_dir = tests_dir / sub
        if not sub_dir.exists():
            continue
        for py_file in sorted(sub_dir.glob("test_*.py")):
            try:
                tree = ast.parse(py_file.read_text(encoding="utf-8"))
            except SyntaxError:
                continue

            for node in tree.body:
                if not isinstance(node, ast.ClassDef):
                    continue
                class_env: Dict[str, str] = {}
                for stmt in node.body:
                    if isinstance(stmt, ast.Assign) and len(stmt.targets) == 1:
                        tgt = stmt.targets[0]
                        if isinstance(tgt, ast.Name):
                            val = eval_str_node(stmt.value, class_env)
                            if val is not None:
                                class_env[tgt.id] = val

                for stmt in node.body:
                    if not isinstance(stmt, ast.FunctionDef):
                        continue
                    func_name = stmt.name
                    idx = 0
                    for call in ast.walk(stmt):
                        if not isinstance(call, ast.Call):
                            continue
                        if not isinstance(call.func, ast.Attribute):
                            continue
                        if not (
                            isinstance(call.func.value, ast.Name)
                            and call.func.value.id == "self"
                        ):
                            continue

                        method = call.func.attr
                        if method == "assert_selector" and len(call.args) >= 3:
                            # Skip tests that pass custom namespaces or custom selectors
                            kw_names = {kw.arg for kw in call.keywords if kw.arg}
                            if kw_names & {"namespaces", "custom"}:
                                continue

                            markup = eval_str_node(call.args[0], class_env)
                            selector = eval_str_node(call.args[1], class_env)
                            expected = eval_str_list(call.args[2])
                            if markup is None or selector is None or expected is None:
                                continue
                            if is_browser_only(selector):
                                continue

                            mode = "html"
                            for kw in call.keywords:
                                if kw.arg == "flags":
                                    src = ast.unparse(kw.value)
                                    if "XML" in src or "XHTML" in src:
                                        mode = "xml"

                            idx += 1
                            cases.append(
                                {
                                    "id": f"soupsieve/{sub}/{py_file.stem}/{func_name}#{idx}",
                                    "suite": "soupsieve",
                                    "mode": mode,
                                    "html": markup,
                                    "selector": selector,
                                    "expected_ids": expected,
                                    "expect_error": False,
                                }
                            )
                        elif method == "assert_raises" and len(call.args) >= 2:
                            selector = eval_str_node(call.args[0], class_env)
                            exc_src = ast.unparse(call.args[1])
                            if selector is None or "SelectorSyntaxError" not in exc_src:
                                continue
                            idx += 1
                            cases.append(
                                {
                                    "id": f"soupsieve/{sub}/{py_file.stem}/{func_name}#err{idx}",
                                    "suite": "soupsieve",
                                    "mode": "html",
                                    "html": "<div id='root'></div>",
                                    "selector": selector,
                                    "expected_ids": [],
                                    "expect_error": True,
                                }
                            )
    return cases


def extract_css_select(root: Path) -> List[Dict[str, Any]]:
    cases: List[Dict[str, Any]] = []
    test_dir = root / "test"
    fixtures_dir = test_dir / "fixtures"
    nwmatcher_html_path = fixtures_dir / "nwmatcher.html"
    nwmatcher_ts_path = test_dir / "nwmatcher.ts"

    if nwmatcher_html_path.exists() and nwmatcher_ts_path.exists():
        html = nwmatcher_html_path.read_text(encoding="utf-8")
        ts = nwmatcher_ts_path.read_text(encoding="utf-8")

        # Match: expect(select("...")).toStrictEqual(getByIds("a", "b"))
        pat_ids = re.compile(
            r'expect\(\s*select\(\s*(["\'])(.+?)\1\s*\)\s*\)\.toStrictEqual\(\s*getByIds\(([^)]+)\)\s*\)',
            re.DOTALL,
        )
        for i, m in enumerate(pat_ids.finditer(ts), 1):
            sel = m.group(2)
            if is_browser_only(sel):
                continue
            ids = re.findall(r'["\']([^"\']+)["\']', m.group(3))
            cases.append(
                {
                    "id": f"css-select/nwmatcher#ids_{i}",
                    "suite": "css-select",
                    "mode": "html",
                    "html": html,
                    "selector": sel,
                    "expected_ids": ids,
                    "expect_error": False,
                }
            )

        # Match: expect(select("...")).toHaveLength(0) or .toStrictEqual([])
        pat_empty = re.compile(
            r'expect\(\s*select\(\s*(["\'])(.+?)\1\s*\)\s*\)\.(?:toHaveLength\(\s*0\s*\)|toStrictEqual\(\s*\[\s*\]\s*\))'
        )
        for i, m in enumerate(pat_empty.finditer(ts), 1):
            sel = m.group(2)
            if is_browser_only(sel):
                continue
            cases.append(
                {
                    "id": f"css-select/nwmatcher#empty_{i}",
                    "suite": "css-select",
                    "mode": "html",
                    "html": html,
                    "selector": sel,
                    "expected_ids": [],
                    "expect_error": False,
                }
            )

    return cases


def extract_wpt(root: Path) -> List[Dict[str, Any]]:
    cases: List[Dict[str, Any]] = []
    sel_dir = root / "css" / "selectors"
    if not sel_dir.exists():
        return cases

    pat_test_all = re.compile(
        r"test_selector_all\(\s*(['\"])(.+?)\1\s*,\s*\[([^\]]*)\]\s*\)"
    )

    for html_file in sorted(sel_dir.glob("*.html")):
        if html_file.name.endswith("-ref.html"):
            continue
        text = html_file.read_text(encoding="utf-8", errors="replace")
        if "test_selector_all(" not in text:
            continue

        # Extract static HTML body/main before <script>
        script_pos = text.find("<script>")
        if script_pos == -1:
            continue
        html_part = text[:script_pos]
        # Strip testharness <script src=...> lines
        html_part = re.sub(r"<script\b[^>]*>.*?</script>", "", html_part, flags=re.DOTALL)

        # Determine if test_selector_all scopes inside #main
        scoped_main = "main.querySelectorAll" in text

        for i, m in enumerate(pat_test_all.finditer(text), 1):
            sel = m.group(2)
            if is_browser_only(sel):
                continue
            raw_ids = [tok.strip().strip("'\"") for tok in m.group(3).split(",") if tok.strip()]
            # Skip non-identifier expressions
            if any(not re.fullmatch(r"[A-Za-z0-9_-]+", eid) for eid in raw_ids):
                continue
            effective_sel = f"#main {sel}" if (scoped_main and not sel.startswith("#main")) else sel
            cases.append(
                {
                    "id": f"wpt/{html_file.stem}#{i}",
                    "suite": "wpt",
                    "mode": "html",
                    "html": html_part,
                    "selector": effective_sel,
                    "expected_ids": raw_ids,
                    "expect_error": False,
                }
            )

    return cases


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    ext_dir = repo_root / "tests" / "external"
    manifest_in = ext_dir / ".manifest.json"
    out_path = repo_root / "tests" / "conformance" / "data" / "css_conformance.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    suites_meta: Dict[str, Any] = {}
    if manifest_in.exists():
        m = json.loads(manifest_in.read_text(encoding="utf-8"))
        suites_meta = m.get("suites", {})

    origins: List[Dict[str, Any]] = []
    all_cases: List[Dict[str, Any]] = []
    if (ext_dir / "soupsieve").exists():
        ss = extract_soupsieve(ext_dir / "soupsieve")
        print(f"[soupsieve] extracted {len(ss)} cases")
        all_cases.extend(ss)
        origins.append({"suite": "soupsieve", **suites_meta.get("soupsieve", {})})
    if (ext_dir / "css-select").exists():
        cs = extract_css_select(ext_dir / "css-select")
        print(f"[css-select] extracted {len(cs)} cases")
        all_cases.extend(cs)
        origins.append({"suite": "css-select", **suites_meta.get("css-select", {})})
    if (ext_dir / "wpt").exists():
        wpt = extract_wpt(ext_dir / "wpt")
        print(f"[wpt] extracted {len(wpt)} cases")
        all_cases.extend(wpt)
        origins.append({"suite": "wpt", **suites_meta.get("wpt", {})})

    payload = {"origins": origins, "cases": all_cases}
    out_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")
    print(f"Wrote {len(all_cases)} total CSS conformance cases to {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
