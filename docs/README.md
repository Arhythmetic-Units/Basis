# Basis manuals

Download the PDFs from the
[latest release](https://github.com/Arhythmetic-Units/Basis/releases/latest).
Each manual covers one instrument and its panel guide. For a development
version, build the manuals from the same checkout as the plugin.

## Build and review

Run these commands from the repository root. The source check needs Make
and jq. To build PDFs, install TeX Live with pdfLaTeX and latexmk. You can
run all four commands without Rack.

| Task | Command | Result |
| --- | --- | --- |
| Check the sources | `make -C docs check` | Checks versions, names, screenshots and README links |
| Build one manual | `make -C docs/manual-pascal` | Writes `docs/manual-pascal/.build/manual.pdf` |
| Build all manuals | `make -C docs` | Collects release PDFs in `docs/.build/` |
| Clean up | `make -C docs clean` | Removes generated files |

## Update a manual

1. Edit `manual.tex` in the module’s directory, such as
   [manual-pascal](manual-pascal/). Check controls, defaults and routing
   against the [module source](../src/).
2. Keep captures in the manual’s `img/` directory. Use the module slug
   with its original capitalization, as in `Pascal.png` and
   `PascalManual.png`. Place the light theme on the left and the dark
   theme on the right in both images.
3. After changing a module capture, install ImageMagick 7 if needed and
   run `make -C docs panels` from the repository root. Commit the capture
   and the updated [panel images](panels/). Check the [README](../README.md)
   in both GitHub themes. Keep `hidden` and `style="display:none"` on the
   light images so HTML previews show only the dark panels. GitHub strips
   these attributes and uses the `#gh-light-mode-only` and
   `#gh-dark-mode-only` fragments to select the panel.
4. Rebuild the manual. Check the cover, contents links, panel figures and
   page breaks. The [shared LaTeX style](latex/) crops the right half of
   each capture for dark panels and guides and the left half for the light
   theme on the last page.

See the [C++](style-guides/cpp.md) and [Markdown](style-guides/markdown.md)
guides and the [licensing terms](../LICENSING.md).

## Publish

Before tagging, match each manual version to [plugin.json](../plugin.json).
Use the version as the tag, optionally prefixed with `v`. When you publish
a GitHub release, the [manuals workflow](../.github/workflows/manuals.yml)
builds the tagged sources and attaches one PDF per instrument. Filenames
match the case-sensitive module slugs, such as `Pascal.pdf`. The README and
Rack link to these files under `releases/latest/download/`.

To run the workflow manually, choose the tag according to your goal.

- Leave the tag blank to review the build artifact without uploading PDFs.
- Enter an existing release tag to replace PDFs with matching names on
  that release.
