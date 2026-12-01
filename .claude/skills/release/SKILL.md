---
name: release
description: Prepare a plugin release for the VCV Library. Use when asked to release, bump the version, or submit to the Library.
---

# Prepare a release

The agent prepares the release PR. The maintainer tags, publishes and submits; those steps cannot be undone, so never
do them yourself. The maintainer steps are in `CONTRIBUTING.md` ("Releases").

1. **Choose the version** with the maintainer: `2.MINOR.PATCH`. Rack 2 requires major 2. New modules or features
   bump MINOR, fixes bump PATCH.
2. **Check what freezes.** For every module released for the first time, confirm with the maintainer: slug, enum
   order, switch value order, `dataToJson` keys and `dataVersion`, mono or poly. These cannot change after
   release (see `docs/agents/LESSONS.md`, "Rack plumbing").
3. **Release PR**: set `version` in `plugin.json`; change the CHANGELOG heading to `## X.Y.Z (YYYY-MM-DD)`
   with today's date, and make sure every user-visible change since the last tag is listed
   (`git log <last tag>..HEAD --oneline`). Check each module's `manualUrl` points at a user manual.
4. Run `make check` and `make check-rack`. CI must build all platforms green.
5. Hand over to the maintainer with the exact commands from `CONTRIBUTING.md`: after merge, tag the merge commit on
   `main` (`git tag -a vX.Y.Z -m vX.Y.Z && git push origin vX.Y.Z`), test the draft GitHub Release packages,
   publish, then post the tagged commit's full hash in the plugin's issue at VCVRack/library.
6. Run `/retro`.
