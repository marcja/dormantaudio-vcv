---
name: spec-change
description: Change how a module behaves. Use for any change to what a module does, its controls, jacks, modes, timing or saved state, including bug fixes that change behaviour.
---

# Change module behaviour

The spec is the source of truth, so the order matters: spec, then tests, then code.

1. **Locate.** Find the SPEC section(s) in `docs/<Slug>/SPEC.md` that the change touches. If the spec does
   not cover the case, or two sections disagree, stop and ask the maintainer. State any assumption you make.
2. **Check compatibility.** Will patches saved before the change load and behave the same? If not (enum
   order, switch value meanings, `dataFromJson` keys, slugs), stop and ask the maintainer, with a migration plan.
3. **Spec.** Edit the section. Keep section numbers stable; add subsections instead of renumbering.
4. **Tests.** Add or change checks in `test/<Slug>/engine_test.cpp` for the new behaviour, including edge
   cases from §10. Run `make test-<Slug>` and see the new checks fail.
5. **Engine.** Change `src/<Slug>/engine.hpp` (C++17, pure, no allocation). Logic the spec defines belongs
   here, not in `<Slug>.cpp`, so tests cover it.
6. **Plumbing.** Change `src/<Slug>/<Slug>.cpp` only to wire the engine to Rack: params, ports, lights,
   tooltips, JSON.
7. **Docs.** Update `docs/<Slug>/ACCEPTANCE.md` if a manual check in Rack changes, the user manual if it
   exists, and `CHANGELOG.md` for user-visible changes. Use the panel's names for controls everywhere.
8. **Verify.** `make check` and `make check-rack`. Then run the `spec-reviewer` subagent, plus
   `cpp-reviewer` for engine changes and `rack-reviewer` for plumbing changes. Fix or answer each finding.
9. List what needs checking in Rack by the maintainer (from ACCEPTANCE.md) in the PR description, then run `/retro`.

Never edit `test/<Slug>/golden.txt` to make a test pass. If you believe the reference is wrong, ask.
