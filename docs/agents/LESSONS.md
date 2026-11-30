# Lessons for agents

Short rules learned from past mistakes in this repo. Read the group for the area you are touching before you
start. Entries are added by the `/retro` skill (`.claude/skills/retro/SKILL.md`) and reviewed in PRs.

Format: `- YYYY-MM-DD. When <situation>, <do this>, because <reason>. (<PR or commit link>)`

Rules for this file:
- At most about 40 entries in total. Merge duplicates; delete entries that a check or `AGENTS.md` now covers.
- When an entry is promoted, replace it with one line: `- Promoted: <topic>, now enforced by <hook, check or AGENTS.md section>.`
- An entry that applies to every task belongs in `AGENTS.md`, not here.

## Engine (`src/<Slug>/engine.hpp`, tests)

## Rack plumbing (`src/<Slug>/<Slug>.cpp`, `plugin.json`, persistence)

## Panel art (`tools/<Slug>/`, `res/<Slug>/`)

## Build, CI and tools

## Process (specs, PRs, working with Marc)
