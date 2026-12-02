# Lessons for agents

Short rules learned from past mistakes in this repo. Read the group for the area you are touching before you
start. Entries are added by the `/retro` skill (`.claude/skills/retro/SKILL.md`) and reviewed in PRs.

Format: `- YYYY-MM-DD. When <situation>, <do this>, because <reason>. (<PR or commit link>)`

Rules for this file:
- At most about 40 entries in total. Merge duplicates; delete entries that a check or `AGENTS.md` now covers.
- When an entry is promoted, replace it with one line: `- Promoted: <topic>, now enforced by <hook, check or AGENTS.md section>.`
- An entry that applies to every task belongs in `AGENTS.md`, not here.

## Engine (`src/<Slug>/engine.hpp`, tests)

- 2026-11-30. When mapping a float (knob, CV) to an int, make the function total: NaN and ±Inf map to a finite value before any cast, because a float-to-int cast of NaN is undefined behaviour. Rack 2 zeroes non-finite cable voltages, but hardware ports and future callers may not. Test NaN, +Inf and -Inf. (C++ review M1)
- 2026-11-30. Rack's `compile.mk` builds plugins with `-std=c++11`, while `make test` used C++17, so a C++17 feature passed the tests and failed the plugin build. Fixed (VCV review 5, C++ review M3): the Makefile adds `-std=c++17` after `plugin.mk`, so plugin and tests now share C++17. Avoid C++17 library features that need a newer macOS libc++ (`std::optional::value`, `std::visit`, `std::filesystem`, aligned new); `make check-rack` and the CI mac-x64 build catch most of it.
- 2026-11-30. When logic in `<Slug>.cpp` `process()` decides behaviour the spec defines (mode detection, event order, delays), move it into the pure engine so `make test` covers it, because the Rack glue has no tests. Moire: `moire::Core` runs a whole sample; `Moire.cpp` only copies voltages in and out. (C++ review M4)

## Rack plumbing (`src/<Slug>/<Slug>.cpp`, `plugin.json`, persistence)

- 2026-11-30. When adding a multi-position switch, make value 0 the leftmost (or top) panel position and list `configSwitch` labels in panel order, because Rack's right-click menu lists by value and a click steps up through values. The order freezes at release. (VCV review 3, musician review P2-7)
- 2026-11-30. When a module has a user-settable value without its own knob, store it as a param (`configParam` with no widget), not as a member saved in JSON, because only params get undo, presets, randomize and MIDI mapping. (VCV review 4, musician review P2-5)
- 2026-11-30. When a module reads keyboard modifiers during a knob drag, use a different gesture instead, because Rack already uses Shift (4x speed) and Ctrl (1/10 speed) on every knob drag. (VCV review 1, C++ review M2)
- 2026-11-30. When writing `dataToJson` for a new module, include a `"dataVersion"` key from the first release, and fall back to the loaded param values when a key is missing, so later format changes can migrate. (VCV review 11)
- 2026-11-30. When `onReset` (Initialize) re-rolls random internal state, make `onRandomize` do the same, because users expect Randomize to give a new random pattern. (VCV review 13, musician review P2-11)
- 2026-11-30. When a module handles only channel 1, say "mono" in the port descriptions, and decide on polyphony before release, because poly cables silently lose channels 2 to 16 and adding polyphony later changes existing patches. (VCV review 6, musician review P2-10)
- 2026-11-30. When a module must order events that come from the same source (clock and gate), keep any alignment delay short and make it a setting, because each Rack cable adds exactly one sample and a fixed 2 ms delay is audible as flamming. Moire: context-menu Clock/gate alignment, Off / 1 ms (default, the VCV voltage-standards reset window) / 2 ms. Also accept a reset that arrives just after the clock (Moire: 2 ms late-reset window). (VCV review 7 and 8, D2, musician review P1-2)
- 2026-12-01. When a poly channel appears while the module runs, start its `dsp::SchmittTrigger`s low (`process(0.f, ...)`), not with `reset()`, because `reset()` leaves them uninitialized and a gate already high on the channel's first sample is then not seen as a rise. Poly sources often add a channel on the same sample as its first gate. (Moire polyphony, Rack review 1)
- 2026-11-30. When adding lights, name them with `configLight`, because otherwise hovering a light shows no tooltip. (VCV review 16)

## Panel art (`tools/<Slug>/`, `res/<Slug>/`)

- 2026-11-30. When panel art is derived from Rack's component library, list the files in `LICENSE-art.md`, because that art is CC BY-NC 4.0 and the package otherwise ships only an MIT licence. (VCV review 2)

## Build, CI and tools

## Process (specs, PRs, working with the maintainer)

- 2026-11-30. When naming a control, use the panel's word everywhere: tooltip, menu, SPEC, ACCEPTANCE, manual, because the reviews found four different names for the same switch. (Musician review P2-7)
- 2026-11-30. When a module ships, point its `manualUrl` at a user manual (`docs/<Slug>/README.md`), not at SPEC.md, because SPEC is written for implementers. (VCV review 9, musician review P1-4)
