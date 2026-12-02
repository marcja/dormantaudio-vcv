#!/usr/bin/env python3
"""Scaffolds a new module: does README "Adding a module" steps 1-6 so `make check` passes at once.

Run: python3 tools/new_module.py <Slug> --hp 4 --description "What it does" --tags Utility,Logic [--name "Name"]

Creates src/<Slug>/{<Slug>.cpp,engine.hpp}, test/<Slug>/engine_test.cpp, docs/<Slug>/{SPEC.md,README.md},
tools/<Slug>/panel.py and res/<Slug>/<Slug>.svg (a blank panel), and wires the module into src/plugin.{hpp,cpp},
plugin.json, the Makefile, README.md and CHANGELOG.md. The module passes its input to its output; replace that
with the real behaviour, spec first. Refuses to run if anything for <Slug> already exists.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

ENGINE = """\
// {slug} engine: pure and Rack-independent (docs/{slug}/SPEC.md).
// C++17 (the Makefile overrides Rack's -std=c++11), no allocation, no Rack includes, safe to call from the audio thread.
#pragma once

namespace {ns} {{

// SPEC §3. Placeholder: passes the input through. Keep every mapping total (NaN and Inf in, finite out).
inline float process(float in) {{ return in; }}

}} // namespace {ns}
"""

MODULE = """\
// {slug}: Rack plumbing around the pure engine in engine.hpp (docs/{slug}/SPEC.md).
#include "plugin.hpp"
#include "engine.hpp"

// Everything but model{slug} stays local to this file, so other modules can reuse names.
namespace {{

constexpr float PANEL_W = {hp} * 5.08f; // mm, {hp}HP

struct {slug} : Module {{
	// Never reorder or remove entries: saved patches store them by index. Add new ones just before *_LEN.
	enum ParamId {{ PARAMS_LEN }};
	enum InputId {{ IN_INPUT, INPUTS_LEN }};
	enum OutputId {{ OUT_OUTPUT, OUTPUTS_LEN }};
	enum LightId {{ LIGHTS_LEN }};

	{slug}() {{
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(IN_INPUT, "In (mono)");
		configOutput(OUT_OUTPUT, "Out (mono)");
		configBypass(IN_INPUT, OUT_OUTPUT);
	}}

	void process(const ProcessArgs& args) override {{
		outputs[OUT_OUTPUT].setVoltage({ns}::process(inputs[IN_INPUT].getVoltage()));
	}}

	// State that params don't hold goes here (SPEC §9). Keep "dataVersion" so later formats can migrate.
	json_t* dataToJson() override {{
		json_t* root = json_object();
		json_object_set_new(root, "dataVersion", json_integer(1));
		return root;
	}}
}};

struct {slug}Widget : ModuleWidget {{
	{slug}Widget({slug}* module) {{
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/{slug}/{slug}.svg")));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(PANEL_W / 2, 30.f)), module, {slug}::IN_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(PANEL_W / 2, 110.f)), module, {slug}::OUT_OUTPUT));
	}}
}};

}} // namespace

Model* model{slug} = createModel<{slug}, {slug}Widget>("{slug}");
"""

TEST = """\
// {slug} engine tests: no framework, no Rack. Run with `make test-{slug}`.
#include "engine.hpp"
#include <cmath>
#include <cstdio>
#include <limits>

using namespace {ns};

static int failures = 0, checks = 0;
#define CHECK(cond) \\
	do {{ \\
		checks++; \\
		if (!(cond)) {{ \\
			failures++; \\
			std::printf("FAIL %s:%d  %s\\n", __FILE__, __LINE__, #cond); \\
		}} \\
	}} while (0)

static void testPassThrough() {{
	CHECK(process(0.f) == 0.f);
	CHECK(process(5.f) == 5.f);
	CHECK(process(-3.5f) == -3.5f);
}}

int main() {{
	testPassThrough();
	std::printf("%d checks, %d failures\\n", checks, failures);
	return failures ? 1 : 0;
}}
"""

SPEC = """\
# {name}: behavior spec

**Dormant Audio · {hp}HP · {description}**

This spec is the source of truth. Change it before the tests and the code (AGENTS.md, "Changing behavior").
Keep section numbers stable; code comments cite them.

## 1. Purpose

TODO: what the module does and does not do, in a few sentences.

## 2. Inputs and outputs

| Jack | Kind | Behavior |
|---|---|---|
| IN | in | TODO |
| OUT | out | TODO |

All jacks are mono (channel 1 of a poly cable) unless stated.

## 3. Behavior

TODO

## 8. Panel ({hp}HP, {width:.2f} × 128.5 mm)

TODO: controls from top to bottom. Use the panel's words everywhere (tooltips, menus, manual).

## 9. State and persistence

TODO: what is saved with the patch beyond params.

## 10. Edge cases

TODO

## 11. Acceptance tests

TODO: the manual checks in Rack, or a link to ACCEPTANCE.md.
"""

MANUAL = """\
# {name}

{description}. {hp}HP.

TODO: a short user manual: what each jack and control does, and two or three example patches.
The behaviour spec for developers is [SPEC.md](SPEC.md).
"""

PANEL = '''\
"""Writes the {slug} panel into res/{slug}/ (docs/{slug}/SPEC.md §8). Run: make art-{slug}

Placeholder: a blank {hp}HP panel. Rack can't draw SVG <text>, so outline any text (see tools/Moire/panel.py).
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]  # repo root (this file is tools/{slug}/panel.py)
W, H = {width:.2f}, 128.5

svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{{W}}mm" height="{{H}}mm" viewBox="0 0 {{W}} {{H}}">
<rect width="{{W}}" height="{{H}}" fill="#e8e6e1"/>
</svg>
"""
out = ROOT / "res" / "{slug}" / "{slug}.svg"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(svg)
print("wrote", out.relative_to(ROOT))
'''

MAKE = """
# ---- {slug} ----
test-{slug}: build/{slug}/engine_test build/{slug}/engine_test_release
	./build/{slug}/engine_test
	./build/{slug}/engine_test_release

build/{slug}/engine_test: test/{slug}/engine_test.cpp src/{slug}/engine.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(TEST_FLAGS) -Isrc/{slug} $< -o $@

build/{slug}/engine_test_release: test/{slug}/engine_test.cpp src/{slug}/engine.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(RELEASE_TEST_FLAGS) -Isrc/{slug} $< -o $@

art-{slug}:
	python3 tools/{slug}/panel.py

.PHONY: test-{slug} art-{slug}
"""


def die(msg):
    print("new_module:", msg, file=sys.stderr)
    sys.exit(1)


def edit(rel, fn):
    p = ROOT / rel
    old = p.read_text(encoding="utf-8")
    new = fn(old)
    if new == old:
        die(f"could not update {rel}; its layout changed. Wire the module in by hand (README 'Adding a module').")
    p.write_text(new, encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("slug", help="CamelCase identifier, also the module slug. Never changes after release.")
    ap.add_argument("--name", help="display name (default: the slug)")
    ap.add_argument("--hp", type=int, required=True, help="panel width in HP")
    ap.add_argument("--description", required=True)
    ap.add_argument("--tags", required=True, help="comma-separated Rack tags, e.g. Utility,Logic")
    a = ap.parse_args()

    slug = a.slug
    if not re.match(r"^[A-Z][A-Za-z0-9]*$", slug):
        die("slug must be CamelCase letters and digits, starting with a capital (it is also a C++ name)")
    if not 1 <= a.hp <= 60:
        die("--hp must be between 1 and 60")
    manifest = json.loads((ROOT / "plugin.json").read_text())
    if any(m["slug"] == slug for m in manifest["modules"]):
        die(f"{slug} is already in plugin.json")
    dirs = [ROOT / d / slug for d in ("src", "res", "docs", "test", "tools")]
    if any(d.exists() for d in dirs):
        die(f"a folder for {slug} already exists")

    v = dict(slug=slug, ns=slug.lower(), name=a.name or slug, hp=a.hp, width=a.hp * 5.08,
             description=a.description.rstrip("."))
    files = {
        f"src/{slug}/engine.hpp": ENGINE, f"src/{slug}/{slug}.cpp": MODULE,
        f"test/{slug}/engine_test.cpp": TEST, f"docs/{slug}/SPEC.md": SPEC, f"docs/{slug}/README.md": MANUAL,
        f"tools/{slug}/panel.py": PANEL,
    }
    for rel, tmpl in files.items():
        p = ROOT / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(tmpl.format(**v), encoding="utf-8")

    edit("src/plugin.hpp", lambda s: s.rstrip("\n") + f"\nextern Model* model{slug};\n")
    edit("src/plugin.cpp", lambda s: re.sub(r"((?:\n\tp->addModel\(\w+\);)+)", rf"\1\n\tp->addModel(model{slug});", s, count=1))
    manifest["modules"].append({
        "slug": slug, "name": v["name"], "description": v["description"],
        "manualUrl": f"https://github.com/marcja/dormantaudio-vcv/blob/main/docs/{slug}/README.md",
        "tags": [t.strip() for t in a.tags.split(",") if t.strip()],
    })
    text = json.dumps(manifest, indent=2, ensure_ascii=False)
    text = re.sub(r"\[\s*((?:\"[^\"]*\",?\s*)+)\]", lambda m: "[" + ", ".join(re.findall(r'"[^"]*"', m.group(1))) + "]", text)
    (ROOT / "plugin.json").write_text(text + "\n", encoding="utf-8")
    edit("Makefile", lambda s: re.sub(r"^(test:.*)$", rf"\1 test-{slug}", re.sub(r"^(art:.*)$", rf"\1 art-{slug}", s, count=1, flags=re.M), count=1, flags=re.M).rstrip("\n") + "\n" + MAKE.format(**v))
    row = f"| **{slug}** | {a.hp} | {v['description']} | [Manual](docs/{slug}/README.md) · [Spec](docs/{slug}/SPEC.md) |"
    edit("README.md", lambda s: re.sub(r"((?:^\| \*\*.*\n)+)", lambda m: m.group(1) + row + "\n", s, count=1, flags=re.M))
    edit("CHANGELOG.md", lambda s: re.sub(r"^(## .*\n\n(?:- .*\n)*)", rf"\1- New module: **{slug}**, {v['description'][0].lower() + v['description'][1:]}.\n", s, count=1, flags=re.M))

    subprocess.run([sys.executable, str(ROOT / "tools" / slug / "panel.py")], check=True, cwd=ROOT)
    print(f"Scaffolded {slug}. Next: write docs/{slug}/SPEC.md, then tests, then the engine (AGENTS.md). Run make check.")


if __name__ == "__main__":
    main()
