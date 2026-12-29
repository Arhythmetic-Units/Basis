# Basis Support

Start with the [module list and patch examples](README.md). In Rack, search
for the module name followed by **Manual** to find its passive panel guide.
A source checkout can include modules that have yet to ship. The PDF links
point to the [latest release](https://github.com/Arhythmetic-Units/Basis/releases/latest).
For development versions, [build the matching manuals](docs/README.md).

## Questions and Bug Reports

1.  Check the [changelog](CHANGELOG.md) and
    [existing issues](https://github.com/Arhythmetic-Units/Basis/issues).
2.  Try to reproduce the problem in the smallest patch you can.
3.  [Open an issue](https://github.com/Arhythmetic-Units/Basis/issues/new/choose).
    Describe what you expected to hear or see and what happened instead.

You can file a report without compiling Basis. Include the following details
where relevant.

-   Include the module name, Rack and Basis versions, operating system,
    processor architecture and sample rate. Mark unknown details as unknown.
-   List the cables, signal levels, channel counts, control settings and
    steps to follow after loading the patch.
-   For clicks or timing problems, include tempo, clock division and the
    trigger or action that causes the problem. For Weber, mention whether
    you recorded a take or loaded a file and give its format.
-   For a crash, include the relevant Rack log excerpt. Remove personal
    paths and private data from logs and patches. Share only recordings
    you have permission to distribute.

For a feature request, describe the musical goal, your current workaround
and how the change would affect existing patches. For a build problem, add
the commit, toolchain, SDK version, exact command and first error.

## Private Reports

For a suspected security problem or a report containing sensitive data,
contact [Arhythmetic Units](mailto:arhythmetic.units@gmail.com) privately.
Leave sensitive details out of public issues and pull requests.
See [Contributing](CONTRIBUTING.md) for development and testing.
