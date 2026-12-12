#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

MODE="default"
BASE_REF=""
MIN_COVERAGE=90

usage() {
	cat <<'EOF'
Usage: scripts/verify.sh [OPTIONS]

Options:
  --quick        Run format/tidy on changed files + strict-libxml2 build & tests
  --all          Run format/tidy on all include/ and source/ files (advisory tidy)
  --sanitizers   Also run ASan/UBSan presets for libxml2 and lexbor
  --coverage     Also run coverage preset and enforce >=90% line coverage via gcovr
  --base <ref>   Diff against <ref> for changed-file format & clang-tidy checks
  -h, --help     Show this help message
EOF
}

RUN_SANITIZERS=0
RUN_COVERAGE=0
CHECK_ALL=0

while [[ $# -gt 0 ]]; do
	case "$1" in
		--quick)
			MODE="quick"
			shift
			;;
		--all)
			CHECK_ALL=1
			shift
			;;
		--sanitizers)
			RUN_SANITIZERS=1
			shift
			;;
		--coverage)
			RUN_COVERAGE=1
			shift
			;;
		--base)
			BASE_REF="${2:-}"
			shift 2
			;;
		-h|--help)
			usage
			exit 0
			;;
		*)
			echo "Unknown option: $1" >&2
			usage >&2
			exit 2
			;;
	esac
done

collect_changed_cpp_files() {
	if [[ "$CHECK_ALL" -eq 1 ]]; then
		find include source -type f \( -name '*.h' -o -name '*.hpp' -o -name '*.cpp' \) | sort
		return
	fi

	if [[ -n "$BASE_REF" ]] && git rev-parse --verify "$BASE_REF" >/dev/null 2>&1; then
		git diff --name-only --diff-filter=ACMRTUXB "$BASE_REF"...HEAD -- 'include/' 'source/' 'tests/' | grep -E '\.(h|hpp|cpp)$' || true
	else
		{
			git diff --name-only --diff-filter=ACMRTUXB HEAD -- 'include/' 'source/' 'tests/' 2>/dev/null || true
			git ls-files --others --exclude-standard -- 'include/' 'source/' 'tests/' 2>/dev/null || true
		} | sort -u | grep -E '\.(h|hpp|cpp)$' || true
	fi
}

echo "==> [1/4] Checking clang-format"
CHANGED_FILES="$(collect_changed_cpp_files)"
if [[ "$CHECK_ALL" -eq 1 ]] && command -v clang-format >/dev/null 2>&1; then
	if [[ -n "$CHANGED_FILES" ]]; then
		echo "$CHANGED_FILES" | xargs -r clang-format --dry-run --Werror
		echo "    clang-format passed on $(echo "$CHANGED_FILES" | wc -l) file(s)."
	fi
elif command -v git-clang-format >/dev/null 2>&1; then
	DIFF_BASE="${BASE_REF:-HEAD}"
	if git rev-parse --verify "$DIFF_BASE" >/dev/null 2>&1; then
		FORMAT_DIFF="$(git-clang-format --diff "$DIFF_BASE" -- 'include/' 'source/' 'tests/' || true)"
		if [[ -n "$FORMAT_DIFF" ]] && [[ "$FORMAT_DIFF" != "no modified files to format" ]] && [[ "$FORMAT_DIFF" != "clang-format did not modify any files" ]]; then
			echo "$FORMAT_DIFF"
			echo "ERROR: Formatting violations found in changed lines. Run: git-clang-format $DIFF_BASE" >&2
			exit 1
		fi
		echo "    git-clang-format passed on changed lines."
	fi
elif command -v clang-format >/dev/null 2>&1; then
	if [[ -n "$CHANGED_FILES" ]]; then
		echo "$CHANGED_FILES" | xargs -r clang-format --dry-run --Werror
		echo "    clang-format passed on $(echo "$CHANGED_FILES" | wc -l) file(s)."
	else
		echo "    No changed C/C++ files to format-check."
	fi
else
	echo "    WARNING: clang-format not found; skipping format check." >&2
fi

echo "==> [2/4] Strict build & tests (libxml2)"
cmake --preset strict-libxml2
cmake --build --preset strict-libxml2 --parallel
ctest --preset strict-libxml2

if [[ "$MODE" != "quick" ]]; then
	echo "==> [2b/4] Strict build & tests (lexbor)"
	cmake --preset strict-lexbor
	cmake --build --preset strict-lexbor --parallel
	ctest --preset strict-lexbor

	echo "==> [2b-browser/4] Strict build & tests (browser)"
	cmake --preset strict-browser
	cmake --build --preset strict-browser --parallel
	ctest --preset strict-browser

	if command -v clang++ >/dev/null 2>&1; then
		echo "==> [2c/4] Strict Clang -Weverything build & tests (libxml2, lexbor & browser)"
		cmake --preset strict-clang-libxml2
		cmake --build --preset strict-clang-libxml2 --parallel
		ctest --preset strict-clang-libxml2

		cmake --preset strict-clang-lexbor
		cmake --build --preset strict-clang-lexbor --parallel
		ctest --preset strict-clang-lexbor

		cmake --preset strict-clang-browser
		cmake --build --preset strict-clang-browser --parallel
		ctest --preset strict-clang-browser
	else
		echo "    WARNING: clang++ not found; skipping Clang -Weverything strict builds." >&2
	fi
fi

echo "==> [3/4] Running clang-tidy"
if command -v clang-tidy >/dev/null 2>&1; then
	TIDY_FILES="$(echo "$CHANGED_FILES" | grep -E '^(include|source)/.*\.cpp$' || true)"
	if [[ -n "$TIDY_FILES" ]]; then
		TIDY_BUILD_DIR="build-strict-libxml2"
		if [[ -d "build-strict-clang-libxml2" ]]; then
			TIDY_BUILD_DIR="build-strict-clang-libxml2"
		fi
		TIDY_BROWSER_DIR="build-strict-browser"
		if [[ -d "build-strict-clang-browser" ]]; then
			TIDY_BROWSER_DIR="build-strict-clang-browser"
		fi
		TIDY_CORE_FILES="$(echo "$TIDY_FILES" | grep -v '^source/backend/DomBrowser\.cpp$' || true)"
		TIDY_BROWSER_FILES="$(echo "$TIDY_FILES" | grep '^source/backend/DomBrowser\.cpp$' || true)"
		if [[ -n "$TIDY_CORE_FILES" ]]; then
			echo "$TIDY_CORE_FILES" | xargs -r clang-tidy -p "$TIDY_BUILD_DIR" --extra-arg=-Wno-unknown-warning-option
		fi
		if [[ -n "$TIDY_BROWSER_FILES" ]]; then
			echo "$TIDY_BROWSER_FILES" | xargs -r clang-tidy -p "$TIDY_BROWSER_DIR" --extra-arg=-Wno-unknown-warning-option
		fi
		echo "    clang-tidy passed on $(echo "$TIDY_FILES" | wc -l) translation unit(s)."
	else
		echo "    No changed source/*.cpp files to analyze."
	fi
else
	echo "    WARNING: clang-tidy not found; skipping static analysis." >&2
fi

if [[ "$RUN_SANITIZERS" -eq 1 ]]; then
	echo "==> [4a/4] Sanitizers (libxml2, lexbor & browser)"
	cmake --preset sanitizers-libxml2
	cmake --build --preset sanitizers-libxml2 --parallel
	ctest --preset sanitizers-libxml2

	cmake --preset sanitizers-lexbor
	cmake --build --preset sanitizers-lexbor --parallel
	ctest --preset sanitizers-lexbor

	cmake --preset sanitizers-browser
	cmake --build --preset sanitizers-browser --parallel
	ctest --preset sanitizers-browser
fi

if [[ "$RUN_COVERAGE" -eq 1 ]]; then
	echo "==> [4b/4] Coverage gate (>= ${MIN_COVERAGE}% line coverage)"
	cmake --preset coverage
	cmake --build --preset coverage --parallel
	ctest --preset coverage
	if command -v gcovr >/dev/null 2>&1; then
		gcovr --root "$ROOT_DIR" \
			--object-directory "$ROOT_DIR/build-coverage" \
			--filter "$ROOT_DIR/include/" \
			--filter "$ROOT_DIR/source/" \
			--gcov-ignore-parse-errors=negative_hits.warn_once_per_file \
			--fail-under-line "$MIN_COVERAGE" \
			--txt
	else
		echo "    ERROR: gcovr not found; cannot enforce coverage threshold." >&2
		exit 1
	fi
fi

echo "==> Verification complete!"
