#!/usr/bin/env bash
# Stop hook: before the agent finishes, run `make check` if source, tests, tools or build files changed.
# Changed = uncommitted changes, or commits on this branch that are not on origin/main.
# On failure, exit 2 sends the failures back to the agent so it keeps working. After 3 blocked stops in one
# session it lets the agent stop, so a check it cannot fix (for example a missing tool) cannot loop forever.
set -u
cd "$(dirname "$0")/../.." || exit 0

input=$(cat)
session=$(printf '%s' "$input" | python3 -c 'import json,sys
try: print(json.load(sys.stdin).get("session_id","default"))
except Exception: print("default")' 2>/dev/null)

paths=(src test tools Makefile plugin.json)
changed=$(git status --porcelain -- "${paths[@]}" 2>/dev/null)
if [ -z "$changed" ]; then
	base=$(git merge-base HEAD origin/main 2>/dev/null)
	if [ -n "$base" ] && ! git diff --quiet "$base" HEAD -- "${paths[@]}" 2>/dev/null; then changed=1; fi
fi
[ -z "$changed" ] && exit 0

state=.claude/state
mkdir -p "$state"
counter="$state/stop-$session"

if out=$(make check 2>&1); then
	rm -f "$counter"
	exit 0
fi

n=$(( $(cat "$counter" 2>/dev/null || echo 0) + 1 ))
echo "$n" > "$counter"
if [ "$n" -gt 3 ]; then
	echo "make check still fails after 3 attempts; stopping anyway. Report the failure to the maintainer as unverified." >&2
	rm -f "$counter"
	exit 0
fi
{
	echo "make check failed (attempt $n of 3). Fix this before you finish, or explain why you can't:"
	printf '%s\n' "$out" | grep -E 'FAIL|error:|Error [0-9]|failures' | head -40
} >&2
exit 2
