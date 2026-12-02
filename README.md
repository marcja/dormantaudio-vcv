# Dormant Audio for VCV Rack

Modules for [VCV Rack 2](https://vcvrack.com) by Dormant Audio.

| Module | HP | What it does | Docs |
|---|---|---|---|
| **Moire** | 4 | Gate masker / rhythmic switch: splits one gate stream into two complementary streams | [Manual](docs/Moire/MANUAL.md) · [Spec](docs/Moire/SPEC.md) |

## Building

Needs the [Rack SDK](https://vcvrack.com/manual/Building#Building-Rack-plugins) 2.x.

```sh
make RACK_DIR=/path/to/Rack-SDK          # build plugin.dylib / .so / .dll
make RACK_DIR=/path/to/Rack-SDK install  # copy into Rack's plugins folder
make RACK_DIR=/path/to/Rack-SDK dist     # build the .vcvplugin package
make test                                # engine tests for every module (no SDK needed)
make format                              # apply .clang-format (clang-format 18); make check fails without it
make art                                 # regenerate panel art (needs uv)
```

`RACK_DIR` defaults to `~/Rack-SDK`.

## Layout

The plugin holds many modules. Shared files live at the top level; each module keeps its own files in a folder named after its slug:

```
plugin.json          plugin manifest, one entry per module
Makefile             build, plus per-module test-<Slug> / art-<Slug> targets
src/plugin.{hpp,cpp} registers every module
src/<Slug>/          module source
res/<Slug>/          module panel and component art
docs/<Slug>/         module spec and notes
test/<Slug>/         module tests and test patches
tools/<Slug>/        module art generators
tools/fonts/         shared fonts (SIL OFL)
```

### Adding a module

1. Add source in `src/<Slug>/<Slug>.cpp` and define `Model* model<Slug> = createModel<...>("<Slug>");`.
   Keep everything else in an anonymous namespace, so names don't clash between modules.
2. Declare `extern Model* model<Slug>;` in `src/plugin.hpp` and call `p->addModel(model<Slug>);` in `src/plugin.cpp`.
3. Add the module to `"modules"` in `plugin.json`.
4. Load art with `asset::plugin(pluginInstance, "res/<Slug>/...")`.
5. Add `test-<Slug>` (and `art-<Slug>`) targets to the `Makefile` and list them under `test:` (and `art:`).
6. Add a row to the table above and a line to `CHANGELOG.md`.

Module slugs must never change once released, because saved patches refer to them.

## License

Code: MIT (see [LICENSE](LICENSE)). Fonts in `tools/fonts/`: SIL Open Font License. The Moire jack, knob and toggle art is adapted from VCV Rack's component library (CC BY-NC 4.0); [LICENSE-art.md](LICENSE-art.md) lists those files.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Report security issues privately, as described in [SECURITY.md](SECURITY.md).
