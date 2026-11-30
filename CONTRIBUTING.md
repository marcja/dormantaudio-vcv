# Contributing

Bug reports and ideas are welcome as [issues](https://github.com/marcja/dormantaudio-vcv/issues/new/choose).
Questions go in [Discussions](https://github.com/marcja/dormantaudio-vcv/discussions).

## Changes

1. Build and test as described in the [README](README.md#building). `make test` needs no Rack SDK.
2. Open a pull request against `main`. CI runs the tests and builds the plugin for Linux, Windows and both Macs; all must pass.
3. PRs are squash-merged, so the PR title becomes the commit message.

Never change a plugin or module slug, or renumber a module's params, inputs or outputs: saved patches refer to them.

## Releases (maintainer)

1. In a PR, bump `version` in `plugin.json` and date the CHANGELOG heading: `## 2.0.1 (YYYY-MM-DD)`.
2. After merging, tag that commit on `main` and push the tag: `git tag -a v2.0.1 -m v2.0.1 && git push origin v2.0.1`.
3. The release workflow builds a draft GitHub Release. Test the packages, then publish it.
4. Post the tagged commit's full hash in the plugin's issue at [VCVRack/library](https://github.com/VCVRack/library/issues).
