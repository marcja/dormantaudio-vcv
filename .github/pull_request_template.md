## What and why

<!-- What changes, and the reason. Link an issue if there is one. -->

## How it was tested

<!-- make test / make check, and what you checked in Rack (which patch, which platform). -->

## Checklist

- [ ] `CHANGELOG.md` has a line for user-visible changes
- [ ] No plugin or module slug changed, and no param, input or output ids were renumbered (saved patches depend on them)
- [ ] `make art` was re-run and the SVGs committed, if panel art changed
- [ ] For a release: `version` in `plugin.json` bumped and the CHANGELOG heading dated

## Agent work (skip for human-only PRs)

- [ ] `make check` passes (and `make check-rack` for C++ changes in `src/`, where available); last lines pasted under "How it was tested"
- [ ] Spec changed before tests and code, for behaviour changes (`AGENTS.md`, "Changing behavior")
- [ ] Anything not verified (plugin build, behaviour in Rack) is listed
- [ ] `docs/agents/LESSONS.md` entries added or promoted by `/retro` are listed here, or "none"
