# Basis Agent Instructions

Basis is a C++11 plugin for VCV Rack 2. Each playable module has a passive
panel guide, a LaTeX manual and factory presets. Keep existing patches
playable, including patches saved before a control or mode was introduced.

## Start Here

1.  Inspect `git status --short --branch`, both staged and unstaged diffs,
    and the relevant [README](README.md) section. Preserve concurrent edits,
    including other changes in a file you need. Stage only requested hunks.
2.  Use the [source map](CONTRIBUTING.md#architecture) to trace the signal or
    UI path. Read the closest test and the affected manual before changing
    behavior. Follow the [C++](docs/style-guides/cpp.md) and
    [Markdown](docs/style-guides/markdown.md) guides for the files you touch.
3.  The Rack SDK or built Rack tree is the host
    dependency. Other plugin repositories are optional references. Keep
    credentials, local recordings and generated output out of Git.

## Pull Request Workflow

Direct pushes to `main` are blocked, including for administrators.

1.  Fetch `origin/main` and create a focused branch from it for each new
    change. Work in this checkout unless it contains unrelated work. In that
    case, use a separate Git worktree. Keep follow-ups on the same PR branch.
2.  After validation, review the staged diff, commit the requested changes,
    push the branch to `origin` and open or update a GitHub pull request
    targeting `main`.
3.  Verify that CI started. The branch must be up to date with `main` and
    pass the `test` and `metadata` checks before merging. Merge only when
    explicitly requested.

## Preserve Rack Behavior

-   Keep `ArhythmeticUnits-Basis`, model slugs, numeric Rack IDs, serialized
    keys, ranges and defaults compatible. Check old patches and factory
    presets when changing loading, reset or randomization. Explain any
    intentional migration and test both absent and previously saved fields.
-   Keep engine work bounded. Avoid adding allocation, waits, file access,
    logging or drawing in `process()`. Trace lifetime and ownership across
    engine, UI and Weber's loader thread. Never trade away synchronization
    for a faster benchmark.
-   Check voltage units, channel count, disconnected inputs and sample-rate
    changes. Preserve the user's recording or loaded sample when editing
    Weber's transport or preset paths. Use disposable fixtures in tests.
-   Keep the test host in `test/`. The internal Rack engine constructor in
    `test/rack_context.cpp` belongs only to the headless executable.
    Leave decoder headers in `src/dep/` alone unless updating the dependency.
    Preserve [license notices](LICENSING.md).

## Verify the Change

Run commands from the root. See [setup](CONTRIBUTING.md#development-and-testing)
if Rack is absent. Choose checks that exercise the changed behavior.

| Change | Checks |
| --- | --- |
| DSP, state, module or preset | Reproduce the case, add focused assertions and run `make test` |
| Panel or guide | Build with `make`, inspect both themes and browser previews in Rack, then review the [captures](docs/README.md) |
| Manual or manifest | Run `make -C docs check` and build the affected manual, for example `make -C docs/manual-hertz` |
| Packaging or publication | Follow the [release checklist](docs/release.md), including `make dist` |
| Contributor docs or metadata | Check links and commands, then follow the [metadata checks](CONTRIBUTING.md#repository-checks) |

For a musician-facing change, review the README, panel guide, presets,
manual and Unreleased notes together. Edit sources and tracked captures.
Keep compiled manuals in ignored build directories. If Rack or an audio
device is unavailable, state which visual or listening checks remain.

Run `git diff --check` and review the final diff. Report commands, outcomes,
limitations and any unverified claims. Include the commit, push result,
pull request link and current CI status. Tagging, publishing a release and
submitting to VCV Library are separate actions that each need explicit
direction.
