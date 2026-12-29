# Basis Release Checklist

Use this checklist for a release candidate from a clean checkout. Keep the
candidate commit, platform, SDK version and test results with the release notes.

## Prepare the Candidate

- [ ] Review the [changelog](../CHANGELOG.md) against the previous tag.
      Move completed [Unreleased](../CHANGELOG.md#unreleased) entries
      under the new version and date.
- [ ] Set the new version in [plugin.json](../plugin.json) and every
      `docs/manual-*/manual.tex`. Preserve plugin and model slugs and check
      the [citation metadata](../CITATION.cff) and [licenses](../LICENSING.md).
- [ ] Review the [repository checks](../CONTRIBUTING.md#repository-checks).
      Check the intended source and history for private recordings, absolute
      sample paths, credentials and files lacking redistribution rights
      before making the repository public.

## Build and Verify

From the root, follow [development setup](../CONTRIBUTING.md#development-and-testing)
and [manual prerequisites](README.md). Run the plugin steps for each platform
you plan to distribute. Save artifacts before rebuilding the package.
On macOS, `COPYFILE_DISABLE=1` keeps AppleDouble metadata out of the archive.

```shell
git status --short --branch
git rev-parse HEAD
make -j2
make test
COPYFILE_DISABLE=1 make dist
make -C docs
```

- [ ] Check the unpacked `dist/ArhythmeticUnits-Basis/` against the manifest.
      Confirm the plugin binary, font, presets, `LICENSE`, `LICENSING.md` and
      license notices. Exclude manuals, screenshots and local recordings.
- [ ] Install the candidate in a separate Rack environment. Open a patch
      from the previous release, save a copy and reopen it. Check model
      names, guides, both themes, factory presets and polyphonic routing.
      Test **Initialize**, **Randomize** and preset recall with a disposable
      Weber take.
- [ ] Review each PDF in `docs/.build/` for the version, cover, panel crop,
      bookmarks and readable control descriptions. Confirm the Rack,
      repository and manual workflows passed for the intended changes.

## Publish and Verify

1.  After approval, tag the tested commit as `v<version>` and verify the tag
    resolves to that commit. Keep published tags intact.
2.  Attach the tested `.vcvplugin` packages and release notes to the draft.
    Check platform labels and versions. The manuals workflow handles PDFs
    only. Publish when authorized.
3.  Check the [manuals workflow](../.github/workflows/manuals.yml). From
    the root of the tagged checkout, use jq and an authenticated GitHub
    CLI to compare the expected PDF names with the uploaded assets.

    ```shell
    jq -r '.modules[].manualUrl | split("/")[-1]' plugin.json | sort -u
    gh release view "v$(jq -r .version plugin.json)" --json assets --jq '.assets[].name'
    ```

4.  For a stable release, verify the README download links, Rack manual
    links and a fresh package download. If a PDF upload failed, follow the
    [retry instructions](README.md#publish) for that exact tag.
    Handle repository visibility and VCV Library submission separately.
