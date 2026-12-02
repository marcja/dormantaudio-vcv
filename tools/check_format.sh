#!/usr/bin/env bash
# Fails if any C++ file differs from what clang-format 18 makes of it (.clang-format). Run: make check-format.
# Fix with: make format. Other clang-format major versions format some code differently, so they are not used:
# without clang-format 18 the check is skipped with a warning, except where FORMAT_STRICT=1 (CI).
set -euo pipefail
cd "$(dirname "$0")/.."

CF=${CLANG_FORMAT:-}
if [ -z "$CF" ]; then
	for c in clang-format-18 clang-format; do
		if command -v "$c" >/dev/null && "$c" --version | grep -q 'version 18\.'; then CF=$c; break; fi
	done
fi
if [ -z "$CF" ] || ! "$CF" --version | grep -q 'version 18\.'; then
	msg="check-format: clang-format 18 not found (set CLANG_FORMAT=/path/to/clang-format-18)"
	if [ "${FORMAT_STRICT:-0}" = 1 ]; then echo "$msg" >&2; exit 1; fi
	echo "$msg; skipped" >&2
	exit 0
fi

bad=()
for f in "$@"; do
	"$CF" --dry-run --Werror "$f" >/dev/null 2>&1 || bad+=("$f")
done
if [ ${#bad[@]} -gt 0 ]; then
	echo "FAIL check-format: ${#bad[@]} of $# files differ from .clang-format. Run make format, then check the diff:" >&2
	printf '  %s\n' "${bad[@]}" >&2
	exit 1
fi
echo "check-format: $# files match .clang-format ($("$CF" --version | grep -o 'version [0-9.]*'))"
