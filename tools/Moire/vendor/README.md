# Vendored Rack component art

`tools/Moire/panel.py` (`make art`) builds Moire's jacks, knobs and switches from these files, so the art can be
rebuilt on any machine without a Rack install.

- Source: [VCVRack/Rack](https://github.com/VCVRack/Rack) `res/ComponentLibrary/`, tag `v2.6.6`
  (commit `061ccf63c1758599396ac1bb10d47345d9d34076`). The files are unchanged.
- Licence: VCV Rack Component Library graphics, copyright © VCV, licensed under
  [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). They may not be used commercially.
  See `LICENSE-art.md` at the repository root.

| File | Used for |
| --- | --- |
| `PJ301M-dark.svg` | `res/Moire/Jack_0.svg`, `Jack_1.svg` (outputs) |
| `PJ301M.svg` | `res/Moire/Jack_2.svg` to `Jack_7.svg` |
| `BefacoTinyKnobWhite_bg.svg` | `res/Moire/KnobBg*.svg` |
| `BefacoTinyPointBlack.svg` | `res/Moire/KnobPointer*.svg` |
| `BefacoSwitch_0.svg` to `BefacoSwitch_2.svg` | `res/Moire/ChromeSwitch*_*.svg` |

To update: copy the same files from a newer Rack tag, change the tag and commit above, run `make art`, and review the
diff in `res/Moire/`.
