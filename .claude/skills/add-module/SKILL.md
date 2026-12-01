---
name: add-module
description: Add a new module to the Dormant Audio plugin. Use when asked to create, add or scaffold a module.
---

# Add a module

1. **Agree the basics with the maintainer first**: slug (CamelCase; it can never change after release), display name,
   HP, one-line description, Rack tags. Ask if any is missing. Do not invent a slug.
2. **Scaffold**:
   `python3 tools/new_module.py <Slug> --hp <N> --description "<text>" --tags <Tag1,Tag2> [--name "<Name>"]`
   It writes `src/<Slug>/`, `test/<Slug>/`, `docs/<Slug>/{SPEC,README}.md`, `tools/<Slug>/panel.py`, a blank
   `res/<Slug>/<Slug>.svg`, and wires the module into `plugin.hpp`, `plugin.cpp`, `plugin.json`, the
   Makefile, README and CHANGELOG. The module passes IN to OUT as a placeholder.
3. Run `make check` and `make check-rack`. Both must pass before you change anything else.
4. **Spec first**: fill in `docs/<Slug>/SPEC.md` with the maintainer. Keep the section numbers. Get their OK on the spec
   before writing behaviour.
5. Follow the `spec-change` skill for the behaviour: tests, then `engine.hpp`, then `<Slug>.cpp`.
6. Read the "Rack plumbing" group of `docs/agents/LESSONS.md` before writing `<Slug>.cpp`. The scaffold
   already follows some of it (mono labels, `dataVersion`, bypass).
7. Panel art: replace the placeholder in `tools/<Slug>/panel.py` (see `regen-art`). If you use Rack component
   art, list it in `LICENSE-art.md`.
8. Write the user manual in `docs/<Slug>/README.md` (what each jack and control does, example patches).
9. Before the PR: run the `rack-reviewer`, `cpp-reviewer` and `spec-reviewer` subagents on the diff, then
   `/retro`.
