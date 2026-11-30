#!/usr/bin/env bash
# Applies the recommended GitHub settings to this repo. Needs the GitHub CLI (`gh auth login`) with admin rights on the repo.
#
#   tools/github/configure-repo.sh settings   # general, merge, Actions and security settings; safe to run any time
#   tools/github/configure-repo.sh rulesets   # main + v* tag rulesets; run after CI has passed once on a PR,
#                                             # so the required check names exist
#   tools/github/configure-repo.sh show       # print the current settings and rulesets
#
# Every step is idempotent: running it again sets the same values.
set -euo pipefail

REPO="${REPO:-marcja/dormantaudio-vcv}"
DESCRIPTION="${DESCRIPTION:-Modules for VCV Rack 2 by Dormant Audio}"
TOPICS=(vcv-rack vcv-rack-plugin eurorack modular-synth synthesizer)

# Check names produced by .github/workflows/ci.yml. If you rename a job there, update this list.
REQUIRED_CHECKS=(
  "manifest"
  "test (g++)"
  "test (clang++)"
  "build / lin-x64"
  "build / win-x64"
  "build / mac-arm64"
  "build / mac-x64"
)
GITHUB_ACTIONS_APP_ID=15368 # the GitHub Actions app; pins each required check to Actions

say() { printf '\n== %s\n' "$*"; }
api() { gh api -H "Accept: application/vnd.github+json" "$@"; }

settings() {
  say "General: description, features, merge buttons"
  api -X PATCH "repos/$REPO" --input - > /dev/null <<EOF
{
  "description": "$DESCRIPTION",
  "has_issues": true,
  "has_wiki": false,
  "has_projects": false,
  "has_discussions": true,
  "allow_squash_merge": true,
  "allow_merge_commit": false,
  "allow_rebase_merge": false,
  "squash_merge_commit_title": "PR_TITLE",
  "squash_merge_commit_message": "PR_BODY",
  "allow_update_branch": true,
  "allow_auto_merge": true,
  "delete_branch_on_merge": true,
  "security_and_analysis": {
    "secret_scanning": {"status": "enabled"},
    "secret_scanning_push_protection": {"status": "enabled"}
  }
}
EOF

  say "Topics: ${TOPICS[*]}"
  local names; names=$(printf '"%s",' "${TOPICS[@]}")
  api -X PUT "repos/$REPO/topics" --input - > /dev/null <<< "{\"names\": [${names%,}]}"

  say "Releases: immutable"
  api -X PUT "repos/$REPO/immutable-releases" > /dev/null

  say "Actions: all actions allowed, full-SHA pinning required"
  api -X PUT "repos/$REPO/actions/permissions" --input - > /dev/null <<< \
    '{"enabled": true, "allowed_actions": "all", "sha_pinning_required": true}'

  say "Actions: GITHUB_TOKEN read-only by default, can't approve PRs"
  api -X PUT "repos/$REPO/actions/permissions/workflow" --input - > /dev/null <<< \
    '{"default_workflow_permissions": "read", "can_approve_pull_request_reviews": false}'

  say "Actions: first-time contributors need approval before CI runs"
  api -X PUT "repos/$REPO/actions/permissions/fork-pr-contributor-approval" --input - > /dev/null <<< \
    '{"approval_policy": "first_time_contributors"}'

  say "Security: private vulnerability reporting, Dependabot alerts and security updates"
  api -X PUT "repos/$REPO/private-vulnerability-reporting" > /dev/null
  api -X PUT "repos/$REPO/vulnerability-alerts" > /dev/null
  api -X PUT "repos/$REPO/automated-security-fixes" > /dev/null

  say "Done. Next: open a PR, let CI pass once, then run: $0 rulesets"
}

# Creates the ruleset named $1 from JSON on stdin, or replaces it if one with that name exists.
upsert_ruleset() {
  local name=$1 body id
  body=$(cat)
  id=$(api "repos/$REPO/rulesets" --jq ".[] | select(.name == \"$name\") | .id")
  if [ -n "$id" ]; then
    api -X PUT "repos/$REPO/rulesets/$id" --input - > /dev/null <<< "$body"
    echo "updated ruleset '$name' ($id)"
  else
    api -X POST "repos/$REPO/rulesets" --input - > /dev/null <<< "$body"
    echo "created ruleset '$name'"
  fi
}

rulesets() {
  local checks="" c
  for c in "${REQUIRED_CHECKS[@]}"; do
    checks+="{\"context\": \"$c\", \"integration_id\": $GITHUB_ACTIONS_APP_ID},"
  done

  say "Ruleset 'main': PRs only, squash, linear history, required checks, no force push or deletion, no bypass"
  upsert_ruleset main <<EOF
{
  "name": "main",
  "target": "branch",
  "enforcement": "active",
  "bypass_actors": [],
  "conditions": {"ref_name": {"include": ["~DEFAULT_BRANCH"], "exclude": []}},
  "rules": [
    {"type": "deletion"},
    {"type": "non_fast_forward"},
    {"type": "required_linear_history"},
    {"type": "pull_request", "parameters": {
      "required_approving_review_count": 0,
      "dismiss_stale_reviews_on_push": true,
      "require_code_owner_review": false,
      "require_last_push_approval": false,
      "required_review_thread_resolution": true,
      "allowed_merge_methods": ["squash"]
    }},
    {"type": "required_status_checks", "parameters": {
      "strict_required_status_checks_policy": true,
      "do_not_enforce_on_create": false,
      "required_status_checks": [${checks%,}]
    }}
  ]
}
EOF

  say "Ruleset 'release tags': v* tags can't be moved or deleted, no bypass"
  upsert_ruleset "release tags" <<'EOF'
{
  "name": "release tags",
  "target": "tag",
  "enforcement": "active",
  "bypass_actors": [],
  "conditions": {"ref_name": {"include": ["refs/tags/v*"], "exclude": []}},
  "rules": [
    {"type": "deletion"},
    {"type": "update"},
    {"type": "non_fast_forward"}
  ]
}
EOF
}

show() {
  say "Repo"
  api "repos/$REPO" --jq '{description, topics, has_issues, has_wiki, has_projects, has_discussions,
    allow_squash_merge, allow_merge_commit, allow_rebase_merge, squash_merge_commit_title, squash_merge_commit_message,
    allow_update_branch, allow_auto_merge, delete_branch_on_merge, security_and_analysis}'
  say "Actions"
  api "repos/$REPO/actions/permissions"
  api "repos/$REPO/actions/permissions/workflow"
  say "Immutable releases"
  api "repos/$REPO/immutable-releases" || true
  say "Private vulnerability reporting"
  api "repos/$REPO/private-vulnerability-reporting"
  say "Rulesets"
  local id
  for id in $(api "repos/$REPO/rulesets" --jq '.[].id'); do
    api "repos/$REPO/rulesets/$id" --jq '{name, target, enforcement, bypass_actors, conditions, rules}'
  done
}

case "${1:-}" in
  settings) settings ;;
  rulesets) rulesets ;;
  show) show ;;
  *) sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
