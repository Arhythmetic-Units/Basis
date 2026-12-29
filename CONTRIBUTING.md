# Contributing to Basis

A minimal patch, a corrected control description or a regression test can
all help. See [support](SUPPORT.md) for reporting a problem without building
the plugin. Discuss changes to existing patch behavior before implementing
them. Coding agents should start with [AGENTS.md](AGENTS.md).

## Development and Testing

Use a C++11 toolchain, GNU Make, jq and a Rack 2 SDK for your platform or a
built Rack source tree. Packaging also uses zstd. The
[Linux workflow](.github/workflows/test.yml) records the tested SDK version,
checksum and Ubuntu packages. The bundled decoder headers need no separate
download.

Run the following from the repository root. If this checkout is under
`Rack/plugins/Basis` and Rack is built, omit the export. Otherwise replace
the example with the absolute path containing `plugin.mk` and the Rack library.

```shell
export RACK_DIR=/absolute/path/to/Rack-SDK
make -j2
make test
make dist
```

The default build creates the C++11 plugin library. Tests require C++14
and use [Catch2 v3.16.1](dep/Catch2/README.md), bundled in this checkout.
They link the production objects with Rack and run `build/test/basis`
without a GUI. Pass Catch2 options or a module tag through `TEST_ARGS`.

```shell
make test TEST_ARGS='--list-tests'
make test TEST_ARGS='[weber]'
```

The package and its unpacked contents appear under `dist/`. Copy any artifacts
you need before running `make dist` again. It replaces that directory. Use
`make install` only to install into your local Rack environment. Restart
Rack after installation.

For documentation work without Rack, run `make -C docs check` with Make
and jq. See [manuals](docs/README.md) for TeX prerequisites and capture
conventions. Check the README at narrow widths and inspect rendered PDFs
after changing figures or page layout.

## Architecture

| Area | Start here |
| --- | --- |
| Plugin identity and registration | [Manifest](plugin.json), [declarations](src/plugin.hpp), [registration](src/plugin.cpp) and [build lists](Makefile) |
| Audio and CV | The module's `src/<Name>.cpp` owns Rack parameters, ports, events and widgets. Follow its includes into [DSP](src/dsp/) |
| Dynamics and mixing | [Pascal](src/dsp/pascal.hpp), [compressor](src/dsp/compressor.hpp) and [mix bus](src/dsp/mix_bus.hpp) |
| Weber | [Transport](src/dsp/tape_transport.hpp), [tape](src/dsp/tape.hpp), [varispeed](src/dsp/varispeed.hpp) and [background loader](src/sample.cpp) |
| Panels | [Shared drawing code](src/rack_extensions/) and [passive guides](src/Manual.cpp) |
| Saved settings | Module JSON methods, numeric Rack ID enums and [factory presets](presets/) |
| Regression suite | [Test entry point](test/main.cpp), module checks in [test](test/) and the [host fixture](test/rack_context.hpp) |

Trace a control from its configured range and default through modulation,
processing, display and serialization. Keep units explicit. A Rack parameter
index can occur in a saved patch even when its label changes. Append new IDs
before the count sentinel and exercise older state with missing fields.
Check both Initialize and Randomize separately from preset loading.

For a new module, register the instrument and its `Manual` model, update
the manifest and the Makefile's model inventory, package its presets and
add a manual directory and README entry. Make discovers `test/*.cpp` automatically.
Use `TEST_CASE` with a lowercase module tag or `TEST_CASE_METHOD` with
`TestRackContext` when a test needs a Rack engine. Use `CATCH_INFO` and
`CATCH_CAPTURE` for diagnostics to avoid Rack logging macro conflicts.

## Regression Checks

Use deterministic inputs and state the sample rate, stimulus, expected
output and tolerance. Check reset, bypass, silence, CV extremes, mono and
polyphonic routing where relevant. Compare with an earlier patch or preset
for compatibility changes. Keep file fixtures temporary and use audio you
can share. Avoid assertions that pass on non-finite output.

For UI work, open the module browser and a live patch in both panel themes.
Verify port alignment, tooltips, context menus and guide text. Listen for
clicks during state changes. Record which checks you ran and any missing
host or device coverage. Headless tests cannot establish sound quality.

## Repository Checks

Follow the [C++](docs/style-guides/cpp.md) and
[Markdown](docs/style-guides/markdown.md) guides. To validate citation data
and repository links, use Python 3.12 in an isolated environment from the root.

```shell
python3 -m venv build/citation-env
build/citation-env/bin/python -m pip install cffconvert==2.0.0 PyYAML==6.0.3
build/citation-env/bin/cffconvert --validate
build/citation-env/bin/python .github/scripts/check_repository.py
```

## Pull Requests

Describe the musical use case, compatibility impact and verification steps.
Include before and after evidence for panel or sound changes. Update
[Unreleased](CHANGELOG.md#unreleased) for user-visible behavior. Review
`git diff --check` and the staged diff. Exclude build products, private paths
and unrelated edits. Check the [licensing terms](LICENSING.md) before
contributing code, recordings, illustrations or third-party material.

Maintainers can use the [release checklist](docs/release.md) to verify
the tagged sources, package and manuals.
