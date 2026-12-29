# C++ Style Guide

Basis uses Rack's C++11 build settings. Follow the conventions of the
surrounding module and preserve existing copyright and license notices.

## File Structure and Naming

-   Keep reusable processors in `src/dsp/` under namespace `Basis`. Put Rack
    adapters, controls and rendering in the module's `.cpp` file.
-   Include dependencies explicitly. Match neighboring headers' use of
    `#pragma once` and keep templates in headers.
-   Use four spaces, opening braces on the declaration line, PascalCase for
    types and upper snake case for Rack IDs. Match existing method names.
-   Preserve model slugs, parameter and port indices, serialized keys and
    preset compatibility. Append new IDs before the corresponding count.

## DSP and Rendering

Document sample rates, voltage ranges, time units and state transitions.
Explain the assumptions behind a formula and how a processor handles reset,
silence, invalid inputs and sample rate changes.

Keep audio processing bounded. Allocate buffers ahead of time and keep file
access, blocking waits, logging and drawing out of the audio callback.
Keep UI drawing separate from engine state changes. Check both panel themes
and the Rack browser preview when changing a widget.

## Review

Run `make test` from the repository root with the
[build prerequisites](../../README.md#build-and-test). Add focused cases in
`test/` for changed behavior. Specify the input, expected output and tolerance
for numeric checks. Update the manual and panel guide when controls change.
