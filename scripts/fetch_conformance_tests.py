#!/usr/bin/env python3
"""Download external CSS selector and XPath 3.1 conformance test suites.

Suites are cloned into a gitignored directory (default: tests/external/) using
shallow clones (and sparse-checkout for web-platform-tests/wpt).
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional


SUITES: Dict[str, Dict[str, object]] = {
    "qt3tests": {
        "url": "https://github.com/w3c/qt3tests.git",
        "sparse_paths": None,
        "license": "W3C Test Suite License",
        "description": "W3C XQuery/XPath/XSLT 3.x Conformance Test Suite",
    },
    "soupsieve": {
        "url": "https://github.com/facelessuser/soupsieve.git",
        "sparse_paths": None,
        "license": "MIT",
        "description": "Soup Sieve CSS1-4 selector test suite",
    },
    "css-select": {
        "url": "https://github.com/fb55/css-select.git",
        "sparse_paths": None,
        "license": "BSD-2-Clause",
        "description": "css-select (Sizzle, Qwery, NWMatcher) CSS selector tests",
    },
    "wpt": {
        "url": "https://github.com/web-platform-tests/wpt.git",
        "sparse_paths": ["css/selectors", "html/syntax/parsing"],
        "license": "W3C 3-Clause BSD / W3C Test Suite License",
        "description": "Web Platform Tests (css/selectors/ and html/syntax/parsing/ sparse checkout)",
    },
}


def run_git(args: List[str], cwd: Optional[Path] = None) -> str:
    """Run a git command and return stripped stdout."""
    proc = subprocess.run(
        ["git", *args],
        cwd=str(cwd) if cwd else None,
        check=True,
        text=True,
        capture_output=True,
    )
    return proc.stdout.strip()


def fetch_suite(name: str, dest_root: Path, update: bool) -> Dict[str, str]:
    """Clone or update a single external test suite and return manifest metadata."""
    spec = SUITES[name]
    url = str(spec["url"])
    sparse_paths = spec["sparse_paths"]
    target = dest_root / name

    if target.exists():
        if not update:
            print(f"[{name}] Already present at {target} (use --update to refresh)")
            sha = run_git(["rev-parse", "HEAD"], cwd=target)
            return {
                "url": url,
                "commit": sha,
                "license": str(spec["license"]),
            }
        print(f"[{name}] Updating {target}...")
        if (target / ".git").exists():
            run_git(["fetch", "--depth", "1", "origin"], cwd=target)
            run_git(["reset", "--hard", "FETCH_HEAD"], cwd=target)
            sha = run_git(["rev-parse", "HEAD"], cwd=target)
            return {
                "url": url,
                "commit": sha,
                "license": str(spec["license"]),
            }
        shutil.rmtree(target)

    print(f"[{name}] Cloning {url} -> {target}...")
    if sparse_paths:
        run_git(
            [
                "clone",
                "--depth",
                "1",
                "--filter=blob:none",
                "--sparse",
                url,
                str(target),
            ]
        )
        run_git(["sparse-checkout", "set", *list(sparse_paths)], cwd=target)
    else:
        run_git(["clone", "--depth", "1", url, str(target)])

    sha = run_git(["rev-parse", "HEAD"], cwd=target)
    print(f"[{name}] Checked out {sha[:12]}")
    return {
        "url": url,
        "commit": sha,
        "license": str(spec["license"]),
    }


def main(argv: Optional[List[str]] = None) -> int:
    repo_root = Path(__file__).resolve().parent.parent
    default_dest = repo_root / "tests" / "external"

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--suite",
        action="append",
        choices=[*SUITES.keys(), "all"],
        help="Suite(s) to fetch (default: all).",
    )
    parser.add_argument(
        "--dest",
        type=Path,
        default=default_dest,
        help=f"Destination directory (default: {default_dest}).",
    )
    parser.add_argument(
        "--update",
        action="store_true",
        help="Update already-downloaded suites to latest shallow HEAD.",
    )
    args = parser.parse_args(argv)

    selected = args.suite or ["all"]
    if "all" in selected:
        suite_names = list(SUITES.keys())
    else:
        # Preserve order and deduplicate
        suite_names = list(dict.fromkeys(selected))

    dest_root: Path = args.dest.resolve()
    dest_root.mkdir(parents=True, exist_ok=True)

    manifest_path = dest_root / ".manifest.json"
    manifest: Dict[str, object] = {}
    if manifest_path.exists():
        try:
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            manifest = {}

    suites_meta = manifest.get("suites")
    if not isinstance(suites_meta, dict):
        suites_meta = {}

    for name in suite_names:
        suites_meta[name] = fetch_suite(name, dest_root, update=args.update)

    manifest["updated_utc"] = dt.datetime.now(dt.timezone.utc).isoformat()
    manifest["suites"] = suites_meta
    manifest_path.write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    print(f"Manifest written to {manifest_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
