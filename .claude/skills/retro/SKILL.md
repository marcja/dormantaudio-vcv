---
name: retro
description: End-of-task retrospective for this repo. Use when a task or PR is finishing, when the maintainer corrects you, or when asked to "retro" or "prune lessons". Proposes entries for docs/agents/LESSONS.md and promotes recurring ones into AGENTS.md or checks.
---

# Retro

Goal: the next agent does not repeat this session's mistakes. Keep it short; most sessions add zero or one entry.

## 1. Find candidate lessons

Look back over this session for:
- a `make check`, CI or hook failure you had to fix;
- a correction or redirection from the maintainer;
- an assumption that turned out wrong;
- something that took several attempts or a lot of reading to find out.

Skip anything that is already in `AGENTS.md` or `docs/agents/LESSONS.md`, is specific to this one change, or is
obvious from the code.

## 2. Write at most three entries

Each entry goes under the matching area heading in `docs/agents/LESSONS.md`, in this form:

`- YYYY-MM-DD. When <situation>, <do this>, because <reason>. (<PR or commit link>)`

The situation must be recognizable before the mistake happens ("When adding a param to a module", not "When
the test failed"). Use today's date. Add the entries in the same PR as the work, so the maintainer reviews them with it.

## 3. Promote what keeps coming back

If a new lesson repeats an existing one, or one entry has clearly applied to many tasks, promote it instead of
adding it:
- applies to every task, and can't be checked mechanically: move it into the right section of `AGENTS.md`;
- can be checked mechanically: add the rule to `tools/check_manifest.py`, a test, or `.claude/hooks/guard.py`,
  and replace the entry with `- Promoted: <topic>, now enforced by <where>.`

Say in the PR description which entries you added or promoted, and why.

## 4. Prune (when asked, or when the file passes about 40 entries)

Merge duplicates, drop entries a check now covers, and drop entries about code that no longer exists. Keep the
area headings. List what you removed in the PR description.
