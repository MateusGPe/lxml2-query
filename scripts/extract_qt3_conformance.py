#!/usr/bin/env python3
"""Extract filtered XP31+ test cases and referenced XML docs from w3c/qt3tests.

Reads tests/external/qt3tests/ and writes:
  - tests/conformance/data/qt3_conformance.json
  - tests/conformance/data/qt3_docs/<relative-doc-paths>
"""

from __future__ import annotations

import json
import shutil
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any, Dict, List, Optional, Set

NS = "http://www.w3.org/2010/09/qt-fots-catalog"
Q = f"{{{NS}}}"

SUPPORTED_FEATURES = {"higherOrderFunctions", "xpath-1.0-compatibility"}
UNSUPPORTED_FEATURES = {
    "schemaImport",
    "schemaValidation",
    "staticTyping",
    "moduleImport",
    "dtd-id-idref",
    "infoset-dtd",
    "serialization",
    "namespace-axis",
    "schema-location-hint",
    "olson-timezones",
    "non_unicode_codepoint_collation",
    "fn-load-xquery-module",
    "fn-transform-XSLT",
    "fn-transform-XSLT30",
    "arbitrary_precision_decimals",
    "arbitrary_precision_integers",
    "collection-stability",
    "directory-as-collection-uri",
}
UNSUPPORTED_DEP_TYPES = {
    "calendar",
    "language",
    "default-language",
    "unicode-version",
    "limits",
}
SUPPORTED_ASSERTS = {
    "all-of",
    "any-of",
    "not",
    "error",
    "assert-true",
    "assert-false",
    "assert-empty",
    "assert-count",
    "assert-string-value",
    "assert-eq",
    "assert-deep-eq",
    "assert-type",
    "assert",
}


def is_spec_supported(spec_value: str) -> bool:
    return any(
        tok in {"XP31", "XP31+", "XP30+", "XP20+"} for tok in spec_value.split()
    )


def is_dep_supported(dep: ET.Element) -> bool:
    dtype = dep.attrib.get("type", "")
    val = dep.attrib.get("value", "")
    want = dep.attrib.get("satisfied", "true") != "false"
    if dtype == "spec":
        return is_spec_supported(val)
    if dtype == "feature":
        if val in UNSUPPORTED_FEATURES:
            return not want
        if val in SUPPORTED_FEATURES:
            return want
        return not want
    if dtype == "xml-version":
        return ("1.0" in val) == want
    if dtype == "xsd-version":
        return ("1.0" in val) == want
    if dtype in UNSUPPORTED_DEP_TYPES:
        return False
    return True


def deps_ok(elem: ET.Element) -> bool:
    return all(is_dep_supported(d) for d in elem.findall(f"{Q}dependency"))


def parse_env(env_elem: ET.Element, base_dir: Path, qt3_root: Path) -> Dict[str, Any]:
    out: Dict[str, Any] = {
        "source_rel": None,
        "namespaces": [],
        "params": [],
        "unsupported": False,
    }
    for child in env_elem:
        tag = child.tag.replace(Q, "")
        if tag == "source":
            role = child.attrib.get("role", "")
            file_attr = child.attrib.get("file", "")
            validation = child.attrib.get("validation", "")
            if validation and validation != "skip":
                out["unsupported"] = True
            if role == "." and file_attr:
                src_abs = (base_dir / file_attr).resolve()
                try:
                    out["source_rel"] = src_abs.relative_to(qt3_root.resolve()).as_posix()
                except ValueError:
                    out["unsupported"] = True
            elif role and role != ".":
                out["unsupported"] = True
        elif tag == "namespace":
            out["namespaces"].append(
                [child.attrib.get("prefix", ""), child.attrib.get("uri", "")]
            )
        elif tag == "param":
            out["params"].append(
                [child.attrib.get("name", ""), child.attrib.get("select", "")]
            )
        elif tag in {
            "schema",
            "collection",
            "resource",
            "context-item",
            "static-base-uri",
            "collation",
        }:
            out["unsupported"] = True
    return out


def serialize_assertion(node: ET.Element) -> Optional[Dict[str, Any]]:
    tag = node.tag.replace(Q, "")
    if tag not in SUPPORTED_ASSERTS:
        return None
    obj: Dict[str, Any] = {"type": tag}
    if tag in {"all-of", "any-of", "not"}:
        children = []
        for c in node:
            sub = serialize_assertion(c)
            if sub is None:
                return None
            children.append(sub)
        obj["children"] = children
        return obj
    if tag == "error":
        obj["code"] = node.attrib.get("code", "*")
        return obj
    if tag == "assert-string-value":
        obj["normalize"] = node.attrib.get("normalize-space", "false") == "true"
        obj["value"] = "".join(node.itertext())
        return obj
    obj["value"] = "".join(node.itertext())
    return obj


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    qt3_root = repo_root / "tests" / "external" / "qt3tests"
    manifest_in = repo_root / "tests" / "external" / ".manifest.json"
    out_dir = repo_root / "tests" / "conformance" / "data"
    docs_dir = out_dir / "qt3_docs"
    out_json = out_dir / "qt3_conformance.json"

    if not (qt3_root / "catalog.xml").exists():
        print(f"Error: {qt3_root / 'catalog.xml'} not found", file=sys.stderr)
        return 1

    commit_sha = "unknown"
    if manifest_in.exists():
        m = json.loads(manifest_in.read_text(encoding="utf-8"))
        commit_sha = m.get("suites", {}).get("qt3tests", {}).get("commit", "unknown")

    catalog = ET.parse(qt3_root / "catalog.xml").getroot()
    global_envs: Dict[str, Dict[str, Any]] = {}
    for env_el in catalog.findall(f"{Q}environment"):
        name = env_el.attrib.get("name", "")
        if name:
            global_envs[name] = parse_env(env_el, qt3_root, qt3_root)

    cases: List[Dict[str, Any]] = []
    used_sources: Set[str] = set()

    for ts_el in catalog.findall(f"{Q}test-set"):
        set_name = ts_el.attrib.get("name", "")
        set_file = ts_el.attrib.get("file", "")
        set_path = qt3_root / set_file
        if not set_name or not set_path.exists():
            continue

        set_root = ET.parse(set_path).getroot()
        if not deps_ok(set_root):
            continue

        local_envs = dict(global_envs)
        set_dir = set_path.parent
        for env_el in set_root.findall(f"{Q}environment"):
            name = env_el.attrib.get("name", "")
            if name:
                local_envs[name] = parse_env(env_el, set_dir, qt3_root)

        for tc_el in set_root.findall(f"{Q}test-case"):
            tc_name = tc_el.attrib.get("name", "")
            if not tc_name or not deps_ok(tc_el):
                continue

            test_el = tc_el.find(f"{Q}test")
            res_el = tc_el.find(f"{Q}result")
            if test_el is None or res_el is None or len(res_el) == 0:
                continue

            env_el = tc_el.find(f"{Q}environment")
            env_data: Dict[str, Any] = {
                "source_rel": None,
                "namespaces": [],
                "params": [],
                "unsupported": False,
            }
            if env_el is not None:
                ref = env_el.attrib.get("ref", "")
                if ref:
                    if ref not in local_envs:
                        continue
                    env_data = local_envs[ref]
                else:
                    env_data = parse_env(env_el, set_dir, qt3_root)

            if env_data["unsupported"]:
                continue

            assertion = serialize_assertion(res_el[0])
            if assertion is None:
                continue

            src_rel = env_data["source_rel"]
            if src_rel:
                if not (qt3_root / src_rel).exists():
                    continue
                used_sources.add(src_rel)

            cases.append(
                {
                    "id": f"{set_name}/{tc_name}",
                    "expr": "".join(test_el.itertext()),
                    "source": src_rel,
                    "namespaces": env_data["namespaces"],
                    "params": env_data["params"],
                    "assert": assertion,
                }
            )

    if docs_dir.exists():
        shutil.rmtree(docs_dir)
    docs_dir.mkdir(parents=True, exist_ok=True)
    for rel in sorted(used_sources):
        dst = docs_dir / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(qt3_root / rel, dst)

    out_dir.mkdir(parents=True, exist_ok=True)
    payload = {
        "origin": {
            "suite": "w3c/qt3tests",
            "url": "https://github.com/w3c/qt3tests",
            "commit": commit_sha,
            "license": "W3C Test Suite License",
            "filter": "XP31+ (excluding XQuery-only, schema, and unsupported optional features)",
        },
        "cases": cases,
    }
    out_json.write_text(json.dumps(payload, separators=(",", ":")), encoding="utf-8")
    print(f"Extracted {len(cases)} QT3 XP31+ cases and {len(used_sources)} XML doc(s) to {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
