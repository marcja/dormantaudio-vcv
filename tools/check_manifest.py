#!/usr/bin/env python3
"""Checks that plugin.json, the module sources, the Makefile and the README agree. Run: make check-manifest

Prints nothing but a summary line when everything agrees, one FAIL line per problem otherwise (exit 1).
Rules:
  - plugin.json parses; version is 2.x.y; slugs use only letters, digits, '-' and '_'; module slugs are unique.
  - Every module in plugin.json has `Model* model<X> = createModel<...>("<Slug>")` in src/, and vice versa.
  - Every such model is declared `extern` in src/plugin.hpp and added with `p->addModel(...)` in src/plugin.cpp.
  - The Makefile has a `test-<Slug>` target listed under `test:`; README.md has a `**<Slug>**` table row.
  - No module slug present at the latest `v*` tag has been removed (skipped when there is no tag).
"""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SLUG_RE = re.compile(r"^[A-Za-z0-9_-]+$")
CREATE_RE = re.compile(r"Model\s*\*\s*(\w+)\s*=\s*createModel\s*<[^;]*?>\s*\(\s*\"([^\"]+)\"\s*\)", re.S)

failures = []


def fail(msg):
    failures.append(msg)


def read(rel):
    p = ROOT / rel
    return p.read_text(encoding="utf-8") if p.exists() else ""


def last_tag_slugs():
    try:
        tag = subprocess.run(["git", "describe", "--tags", "--abbrev=0", "--match", "v*"], cwd=ROOT,
                             capture_output=True, text=True, check=True).stdout.strip()
        old = subprocess.run(["git", "show", f"{tag}:plugin.json"], cwd=ROOT,
                             capture_output=True, text=True, check=True).stdout
        return tag, {m.get("slug") for m in json.loads(old).get("modules", [])}
    except (subprocess.CalledProcessError, FileNotFoundError, json.JSONDecodeError):
        return None, set()


def main():
    try:
        manifest = json.loads(read("plugin.json"))
    except json.JSONDecodeError as e:
        print(f"FAIL plugin.json does not parse: {e}")
        return 1

    if not SLUG_RE.match(str(manifest.get("slug", ""))):
        fail(f"plugin.json: plugin slug {manifest.get('slug')!r} is missing or has invalid characters")
    if not re.match(r"^2\.\d+\.\d+$", str(manifest.get("version", ""))):
        fail(f"plugin.json: version {manifest.get('version')!r} is not 2.x.y (Rack 2 requires major version 2)")

    slugs = []
    for i, m in enumerate(manifest.get("modules", [])):
        s = m.get("slug")
        if not s or not SLUG_RE.match(s):
            fail(f"plugin.json: modules[{i}] slug {s!r} is missing or has invalid characters")
            continue
        if s in slugs:
            fail(f"plugin.json: module slug {s!r} appears twice")
        slugs.append(s)
        for key in ("name", "description", "tags"):
            if not m.get(key):
                fail(f"plugin.json: module {s} has no {key!r}")

    created = {}  # slug -> model variable
    for src in sorted((ROOT / "src").rglob("*.cpp")):
        for var, slug in CREATE_RE.findall(src.read_text(encoding="utf-8")):
            created[slug] = var
    hpp, cpp = read("src/plugin.hpp"), read("src/plugin.cpp")
    makefile, readme = read("Makefile"), read("README.md")
    test_line = next((l for l in makefile.splitlines() if l.startswith("test:")), "")

    for s in slugs:
        if s not in created:
            fail(f"{s}: in plugin.json but no createModel<...>(\"{s}\") in src/")
            continue
        var = created[s]
        if not re.search(rf"extern\s+Model\s*\*\s*{var}\s*;", hpp):
            fail(f"{s}: src/plugin.hpp has no `extern Model* {var};`")
        if not re.search(rf"addModel\s*\(\s*{var}\s*\)", cpp):
            fail(f"{s}: src/plugin.cpp has no `p->addModel({var});`")
        if not re.search(rf"^test-{re.escape(s)}:", makefile, re.M):
            fail(f"{s}: Makefile has no `test-{s}:` target")
        elif f"test-{s}" not in test_line.split():
            fail(f"{s}: Makefile `test:` does not list test-{s}")
        if f"**{s}**" not in readme:
            fail(f"{s}: README.md module table has no **{s}** row")
    for s in created:
        if s not in slugs:
            fail(f"{s}: createModel in src/ but missing from plugin.json \"modules\"")

    tag, old = last_tag_slugs()
    for s in sorted(old - set(slugs)):
        fail(f"{s}: module slug was released in {tag} and has been removed; released slugs must never change")

    for f in failures:
        print("FAIL", f)
    print(f"check-manifest: {len(slugs)} modules, {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
