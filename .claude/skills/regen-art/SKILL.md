---
name: regen-art
description: Change or regenerate a module's panel or component art. Use when panel layout, text, colours, jacks or knobs change.
---

# Regenerate panel art

Panel SVGs in `res/<Slug>/` and `src/<Slug>/layout.hpp` are build outputs. The source is
`tools/<Slug>/panel.py`. The guard hook blocks hand edits to the outputs.

1. Change `tools/<Slug>/panel.py`. Keep positions in mm; `layout.hpp` is generated from the same numbers, so
   the code follows automatically.
2. Run `make art-<Slug>`. Moire's generator needs `uv` and a VCV Rack install for the component art (it reads
   `RACK_SYSTEM`, default `/Applications/VCV Rack 2 Free.app/Contents/Resources`).
   - **In a cloud session** there is no Rack install. Make the generator change, say in the PR that
     `make art-<Slug>` must be run on the maintainer's machine, and do not commit stale outputs as if they were current.
3. Check the outputs: `git diff --stat res/ src/*/layout.hpp`. Do not read whole SVGs; `grep` for what you
   changed. Rack can't draw SVG `<text>`, so all text must be outlined paths.
4. If the panel's control names changed, update tooltips, SPEC §8, ACCEPTANCE and the manual to match.
5. If you added art derived from Rack's component library, list it in `LICENSE-art.md` (CC BY-NC 4.0).
6. Run `make check` and `make check-rack`. Ask the maintainer to look at the panel in Rack before merge.
