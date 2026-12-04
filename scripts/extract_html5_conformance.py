#!/usr/bin/env python3
"""Extract curated HTML5 edge-case DOM/CSS/XPath conformance fixtures from WPT.

Reads tests/external/wpt/html/syntax/parsing/resources/*.dat and writes:
  tests/conformance/data/html5_conformance.json

Rather than duplicating upstream lexbor parser tree-dump tests, this script
curates representative HTML5 tree-construction edge cases (adoption agency,
foster parenting, implied tbody/colgroup, <template> inertness, foreign
SVG/MathML namespaces, entities, comments, HTML5 semantic elements) and derives
CSS selector and XPath 3.1 structural assertions that test lxml2-query's DOM
adapter, lexbor+lxml2 materializer, CSS engine, and XPath 3.1 engine.
"""

from __future__ import annotations

import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple


CURATED_FILES: List[Tuple[str, str, int]] = [
    ("adoption01.dat", "adoption-agency", 10),
    ("tables01.dat", "tables-foster", 10),
    ("template.dat", "template-inert", 10),
    ("svg.dat", "foreign-svg", 10),
    ("math.dat", "foreign-mathml", 10),
    ("comments01.dat", "comments", 8),
    ("entities01.dat", "entities", 8),
    ("ruby.dat", "html5-elements", 6),
    ("main-element.dat", "html5-elements", 4),
]


@dataclass
class TreeNode:
    kind: str  # "element", "text", "comment", "doctype", "template_content"
    name: str = ""
    ns: str = "html"  # "html", "svg", "math"
    text: str = ""
    attrs: Dict[str, str] = field(default_factory=dict)
    children: List["TreeNode"] = field(default_factory=list)


def parse_dat_file(path: Path) -> List[Dict[str, Any]]:
    """Parse a html5lib/WPT .dat file into raw test blocks."""
    content = path.read_text(encoding="utf-8", errors="replace")
    lines = content.splitlines()
    blocks: List[Dict[str, Any]] = []
    cur: Optional[Dict[str, List[str]]] = None
    section: Optional[str] = None

    for line in lines:
        if line == "#data":
            if cur is not None:
                blocks.append(cur)
            cur = {"data": [], "errors": [], "document": [], "flags": []}
            section = "data"
            continue
        if cur is None:
            continue
        if line in ("#errors", "#new-errors"):
            section = "errors"
        elif line == "#document":
            section = "document"
        elif line.startswith("#document-fragment"):
            cur["flags"].append("fragment")
            section = "flags"
        elif line in ("#script-on", "#script-off"):
            cur["flags"].append(line[1:])
            section = "flags"
        elif line.startswith("#") and section != "data":
            section = "other"
        else:
            if section in cur:
                cur[section].append(line)

    if cur is not None:
        blocks.append(cur)
    return blocks


def parse_document_tree(doc_lines: List[str]) -> Optional[TreeNode]:
    """Parse indented `#document` lines into a TreeNode hierarchy."""
    root = TreeNode(kind="document", name="#document")
    stack: List[Tuple[int, TreeNode]] = [(-1, root)]

    for raw in doc_lines:
        if not raw.startswith("| "):
            continue
        body = raw[2:]
        indent = len(body) - len(body.lstrip(" "))
        item = body.lstrip(" ")

        while len(stack) > 1 and stack[-1][0] >= indent:
            stack.pop()
        parent = stack[-1][1]

        if item == "content":
            node = TreeNode(kind="template_content", name="content")
            parent.children.append(node)
            stack.append((indent, node))
        elif item.startswith("<!DOCTYPE"):
            parent.children.append(TreeNode(kind="doctype", name=item))
        elif item.startswith("<!--") and item.endswith("-->"):
            parent.children.append(TreeNode(kind="comment", text=item[4:-3]))
        elif item.startswith('"') and item.endswith('"'):
            parent.children.append(TreeNode(kind="text", text=item[1:-1]))
        elif item.startswith("<") and item.endswith(">"):
            tag_inner = item[1:-1]
            ns = "html"
            tag = tag_inner
            if tag_inner.startswith("svg "):
                ns = "svg"
                tag = tag_inner[4:]
            elif tag_inner.startswith("math "):
                ns = "math"
                tag = tag_inner[5:]
            node = TreeNode(kind="element", name=tag, ns=ns)
            parent.children.append(node)
            stack.append((indent, node))
        elif "=" in item and parent.kind == "element":
            # Attribute line: `name="val"` or `svg attr="val"`
            k, v = item.split("=", 1)
            k = k.strip()
            if " " in k:
                k = k.split(" ", 1)[1]
            if len(v) >= 2 and v.startswith('"') and v.endswith('"'):
                v = v[1:-1]
            parent.attrs[k] = v
        else:
            # Multi-line text or unparseable construct; bail out cleanly
            return None

    return root


def collect_queryable_elements(node: TreeNode, path: str = "") -> List[Tuple[str, TreeNode]]:
    """Collect (css_path, element) excluding inert <template> content."""
    out: List[Tuple[str, TreeNode]] = []
    if node.kind == "template_content":
        return out
    if node.kind == "element":
        tag_lc = node.name.lower()
        cur_path = f"{path} > {tag_lc}" if path else tag_lc
        out.append((cur_path, node))
        for ch in node.children:
            out.extend(collect_queryable_elements(ch, cur_path))
    else:
        for ch in node.children:
            out.extend(collect_queryable_elements(ch, path))
    return out


def collect_text(node: TreeNode) -> str:
    """Collect visible document text (excluding inert <template> content)."""
    if node.kind == "template_content":
        return ""
    if node.kind == "text":
        return node.text
    return "".join(collect_text(ch) for ch in node.children)


def build_checks(tree: TreeNode) -> Tuple[List[Dict[str, Any]], List[Dict[str, Any]]]:
    """Build CSS and XPath 3.1 structural checks for a parsed HTML5 document."""
    elements = collect_queryable_elements(tree)
    if not elements:
        return [], []

    path_counts: Dict[str, int] = {}
    for p, _ in elements:
        path_counts[p] = path_counts.get(p, 0) + 1

    css_checks: List[Dict[str, Any]] = []
    # Always check total element count via CSS '*'
    css_checks.append({"selector": "*", "count": len(elements)})

    # Pick up to 4 informative structural paths (deepest / distinct tags)
    seen_selectors = {"*"}
    for p, elem in sorted(elements, key=lambda item: (-item[0].count(">"), item[0])):
        if p in seen_selectors:
            continue
        # Only emit simple lowercase tag paths valid in CSS
        if not re.fullmatch(r"[a-z0-9-]+( > [a-z0-9-]+)*", p):
            continue
        seen_selectors.add(p)
        css_checks.append({"selector": p, "count": path_counts[p]})
        if len(css_checks) >= 5:
            break

    xpath_checks: List[Dict[str, Any]] = [
        {"expr": "count(//*)", "expected_count": len(elements)},
    ]

    # Check foreign namespaces if present in queryable tree
    has_svg = any(e.ns == "svg" for _, e in elements)
    has_math = any(e.ns == "math" for _, e in elements)
    if has_svg:
        xpath_checks.append(
            {
                "expr": "namespace-uri((//*[local-name()='svg'])[1])",
                "expected_string": "http://www.w3.org/2000/svg",
            }
        )
    if has_math:
        xpath_checks.append(
            {
                "expr": "namespace-uri((//*[local-name()='math'])[1])",
                "expected_string": "http://www.w3.org/1998/Math/MathML",
            }
        )

    # Check normalized text content when clean ASCII/UTF-8 single-line
    doc_text = " ".join(collect_text(tree).split())
    if doc_text and "\x00" not in doc_text and len(doc_text) <= 120:
        xpath_checks.append(
            {
                "expr": "normalize-space(/)",
                "expected_string": doc_text,
            }
        )

    return css_checks, xpath_checks


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    res_dir = (
        repo_root
        / "tests"
        / "external"
        / "wpt"
        / "html"
        / "syntax"
        / "parsing"
        / "resources"
    )
    if not res_dir.exists():
        print(
            f"Missing WPT parsing resources at {res_dir}. "
            "Run scripts/fetch_conformance_tests.py --suite wpt --update first.",
            file=sys.stderr,
        )
        return 1

    out_path = repo_root / "tests" / "conformance" / "data" / "html5_conformance.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    manifest_in = repo_root / "tests" / "external" / ".manifest.json"
    wpt_meta: Dict[str, Any] = {}
    if manifest_in.exists():
        m = json.loads(manifest_in.read_text(encoding="utf-8"))
        wpt_meta = m.get("suites", {}).get("wpt", {})

    cases: List[Dict[str, Any]] = []
    for filename, category, limit in CURATED_FILES:
        dat_path = res_dir / filename
        if not dat_path.exists():
            continue
        blocks = parse_dat_file(dat_path)
        added = 0
        for idx, blk in enumerate(blocks, 1):
            if added >= limit:
                break
            flags = blk["flags"]
            if "fragment" in flags or "script-on" in flags:
                continue
            html = "\n".join(blk["data"])
            if not html.strip() or "\x00" in html:
                continue
            tree = parse_document_tree(blk["document"])
            if tree is None:
                continue
            css_checks, xpath_checks = build_checks(tree)
            if not css_checks:
                continue

            cases.append(
                {
                    "id": f"wpt-html5/{dat_path.stem}#{idx}",
                    "category": category,
                    "html": html,
                    "css_checks": css_checks,
                    "xpath_checks": xpath_checks,
                }
            )
            added += 1

    payload = {
        "origin": {
            "suite": "wpt/html/syntax/parsing",
            **wpt_meta,
            "filter": "Curated non-script, non-fragment HTML5 edge cases converted to lxml2-query CSS/XPath parity checks",
        },
        "cases": cases,
    }
    out_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")
    print(f"Wrote {len(cases)} HTML5 conformance cases to {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
