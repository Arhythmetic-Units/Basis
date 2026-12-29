# Basis changelog

## Unreleased

## 2.3.0 (2026-12-29)

Each of the ten instruments has a 36 HP panel guide and a PDF manual.
Search Rack’s module browser for the instrument name followed by **Manual**.
The [module list](README.md) links to the PDFs. The README and manuals
show both Rack themes.

### New modules

- [Ampere](README.md#ampere) (20 HP) pairs two polyphonic function
  generators with five interaction modes, spring dynamics, an XY scope
  and six derived outputs. Both channels start with **Cycle** on.
- [Farad](README.md#farad) (14 HP) generates polyphonic envelopes with
  charge memory, velocity response and four modes. It starts in **Loop**.
  Compare the programmed envelope with the actual envelope and its
  lagging copy on the display.
- [Radian](README.md#radian) (12 HP) drives four LFO outputs with six
  ratio patterns, **Warp**, **Orbit**, repeatable random waves, clock sync
  and external phase. Try the **Window** waveform with **06 Four Way Fade**
  or **07 Gate Relay**. Other new presets include **08 Breathing Pair** and
  **09 Glass Staircase**. Loading a factory preset realigns the playheads.
  **Randomize** preserves timing.
- [Coulomb](README.md#coulomb) (16 HP) turns two coupled charge reservoirs
  into rhythms. Start with a repeatable downbeat, excite either voice with
  audio or CV, add bursts and capture up to 32 steps. Try **Backbeat** or
  **Three over four** for a captured rhythm. Load **Split current** to
  split the clock between the voices. **Randomize** preserves timing.
- [Volt](README.md#volt) (16 HP) processes two polyphonic signals with
  range learning, live transfer curves and output meters. Blend eight
  operations with CV. Right-click to snap both outputs to a scale, shift B
  by scale degrees or feed A to both channels. **Randomize** changes only
  **B shift** in pitch mode and pairs contrasting curves otherwise. The 11
  presets include **Pentatonic mirror**, **Full-wave rectifier** and
  **Velocity curves**. Try **Diatonic thirds** with a single pitch cable.
- [Henry](README.md#henry) (20 HP) pairs two magnetic oscillators with
  induction pulses, ring modulation, independent sync, free tuning and
  frequency pulling. **Randomize** changes the sound while keeping **Pitch**
  and **Fine**. Patching **DIFF** or **FIELD** reveals both outputs.

Ampere and Farad now scroll smoothly. Farad’s dashed reference stays
aligned with the waveform.

### Updated modules

- [Pascal](README.md#pascal) grows from 10 to 20 HP. New controls and CV
  inputs cover sidechain high-pass filtering, two-way compression, wet
  drive, tone, three-band processing and individual band trims. Choose
  **Smooth** detection or select a band for **ENV**. Of the six factory
  presets, **Quiet detail** and **Short room** use 1 ms of look-ahead to
  preserve the next attack. **Initialize** smooths the audio transition.
- [Hertz](README.md#hertz) adds velocity-sensitive strikes, dynamic
  resonance damping, 16-channel polyphony, optional two- or four-voice
  strike rotation and ten factory presets. Existing patches retain the
  original response and 10 HP footprint. **Randomize** preserves tuning
  and CV depths in strike patches. **Initialize** clears tails without
  retriggering held gates.
- [Weber](README.md#weber) becomes a 16 HP stereo tape machine. Record,
  overdub or capture recent audio. Choose a tape stock and add saturation,
  wow and flutter. Scan a loop with CV, sync it to a clock or play equal
  slices by CV or successive triggers.
- [Kirchhoff](README.md#kirchhoff) grows from 26 to 31 HP and adds six
  factory presets. **Drive**, **Crosstalk** and **Glue** accept CV and
  start at zero. Choose pre-fader sends per channel and an equal-power
  response for **Level** CV. New indicators show modulation, channel
  peaks around **Drive**, peak hold and stereo correlation. **Initialize**
  smooths the audio transition. Preset recall and **Randomize** crossfade
  **Width** changes to avoid brief pitch sweeps.

The Rack model IDs remain `Pascal`, `Hertz`, `Weber` and `Kirchhoff`.

### Weber playback and recordings

- **Initialize** and all nine factory presets keep the current audio.
  **09 Clocked Stutter** uses a four-beat grid while waiting for sync.
- **Randomize** varies tape color and fades without moving the window.
  Pitch drift is limited. If **Wow** is off, it stays off when clocking,
  slicing or controlling speed by CV.
- Playback levels are more consistent and the window drifts less.
  The **08 Fading Layers** preset uses **Reel** stock. Crossfades preserve
  the loop period.
- Retriggers, reversals, loop edits, **Initialize** and **Randomize**
  now sound smoother. **Fade** also softens early overdub endings and
  the monitor signal where repeated overdubs meet.

### Opening prototype patches

- **Ampere** renames **SUM** to **MEAN** and **Orbit** to **Lock**.
  **Farad** renames **Elastic** to **Velocity**. Both keep existing
  settings and connections.
- **Radian** retains the control and port IDs of the 10 HP prototype.
- **Coulomb** loads patterns from the 10 HP prototype as fixed
  approximations. **HIT** and **REPLY** now send short strikes. Move
  those cables to **GATE** for sustained pulses. See the
  [connection changes](README.md#patches-from-the-10-hp-prototype).
- **Henry** replaces **SUM** with **MAIN** and **EXC** with **RING IN**.
  Older patches retain their cables but sound different.

## 2.2.0 (2026-12-29)

- Replace Hertz’s five-model sweep with a resonant acid ladder, transient
  **Accent** and post-filter **Drive**.

## 2.1.0 (2026-12-29)

- Rename the plugin to Basis.
- Refresh all four panels in both Rack themes with value arcs, pink CV
  labels and color-coded mixer channels.
- Add Kirchhoff, a four-channel stereo mixer with CV, stereo effects loop,
  channel and master peak meters.
- Add Weber, a stereo sample player with waveform trimming, reversible
  looping, band-limited through-zero playback and WAV, FLAC and MP3
  support. Select linear speed CV from the context menu to reverse
  playback with a bipolar signal. **V/OCT** remains the default.
- Add Hertz, a five-model morphing filter with three simultaneous outputs.
  The final quarter now blends from the transistor ladder to SEM.

## 2.0.0 (2026-12-29)

- Prevent false boost or attenuation as the RMS detector fills after reset.
- Release to unity before reversing gain direction and improve accuracy for
  slow, deep gain reductions at high sample rates.
- Correct both upward modes and expansion ratios.
- Use a 6 dB soft knee and smooth makeup and look-ahead changes.
- Add four CV inputs, independent attack and release shapes, and selectable
  **ENV** signals.
- Add knob scales and CV legends and capture short peaks between meter updates.
- Rename Big Squish to Pascal and draw both panel themes in Rack with NanoVG.
- Ship Pascal alone.
- Enable automatic makeup.
- Align dry and wet audio when look-ahead is enabled. Changing the delay
  no longer resizes the audio buffer during processing.
- Add Rack bypass routing, named ports and switches, and regression tests.
