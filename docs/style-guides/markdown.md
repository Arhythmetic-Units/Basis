# Markdown Style Guide

Write for musicians patching Basis in Rack. Lead with the connection or
control the reader needs and describe the audible result.

## Structure and Formatting

-   Use one top-level heading per document and nest sections in order.
-   Wrap prose near 80 columns. Keep commands, links and table rows intact.
-   Use bullets for choices and numbered lists for ordered steps.
-   Mark panel labels in bold and use inline code for file paths, commands,
    identifiers and literal values. Include units for ranges and defaults.
-   Tag fenced code blocks with their language. Give the working directory
    and prerequisites for commands.

## Content and Maintenance

Keep patch examples and module summaries in the [README](../../README.md).
Put detailed operating instructions in the corresponding LaTeX manual and
build instructions in the [manuals guide](../README.md).

Use relative links for repository files. Link reader PDFs to the latest
release asset and preserve the capitalization of each module slug.
Describe both themes in panel image alt text. Check relative paths, run
`make -C docs check` from the repository root and inspect `git diff --check`.
