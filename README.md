# Basis

Basis is a free collection of modules for VCV Rack 2 by
[ArhythmeticUnits](https://arhythmetic-units.com). Its two flagship modules
are [Henry](#henry), a magnetic oscillator, and [Hertz](#hertz), an acid filter.

<p align="center">
  <a href="#henry">
    <img src="docs/panels/Henry-dark.png#gh-dark-mode-only" width="200" alt="Henry in Rack’s dark theme">
    <img src="docs/panels/Henry-light.png#gh-light-mode-only" hidden style="display:none" width="200" alt="Henry in Rack’s light theme">
  </a>
  <a href="#hertz">
    <img src="docs/panels/Hertz-dark.png#gh-dark-mode-only" width="100" alt="Hertz in Rack’s dark theme">
    <img src="docs/panels/Hertz-light.png#gh-light-mode-only" hidden style="display:none" width="100" alt="Hertz in Rack’s light theme">
  </a>
</p>

Patch Henry’s **MAIN** into **IN A** on Hertz and listen to **LP**. Turn up
**Drive** on Henry, then sweep **Cutoff** on Hertz to hear the extra harmonics.

| Module | Function | HP | Manual |
| --- | --- | ---: | --- |
| [Henry](#henry) | Magnetic oscillator | 20 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Henry.pdf) |
| [Hertz](#hertz) | Acid filter | 10 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Hertz.pdf) |
| [Pascal](#pascal) | Compressor and expander | 20 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Pascal.pdf) |
| [Weber](#weber) | Stereo tape machine | 16 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Weber.pdf) |
| [Kirchhoff](#kirchhoff) | Four-channel stereo mixer | 31 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Kirchhoff.pdf) |
| [Ampere](#ampere) | Coupled function generator | 20 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Ampere.pdf) |
| [Farad](#farad) | Envelope generator | 14 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Farad.pdf) |
| [Radian](#radian) | Phase LFO | 12 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Radian.pdf) |
| [Coulomb](#coulomb) | Rhythm generator | 16 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Coulomb.pdf) |
| [Volt](#volt) | Dual voltage processor | 16 | [PDF](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Volt.pdf) |

## First patch

Make a ringing drum with [Coulomb](#coulomb), [Hertz](#hertz) and
[Kirchhoff](#kirchhoff).

1. Patch Coulomb’s cyan **STR** output to **STRIKE** on Hertz. Leave both
   audio inputs on Hertz empty.
2. Set **Cutoff** near 180 Hz and **Resonance** to 94%.
3. Patch **LP** to **L/M** on Kirchhoff’s first channel. Monitor **MAIN L/R**
   to hear the drum.

Raise **Damp** on Hertz to shorten loud hits. For stereo movement, patch
[Radian](#radian)’s **A** output to the channel’s **Pan CV** input.

## Panel guides

In Rack’s module browser, search for the module name followed by **Manual**,
such as **Farad Manual**. Each 36 HP guide shows the signal path and CV
inputs. It needs no cables or expander connection.

Check **View → Use dark panels if available** for dark panels and guides.
Uncheck it for the light theme. Each PDF shows the dark panel on the cover
and the light panel and guide on the last page.

Compare the light and dark guides for
[Henry](docs/manual-henry/img/HenryManual.png), [Hertz](docs/manual-hertz/img/HertzManual.png),
[Pascal](docs/manual-pascal/img/PascalManual.png), [Weber](docs/manual-weber/img/WeberManual.png),
[Kirchhoff](docs/manual-kirchhoff/img/KirchhoffManual.png), [Ampere](docs/manual-ampere/img/AmpereManual.png),
[Farad](docs/manual-farad/img/FaradManual.png), [Radian](docs/manual-radian/img/RadianManual.png),
[Coulomb](docs/manual-coulomb/img/CoulombManual.png) and [Volt](docs/manual-volt/img/VoltManual.png).

## Henry

<p align="center">
  <img src="docs/panels/Henry-dark.png#gh-dark-mode-only" width="300" alt="Henry with A and B windings, MAIN waveform and XY scope in Rack’s dark theme">
  <img src="docs/panels/Henry-light.png#gh-light-mode-only" hidden style="display:none" width="300" alt="Henry with A and B windings, MAIN waveform and XY scope in Rack’s light theme">
</p>

Connect **MAIN** to a VCA and play **V/OCT**. Henry starts with winding B
an octave above A. **Drive** squares off the two waves. **Edge** brings out
short pulses when the cores change direction. Raise **Memory** to hold each
reversal longer, then turn **Damp** to take the bite off the high end.

**Couple** bends each oscillator with the other’s magnetic field. Turn left
to reverse the feedback. **Bias** widens opposite halves of the two waves.
**Ring** brings the product of A and B into **MAIN**. Plug another oscillator
into **RING IN** to replace B in that product. **A** and **B** stay separate.
The upper scope plots A against B. The lower one shows what reaches **MAIN**.
Right-click Henry and select **Show DIFF and FIELD in place of waveform**
to access the half-difference and the average magnetic field. Patching
either output keeps both jacks visible.

Try Rack’s **Randomize** while holding a note. It keeps **Pitch**, **Fine**,
**Free ratio** and **Frequency pulling**. Patch **RATIO** to keep the knob
setting too. The five starting points range from soft fundamentals to driven
bass, hollow reeds, metallic tones and strong feedback.

Click the ratio under the scope for fixed intervals or **Free ratio**.
Try **Capture range** with **Frequency pulling** on. Raise **Couple** from zero
to 10% to hear the beating stop. Right-click **Ratio** and enter `1.035` to
let the two pitches drift apart again.

**Open fifth**, **Reverse current**, **Iron reed**, **Glass wire** and
**Split winding** explore the two cores and the multiplier. The
[panel guide](docs/manual-henry/img/HenryManual.png) shows the signal path. The
[manual](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Henry.pdf) covers CV scales and older patches.

## Hertz

<p align="center">
  <img src="docs/panels/Hertz-dark.png#gh-dark-mode-only" width="160" alt="Hertz panel in Rack’s dark theme">
  <img src="docs/panels/Hertz-light.png#gh-light-mode-only" hidden style="display:none" width="160" alt="Hertz panel in Rack’s light theme">
</p>

Hertz is a resonant acid filter. Patch a saw into **IN A** and listen to
**LP**. Start at 350 Hz with **Resonance** at 80%, **Melt** at 60% and
**Drive** at 35%. Send a short 0–10 V decay envelope to **VCA** and
turn up **Accent** until each note opens with a sharp chirp.

For tuned percussion, leave both audio inputs empty. Patch gates to
**STRIKE**, set **Cutoff** near 180 Hz and **Resonance** to 94%, then listen to
**LP**. Hertz samples the gate height at the rising edge (1–10 V) and
rearms at 0.1 V or below. Strike enters after the VCA. Turn **Accent** down
for a steady pitch or up for a descending chirp.

Load **Four ringing strings** and send a mono melody to **V/OCT** with a gate
per note to **STRIKE**. Each hit holds its pitch while the next one rings.
Right-click Hertz and open **Strike rotation** to choose two or four voices
mixed to mono. **Cutoff** and **FM** still move them together. Rotation
defaults to off and only applies with both audio inputs empty and mono cables.

Any polyphonic input gives you independent filters on all three outputs,
up to 16 channels. Mono signals feed every channel. Try a mono saw with
a chord on **V/OCT**, or use polyphonic **STRIKE** gates for a drum bank.
The rings follow channel one or the most recent rotating voice.

- **Damp** reduces resonance as the ladder stores energy. Turn it up
  to shorten loud hits while letting quiet tails ring. At zero, Hertz
  uses its original feedback response.
- **Melt** pushes the input into saturation, softens the feedback unevenly
  and bends the cutoff down as a note sustains. Modulate it with **MELT**.
- **Accent** opens the cutoff on sudden increases in input level. Leave
  space between notes for a stronger attack.
- **Drive** distorts each output after filtering. At zero the extra
  distortion is off. Raise it to flatten the resonant peaks and add grit.

**Gain** trims **IN A** before adding **IN B** at unity. **VCA** controls the
sum before filtering (0 V mutes, 10 V is unity, unpatched defaults to unity).
**LP**, **BP** and **HP** provide simultaneous low-pass, band-pass and
high-pass signals, soft limited to ±10 V. Bypass sends **IN A** to all three.

**Cutoff** spans 20 Hz to 20 kHz. **V/OCT** tracks one octave per volt.
**FM** adds exponential modulation with a bipolar amount control, up to
one octave per volt. **RES** adds 10 percentage points per volt.
**MELT** does the same at full positive **Depth**. Turn **Depth** left of
center to invert the modulation.

**Initialize** clears the tails, switches rotation off and starts at 1 kHz
with 72% resonance, 25% **Melt** and 20% **Accent**. Release a held gate
before the next strike. **Randomize** keeps **Gain**, **FM** amount, **Depth**
and rotation. With **V/OCT** or **STRIKE** patched, or a rotating preset with
no audio inputs, it also keeps **Cutoff** and respects zero **Accent**.

The [factory preset guide](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Hertz.pdf#page=6) covers ten patches.
Start with **Open ladder** for a clean sweep, **Envelope brass** for
shared VCA and **FM** control, or **Sub kick** for a 55 Hz drum.

## Pascal

<p align="center">
  <img src="docs/panels/Pascal-dark.png#gh-dark-mode-only" width="320" alt="Pascal panel in Rack’s dark theme">
  <img src="docs/panels/Pascal-light.png#gh-light-mode-only" hidden style="display:none" width="320" alt="Pascal panel in Rack’s light theme">
</p>

Pascal compresses or expands the full signal or three separate frequency bands.

Patch audio into **IN** and listen to **OUT**. Start with **Comp**, **Down**
and a fully wet **Mix**. Lower **Threshold** until the cyan ring shows gain
reduction. Lengthen **Attack** to let more of the transient through, then set
**Release** so the level recovers between hits.

For ducking, patch a sustained sound to **IN** and a kick to **SIDE**.
The kick controls the gain but stays out of the audio path. Without a cable,
**SIDE** follows **IN** before input gain. The detector uses 5 V as its 0 dB
reference. **Input Gain** trims the audio without moving the detector threshold.

| Mode | **Down** | **Up** |
| --- | --- | --- |
| **Comp** | Reduce peaks above threshold | Lift quiet details below threshold |
| **Expand** | Suppress tails below threshold | Accentuate hits above threshold |

**Ratio** ranges from `2:1` to `10:1`. At `4:1`, a 4 dB change on the active
side of the threshold becomes 1 dB in compression. In expansion, a 1 dB change
becomes 4 dB. Gain change stops at +12 or −60 dB before makeup. **Soft**
rounds the knee over 6 dB centered on the threshold.

**Manual** applies the **Makeup** knob to the wet signal. **Auto** replaces it
with the inverse of the curve’s gain at 0 dB, limited to ±12 dB. It restores
level in downward compression and leaves headroom for upward expansion.
For example, a hard knee, −12 dB threshold and `4:1` downward compression give
9 dB of automatic makeup. **Auto** matches a reference level, so perceived
loudness still depends on the sound.

**Mix** blends dry and processed audio. The rings around **Input Gain**,
**Makeup** and **Mix** show input, wet and final RMS levels. Red begins at 5 V
RMS. The cyan ring shows the amount of gain change, filling at 12 dB.

### Bring out bass movement and drum tails

Choose **Comp** and **Down**. Set **Threshold** to −12 dB, **Ratio** to
`4:1`, **Attack** to 5 ms and **Release** to 50 ms. Use **Manual** makeup
at 0 dB. Set **Gap** to `6`, **Bands** to 60% and **Drive** to 2×. Bring
**Mix** up from dry until you hear the texture between hits. Patch an
accent envelope to **DRIVE** to push selected notes harder.

- **Side HP** filters the detector only. Try 100 Hz to reduce kick pumping.
- **Gap** adds compression in the opposite direction. From `0` to `6` it fades
  in a second curve 6 dB away. From `6` to `12` it widens the gap. **Down**
  lifts tails below the second threshold. **Up** catches peaks above it.
  **Expand** ignores **Gap**. Leave it at zero for ordinary ducking.
- **Bands** blends full-band processing into three independent compressors
  or expanders split at 150 Hz and 2.5 kHz. **Low**, **Mid** and **High**
  trim the processed bands. The four meters show boost in cyan
  and cut in amber, in 2 dB steps.
- **Drive** saturates the wet signal after makeup. **Tone** tilts its
  balance around 1 kHz. Turn left for more bass or right for more bite.

Pascal defaults to full-band processing.

### Modulation

The pink inputs offset the knob settings. Positive voltage raises the value
and negative voltage lowers it. On the right half of the panel, the white
pointer shows the knob setting and the pink dot shows the value after CV.

| Input | Response | Range |
| --- | --- | --- |
| **THR** | 4 dB/V | −40 to 0 dB |
| **RATIO** | 0.8 per volt | `2:1` to `10:1` |
| **GAIN** | 2 dB/V | Up to +6 dB, with silence at minimum knob position |
| **MIX** | 10 percentage points/V | Dry to fully wet |
| **HP** | 50 Hz/V | Off to 500 Hz |
| **GAP** | 1.2 per volt | 0 to 12 |
| **DRIVE** | 0.4×/V | Off to 4× |
| **TONE** | 1.2 dB/V | −6 to +6 dB |
| **BANDS** | 10 percentage points/V | Full-band to three-band |
| **LOW, MID, HIGH** | 2.4 dB/V | −12 to +12 dB |

Right-click the panel and open **ENV output** to choose the control signal.

- **Gain change** is the default for new instances. It rises from 0 to 10 V
  for 0 to 12 dB of boost or reduction. Patch it to a filter cutoff to
  open the filter as the compressor works.
- **Detector** tracks the sidechain level, reaching 10 V at 5 V input.
- **Gain** tracks the multiplier before makeup. Unity is 10 V and boosts can
  reach about 40 V.

With **ENV source → Follow Bands**, turning up **Bands** shifts **Gain
change** toward the largest change in any band. **Gain** moves toward the
average of the three gain multipliers. **Detector** follows the full filtered
sidechain in this setting. Choose **Full**, **Low**, **Mid** or **High**
instead to isolate one path for any **ENV** mode. This works even with **Mix**
dry or **Bands** at zero.

Try **Bass follower** on a drum loop. Patch **ENV** to Kirchhoff’s **SEND CV**
and turn up **Send** to feed a delay on bass hits. **Parallel drum lift**
blends saturated compression with the dry hits and sends high-band gain
changes to **ENV**.

### Set the detector and timing

Right-click Pascal to choose a detector.

- **RMS** averages the last millisecond of audio. After a reset it uses
  the samples received so far.
- **Peak** responds immediately to rising peaks and decays with a 1 ms
  time constant.
- **Smooth** tracks power with a 2 ms rise and 30 ms fall. Try it on
  sustained bass to reduce flutter.

**Attack** sets how quickly processing increases. **Release** sets the
return to unity. Choose their shapes separately in the menu. Both times
assume a 12 dB change. When switching between boost and reduction, Pascal
returns to unity first.

Choose 1 ms or 10 ms of look-ahead to delay both audio paths while the
detector responds immediately, or leave it off. Hard clipping limits the
output to ±5 V. Soft clipping approaches those limits gradually.

## Weber

<p align="center">
  <img src="docs/panels/Weber-dark.png#gh-dark-mode-only" width="256" alt="Weber panel in Rack’s dark theme">
  <img src="docs/panels/Weber-light.png#gh-light-mode-only" hidden style="display:none" width="256" alt="Weber panel in Rack’s light theme">
</p>

Weber records and loops stereo audio. Play a phrase forward or backward,
or use a control voltage to move the playhead.

**Rec and Dub replace audio without undo.** Save a separate patch before
recording over a take or adding a layer.

1. Drop a mono or stereo WAV, FLAC or MP3 onto the panel. To record instead,
   patch audio to the lower left **L/M** and **R** inputs. Press **Rec** to
   start and again to finish.
2. Monitor the lower right **L/M** and **R** outputs. Turn on **Loop** and
   drag across the waveform to select a phrase. Drag inside the selection
   to move it or drag an edge to trim it.
3. Shorten **Length** until the loop becomes a pitched buzz. Adjust **Fade**
   to smooth the splice. Patch a slow LFO to **POS** and turn up its pink
   depth knob to scan through the take.
4. Raise **Drive** for saturation, a bass lift and speed-dependent treble
   loss. **Wow** adds shared stereo pitch drift and flutter. Both start off.

Shift-drag to select a new phrase. Double-click the waveform to reset the
window and zoom.

### Control playback

Right-click **Speed** for exact forward and reverse speeds or pause.
Double-click it to return to normal speed. **V/OCT** sets pitch. **LIN** adds
signed speed after pitch tracking, up to 1× per volt at full depth. **POS**,
**LEN** and **DRV** shift their knobs by 10% of travel per volt at full depth.
**Ping** alternates direction while looping. **Fade** smooths the join without
shortening the loop. The module menu’s **Match nearby loop edges** moves both
edges together by up to 2 ms to find a smoother splice.

The **PH** input maps 0–10 V across the window and takes over the playhead.
The **PH** output reports its position. Try a triangle wave for scratching
or patch the output to a second Weber’s **PH** input. **EOC** pulses at wraps,
turns and natural stops. By default, **TRIG** restarts playback. A cable at
**LOOP** overrides the **Loop** button.

### Tape settings

Click a field below the waveform or right-click the panel to change the
tape settings.

- Click **Studio** to choose **Studio**, **Reel**, **Cassette** or
  **Dictaphone**. The stock and **Drive** color playback, new recordings
  and overdubs. For transparent playback, choose **Studio** and set
  **Drive** and **Wow** to zero.
- **Rec** normally starts a take. Choose the last 2, 4, 8 or 16 seconds to
  roll a spare reel while the inputs are patched. Press **Rec** once to keep
  what just happened. The pink line shows how much history is ready. Only the
  captured take is saved.
- **Dub 100** keeps 100% of the previous layer. Try 95% and **Repeat until
  stopped** for a slowly fading tape loop. **Dub+** indicates repeat. **Dub**
  writes forward at normal speed across the entire recorded take. Press
  **Dub** to finish and listen, or **Stop** to finish silently. When you end a
  pass early, **Fade** blends the last part of the overdub back into the
  previous layer over up to 2 ms. Set it to zero for a hard cut.
- **Motion** → **Run** lets unpatched pink knobs vary playback. Turn left
  for drift or right for a new variation each pass. Center **LIN** for
  steady pitch. Click **Hold**, then **Held** to resume or transfer the
  variation to the knobs. External CV stays live.

Save the patch to keep a take. Weber holds 2,880,000 stereo frames (60 s at
48 kHz). Imported files stay linked by path.

### Clock a loop or play slices

Click **Free** below the waveform to choose how **TRIG** works.

- For **Clock length**, send two pulses to **TRIG**. Choose a loop length
  from `1/8` to `4` clock intervals. **Clock length and snap position** also
  snaps **Position** to slice boundaries. Until the clock locks or when it
  disconnects, snap mode treats the take as four beats. **Speed** still
  changes pitch and duration.
- **Step slices on trigger** advances one slice per pulse. Press **Play**
  to restart from **Position**. Use **Length** to choose 2, 4, 6, 8, 12,
  16 or 32 slices.

To pick individual hits from a drum loop, try **Select slice on trigger**.

1. Turn **Loop** off and **Position** fully left. Click the timing field
   again and choose `8`.
2. Patch gates to **TRIG** and a sequencer to **POS**. Turn the pink
   **POS** depth knob fully right.
3. Send 0 V, 5 V, 2.5 V and 7.5 V to hear slices 1, 5, 3 and 7.

Each trigger holds **Position** and **Length** until the next hit.
Unplug **TRIG** to hear changes immediately.

### Factory presets and reset

The [nine factory presets](https://github.com/Arhythmetic-Units/Basis/releases/latest/download/Weber.pdf#page=3) keep the file or take
already in Weber. Try **01 Clean Loop** for the original phrase, **03 Reverse
Pendulum** to play its middle half back and forth, or **06 Drifting Window**
to explore small details. For gates and CV, start with **04 Eight Cuts**.
Use **07 Last Four Seconds** to catch a phrase after playing it.

**Initialize** keeps the audio, restores the full window and stops playback
unless **LOOP** or **PH** takes control. Audio fades to the new state over 2 ms.
**Initialize** and factory presets both end the current pass and clear the
rolling history. To remove the source, choose **Clear sample** or
**Discard recorded take**.

**Randomize** blends in a new tape color over 10 ms. It varies stock,
**Drive**, **Wow** and nonzero **Fade** while preserving speed, window,
timing, **Gain** and CV depths. If **Wow** is off, it stays off in clock and
slice modes or when **V/OCT** or **LIN** is patched. **Randomize** does
nothing during **Rec** or **Dub**.

## Kirchhoff

<p align="center">
  <img src="docs/panels/Kirchhoff-dark.png#gh-dark-mode-only" width="450" alt="Kirchhoff panel in Rack’s dark theme">
  <img src="docs/panels/Kirchhoff-light.png#gh-light-mode-only" hidden style="display:none" width="450" alt="Kirchhoff panel in Rack’s light theme">
</p>

Kirchhoff mixes four stereo channels. Patch a mono source to
**L/M** or a stereo pair to **L/M** and **R**. Each jack sums its polyphonic
voices. Listen at **MAIN L/R**. Channel and master faders run
from silence to +6 dB. The center marks indicate unity gain.

- **Pan** turns down the opposite side, preserving both sides at center.
  **Width** delays the right side by 0–40 ms. Start near zero for a mono
  source and check the result in mono for phase cancellation. Modulating
  the delay changes pitch.
- **Solo** lets you audition several channels together. **Mute** always
  silences that strip, including its effects send. Both switches save with
  the patch.
- Connect **SEND L/R** to a fully wet effect and bring it back at **RETURN**.
  The left return also feeds the right when patched alone. Each send follows
  the strip fader by default. Right-click Kirchhoff, open **Pre-fader sends**
  and select a channel to bypass its fader and **Level** CV while retaining
  **Pan**, **Width**, **Mute** and **Solo**. Try **Wet only on channel one**
  with a reverb connected. The **Return** knob sets the wet level before the
  master fader. The return never feeds the send.
- **Pan CV** adds to the knob setting (±10 V from center to either edge).
  **Level**, **Width** and **Send** CV scale their controls from zero at 0 V
  to the panel setting at 10 V. For two unrelated loops, load **Equal power
  crossfade** and patch complementary 0–10 V envelopes to their **Level**
  inputs. **Level CV response → Equal power** applies a square-root curve to
  all four strips. At 5 V each passes 71% of its fader level. Use **Linear**
  for identical signals.
- Strip meters show the louder side after the fader. Master meters show
  left and right separately. Each segment spans 3 dB, with 5 V peak at
  the top yellow segment. Red indicates peaks above that reference.
  A white line holds each peak for one second. Colored fader tracks show
  effective gain, and pink dots show knob positions after CV.

### Shape the mix bus

All three bus controls start at zero for clean, unclipped summing. Their
CV inputs add 10 percentage points per volt. The effects send stays clean.

- **Crosstalk** bleeds high frequencies into adjacent strips. **Pan** two
  neighbors apart to hear the effect.
- **Glue** applies stereo-linked compression above 5 V, reaching `2:1` at full.
- **Drive** rounds peaks and lifts quieter sounds. A 5 V peak stays at 5 V.
  Lower **Master** to trim the result without changing the saturation.

The four arcs around **Drive** follow the strip peaks, clockwise from channel
1 at upper left. **Correlation** compares the main outputs. A reading near
−1 warns of cancellation when summed to mono. Try reducing **Width**.

## Ampere

<p align="center">
  <img src="docs/panels/Ampere-dark.png#gh-dark-mode-only" width="300" alt="Ampere panel in Rack’s dark theme">
  <img src="docs/panels/Ampere-light.png#gh-light-mode-only" hidden style="display:none" width="300" alt="Ampere panel in Rack’s light theme">
</p>

Ampere pairs two polyphonic function generators. Load **Gravity - Tidal
drift** from the preset menu. Patch **A** and **B** to the level CV inputs on
two Kirchhoff channels. Sweep **Link** clockwise to pull the two contours
together. Turn it back past noon to push them apart. Patch **CROSS** to
Hertz’s **STRIKE** input to hear the moments when the two levels trade places.

### Make a contour

Press **Fire** or patch a rising edge to **TRIG** for a 0–10 V envelope.
**Cycle** repeats it. **Freeze** or a high **FRZ** gate holds the output.
Idle channels slew **IN** within ±10 V. The module supports 16 voices.
Mono inputs feed every voice.

**Rise** and **Fall** set the two durations. At full positive **Time CV**,
each volt at **TIME** doubles both times. Turn the depth left of center to
reverse the effect. Effective times are limited to 0.5 ms–120 s. **Shape**
bends the contour without changing the stage durations. Clockwise gives
a slow start on the rise. **EOC** sends a 1 ms, 10 V pulse at the end of
the programmed fall, even when a spring is still moving.

### Connect the generators

The pink bar under the scope shows **Link** including CV. The center
**LINK** input adds 10 percentage points per volt.

| Mode | Interaction |
| --- | --- |
| **Free** | Independent slews or envelopes. **Link** scales both channels from ¼ to 4 times their duration, with unity at noon. |
| **Relay** | Fire either channel to pass a trigger to the other. **Link** moves the handoff from simultaneous through the peak at noon to the end of the fall. Either **Cycle** repeats the exchange. A busy receiver finishes its current envelope first. |
| **Lock** | A sets the period. B’s **Rise** and **Fall** set its rise-to-fall ratio. **Link** delays B by 0–1 turn. Try 25% for quadrature. Either trigger resets the pair. Frozen outputs rejoin the shared phase on release. |
| **Gravity** | Each output follows its contour on a spring. Turn **Link** left to repel, right to attract. Noon removes the force between the channels. |
| **Couple** | **Depth** on A sets how strongly B changes A’s speed, and vice versa. Positive speeds up, negative slows down for positive signals. **Target** selects **Rise**, **Fall** or **Both**. **Link** sets the overall amount, up to an eightfold rate change at 10 V. |

Use the response selector below the scope to choose how each channel moves.
**Curve** gives a continuous bend. **S-curve** eases the ends of envelope
stages. **Steps** quantizes the level from 32 intervals at center **Shape** to
two at either extreme. **Elastic** rings after a sudden change. **Inertia**
carries velocity through turns with less bounce. **Mass** slows the spring in
**Elastic**, **Inertia** and all **Gravity** settings. The main outputs stop
at ±10 V.

### Read and patch the outputs

**View** selects a two-second history of voice one. **XY** plots A horizontally
and B vertically. **Time** overlays A in cyan and B in pink. **Phase** plots
voltage against envelope progress, with white starts and amber relay handoffs.
The scale changes from 0–10 V to ±10 V when the trace goes negative.

| Output | Signal |
| --- | --- |
| **MEAN** | Mean of A and B |
| **DIFF** | A minus B, up to ±20 V |
| **MIN / MAX** | Lower and higher of the two voltages |
| **MULT** | A × B divided by 10 V |
| **CROSS** | 1 ms, 10 V trigger when the difference crosses from one side of a ±25 mV dead band to the other |

For an evolving rhythm, load **Couple - Push and pull** and patch **CROSS**
to a percussion trigger. For a steady pan, load **Lock - Quarter turn**
and patch **DIFF** to Kirchhoff’s **Pan CV**.

## Farad

<p align="center">
  <img src="docs/panels/Farad-dark.png#gh-dark-mode-only" width="224" alt="Farad panel in Rack’s dark theme">
  <img src="docs/panels/Farad-light.png#gh-light-mode-only" hidden style="display:none" width="224" alt="Farad panel in Rack’s light theme">
</p>

Farad generates polyphonic envelopes that respond to velocity and recent
notes. Patch Farad’s **ENV** to **VCA** on Hertz, **LAG** to **FM** and
**DIFF** to **RES**. Start with a small positive **FM** amount. Feed a steady
tone to Hertz and tap **Fire**. The amplitude responds first, the cutoff
follows and resonance changes direction as the note fades.

### Shape a phrase

Turn up **Charge** and play a few quick notes. Each strike adds charge to
a reservoir that drains between notes. Residual charge slows the next
attack and extends its decay. The amber meter shows how much remains.
**CHG** adds to the knob setting at 10 percentage points per volt.

Patch velocity to **VEL** (0–10 V, normalled to 10 V). Turn **Velocity**
right for faster attacks, higher peaks, longer decays and more sustain on
strong notes. Turn left to reverse the response. The center ignores velocity.
Farad samples velocity at each strike, including each new loop. Set both
**Charge** and **Velocity** to zero for the programmed timing and levels.

### Choose a mode

- **ADSR** follows **Gate** or **Fire**. Releasing the gate starts **Release**
  from the current level. **Trig** restarts **Attack** from the current level.
  A trigger alone completes **Attack** and goes straight to **Release**.
- **AD** runs **Attack** and **Decay** once per rising edge on **Gate** or
  **Trig**. Short gates still reach the peak. **Sustain** and **Release** are
  unused.
- **Loop** repeats AD continuously. With **Charge** and **Velocity** at zero,
  set **Attack** and **Decay** to 250 ms each for a 2 Hz triangle.
- **Gated** repeats **Attack** and **Decay** between the sustain floor and peak
  while the gate is high. Lower **Sustain** to deepen the movement. Let go
  anywhere in the cycle to enter **Release**.

Turn **Rise** clockwise for a slower start and **Fall** clockwise for a
steeper initial drop. Neither changes the duration. **Time** scales all
three durations together. Each volt at **TIME** or the individual **A**,
**D** and **R** inputs doubles the corresponding times. **S** adds ten
percentage points of sustain per volt. Mono inputs feed up to 16 voices.

### Factory presets for Farad

Start with **01 Slow Motion**. It runs without a cable. Watch the cyan
trace fall behind the dashed reference as charge builds. Patch **±5** to
a pan input or **LAG** to a filter cutoff.

| Preset | Try it |
| --- | --- |
| **02 Afterglow** | Tap **Fire** once, then rapidly. Each attack softens and the tail stretches. Wait a few seconds and try again. |
| **03 Hammer** | Patch gates to **Gate** and 0–10 V velocity to **VEL** on successive notes. Stronger notes open faster and sustain higher. |
| **04 Ghost Notes** | Use the same gate and velocity pattern. The quiet notes now get the accents. |
| **05 Tremolo Tail** | Hold **Fire** for a steady triangle above a 3.2 V floor. Let go to hear the half-second release through a VCA. |
| **06 Winding Down** | Hold **Fire** for a slowing roll. Vary **VEL** during the roll to shape each new attack. Patch **DIFF** to resonance for extra movement. |

### Read the display

The display follows the first voice over the last 1.26 seconds. Dashed
**BASE** shows the same notes without **Charge** or **Velocity**. Cyan **ENV**
is the actual 0–10 V envelope. Pink **LAG** follows it with a faster rise and
a slower, charge-dependent tail. **DIFF** is **ENV** minus **LAG**, ranging
from −10 to +10 V. It goes positive when **ENV** leads and negative when
**LAG** lingers.

**±5** is **ENV** shifted down 5 V. **EOC** sends a 10 V pulse at the end of
**Release** or each completed AD cycle. It lasts 1 ms or half a loop, whichever
is shorter. **LAG** can continue to fall after **EOC**.

## Radian

<p align="center">
  <img src="docs/panels/Radian-dark.png#gh-dark-mode-only" width="190" alt="Radian waveform and phase controls in Rack’s dark theme">
  <img src="docs/panels/Radian-light.png#gh-light-mode-only" hidden style="display:none" width="190" alt="Radian waveform and phase controls in Rack’s light theme">
</p>

Radian reads one waveform at four positions. The four dots on the wave match the
colored strips above **A–D**. Start with **A** and **C** on two Kirchhoff
pan inputs. The default 1 Hz sine moves the channels in opposite directions.
Turn **Spread** down to bring the dots together.

### Set the pattern

Click a field below the wave or right-click the panel.

- In **Quadrature**, all four outputs run at the same rate. Click the field
  to change their ratios. **Harmonic** gives 1, 2, 3 and 4 cycles per master
  cycle. Try **Subharmonic** for longer phrases or **Pendulum** to run **B** and
  **D** backward. **Octaves** and **Polyrhythm** offer two more sets of ratios.
- Switch **Classic** to **Random** and choose one of 16 **Seed** patterns.
  Turn **Shape** from smooth through linear to eight held values. In **Classic**
  the same knob runs from sine through triangle to pulse.
- Choose **Window** to give each wave a rest. **Skew** sets the active
  fraction of a cycle. Turn **Shape** from a rounded fade through a
  triangle to a gate. **Curve** bends the sides of the fade.
- **Warp** bends time within each cycle. Push it past about 36% either
  way for brief reversals. **Orbit** drifts the spacing between outputs.
  Center it to park the current spacing. Pulse **RST** to clear the drift.
  Both controls accept ±5 V modulation.

### Choose a timing source

Leave **CLK** and **PH IN** empty to use **Rate** and **V/OCT**. With a clock
patched, **Ratio** sets the rate after the second pulse. Patch Weber’s **PH**
output to **PH IN** to override the clock and free rate. The pattern now
follows the tape in either direction. **FRZ** holds the playhead. **PH**
always carries the unwarped 0–10 V master ramp. **A–D** switch between ±5 V
and 0–10 V. All five outputs support up to 16 channels.

**Initialize** restores the 1 Hz bipolar sine in quadrature. **Randomize**
keeps **Rate**, **Ratio**, polarity and master phase while changing the wave and
spacing. Rhythmic settings clear **Orbit** drift.

### Factory presets for Radian

Loading any of these presets restarts the playheads. With **CLK** patched,
send two pulses to establish tempo.

- **01 Slow Exchange** gradually brings two pans together and apart. Use **A**
  and **C**.
- **02 Folded Pendulum** bends opposing ramps. Try **A** and **B** on two
  filter cutoffs.
- **03 Cross Rhythms** sends 2, 3, 5 and 7 pulses per cycle to four envelope
  triggers.
- **04 Tape Garden** follows Weber when you patch **PH** to **PH IN**.
- **05 Stepped Harmonics** plays the same eight values at four speeds.
- **06 Four Way Fade** crossfades four level CVs with a constant 10 V sum.
- **07 Gate Relay** opens **A**, **B**, **C** and **D** in order. Lower
  **Skew** for gaps.
- **08 Breathing Pair** crossfades two pairs of levels over eight seconds.
- **09 Glass Staircase** offsets four copies of an eight-step pattern.

## Coulomb

<p align="center">
  <img src="docs/panels/Coulomb-dark.png#gh-dark-mode-only" width="240" alt="Coulomb rhythm display and charge meters in Rack’s dark theme">
  <img src="docs/panels/Coulomb-light.png#gh-light-mode-only" hidden style="display:none" width="240" alt="Coulomb rhythm display and charge meters in Rack’s light theme">
</p>

Patch Coulomb’s cyan and pink **STR** outputs to **STRIKE** on two
separate Hertz modules. Tune one low and the other high. Listen to both
**BP** outputs. Load **Seven against four** on Coulomb and sweep **Couple**
from left to right. The voices take turns on the left and increasingly
strike together on the right.

**Initialize** clears the take and starts a repeatable live groove at 120 BPM.
**Randomize** keeps **Tempo**, **Length** and routing. On a captured phrase it
changes **Memory** without rewriting the take. Center **Memory** to recover it
at the next wrap.

### Shape the rhythm

Each row controls one reservoir. **Rate** adds charge continuously. **Leak**
drains both reservoirs between events. Each clock pulse gives a charged voice
a chance to fire. Lower **Thresh** for more hits. A favors the first sixteenth
of each beat and B favors the third. Higher charge makes a stronger strike.
**Drain** spends a fraction of that charge on each event. High **Drain**
leaves room for rests. Low **Drain** keeps the voice ready to fire.

At full negative **Couple**, only one voice can win a step. A lone hit also
takes energy from the other reservoir. At noon the voices act independently.
Positive coupling shares energy and can trigger the other voice, even if it
is empty. At full positive both start together whenever either fires.

Raise **Burst** to spend excess charge on up to four evenly spaced strikes
per step. Each repeat is 78% as strong as the last. **Tail** lengthens
the gate and envelope relative to the spacing. The screen shows the most
recent pass in live mode and the loop in capture mode. Split bars show
bursts. The two meters on the right show remaining charge.

### Factory presets for Coulomb

- **Backbeat** accents beats two and four with quieter ghost notes.
- **Three over four** fits three A strikes and four B strikes into 12 steps.
- **Hertz call and response** and **Drifting offbeats** offer a fixed exchange
  and a shuffled loop. These first four presets load with **Take** lit.
- **Seven against four**, **Linked showers** and **Split current** generate
  shifting accents, paired bursts and alternating leads.
- **External sparks** waits for audio or CV at **EXC A** or **EXC B**.

### Split a clock between two voices

Load **Split current** or right-click and enable **Split clock between A and
B**. Each live step goes to one row. At noon, **Couple** favors the row with
more charge relative to its threshold. Turn fully left for A or fully right
for B. Patch Radian’s bipolar **A** into **LINK** to move between them. Each
row keeps its own charge, even when the other fires. Set **Burst** to zero for
one strike per step, or send 0 V to **VEL** to insert rests.

### Capture a performance

1. Set **Length** to 1–32 steps and let the rhythm play.
2. Press **Take** or pulse **CAP**. The button lights and the most recent
   steps loop from the next clock pulse, oldest first. If fewer steps have
   played, Coulomb captures what it has.
3. Lower **Length** to repeat just the first few steps. Raise it again to
   recover the rest. Press **Take** again to discard the take and resume
   live generation.

Turn **Memory** to vary the loop.

- At noon, **Memory** repeats both voices with their original velocities,
  burst subdivisions and tails. The clock still sets playback speed.
- Turn left to replace a growing share of paired steps with live decisions.
  Turn fully left to hear entirely live playing while keeping the take.
- Turn right to shuffle paired steps each pass. Hit counts stay intact.
  Center **Memory** to restore the original order at the next wrap.

**LOCK** holds a temporary loop while high or suppresses variation on an
existing take. Saving a patch stores a latched take and the random generator
state. The playhead and charge meters restart on load. **Hertz call and
response** and **Drifting offbeats** open with captured phrases.

### Patch points

- **Tempo** runs sixteenths at 30–300 BPM. Patching **CLK** advances one
  step per rising edge. The first pulse uses **Tempo** for timing. Subsequent
  pulses measure the preceding interval. An early pulse cancels outstanding
  repeats. **RST** clears charge and cues step one on the next pulse,
  including a simultaneous clock. **LOOP** pulses on step one.
- **EXC A/B** add charge from either polarity of audio or CV. Load
  **External sparks** and patch Weber audio into **EXC A**. Both rates start
  at zero so the input supplies the energy. Hits stay on the clock grid.
- **RATE** moves both rates. Each **TAIL** input affects its own row.
  **BST** controls **Burst**. These add 10 percentage points per volt.
  **LINK** and **MEM** add 20 points per volt to **Couple** and **Memory**.
  The **VEL** input scales both live voices from silent at 0 V to full
  at 10 V. Leave it empty for full strength.
- Each color has a short velocity-sensitive **STR**, a 10 V **GATE**,
  a curved **ENV** and continuous **CHG**. Strike, envelope and charge
  range from 0 to 10 V. The **VEL** output holds A’s most recent strength.
  Try **Linked showers** with A’s **CHG** modulating B’s **Tail**.

### Patches from the 10 HP prototype

Allow 6 HP of extra space when opening an older patch. Coulomb loads a
fixed approximation of the original pattern.

| Prototype connection | Current behavior |
| --- | --- |
| **HIT** and **REPLY** | Carry the **STR** signals for A and B. Move the cables to **GATE** for sustained pulses. |
| **NEW** | Toggles capture. |
| **Density**, **Shift** and **Evolve** CV | Control **Rate**, **Couple** and **Memory**, respectively. |

## Volt

<p align="center">
  <img src="docs/panels/Volt-dark.png#gh-dark-mode-only" width="240" alt="Volt’s two transfer curves and operation display in Rack’s dark theme">
  <img src="docs/panels/Volt-light.png#gh-light-mode-only" hidden style="display:none" width="240" alt="Volt’s two transfer curves and operation display in Rack’s light theme">
</p>

Volt shapes two signals independently, then combines them. Patch an LFO to **A
IN** and an envelope to **B IN**. Patch **MATH** to a filter’s cutoff.
Click the operation display and choose **Min**. Turn **Operation** toward
**Multiply** to hear the envelope shift from limiting the LFO to scaling its
depth. With **Min** selected and **Depth** fully clockwise, patch a 0–1 V LFO
to **CV** to sweep between those two operations.

### Learn a range

1. Set the switch beside **Learn** to **±5** for bipolar modulation or
   **0–10** for an envelope.
2. Hold **Learn** while the source plays through its full range. The header
   shows the smallest and largest input across all voices. The current
   mapping keeps playing during capture.
3. Release **Learn** to apply the new mapping. The measured endpoints now hit
   the selected limits. Values beyond the endpoints stop there. The switch can
   change the destination later without another capture.

Each channel remembers its calibration in the patch. A span below 10 mV
shows **No range** and leaves the previous calibration intact. Right-click
the panel to clear either calibration. With no calibration, the input passes
through unchanged at the default knob settings.

### Shape and measure

Each graph plots input horizontally and output vertically. The dot and
voltage pair follow voice 1. Click a graph to toggle its output meter.
**Min**, **Max**, **DC** (mean) and **RMS** (including DC) measure every
sample over successive 100 ms windows.

| Control | Effect after range mapping, in processing order |
| --- | --- |
| **Scale** | Multiply by −2 to +2. Negative settings invert polarity. |
| **Bias** | Add up to ±10 V. With an unpatched, uncalibrated input this supplies a constant. |
| **Curve** | Turn left to lift small signals or right to compress them toward zero. Preserves polarity. The switch sets the reference at 5 or 10 V. Larger magnitudes pass unchanged. |
| **Fold** | Increase drive and blend in reflections at the selected range boundaries. |
| **Steps** | Round to a grid anchored at zero. Set `0` for continuous output, `10` for whole volts or `120` for semitones at 1 V/octave. |

**A OUT** and **B OUT** carry the processed signals. **DIFF** always gives
A minus B. The four outputs follow the widest cable, up to 16 voices.
Mono inputs feed every voice. The controls can push the final output
beyond the learned limits.

### Play two pitches from one cable

Load **Diatonic thirds**, patch a slow 0–1 V ramp to **A IN**, and connect
**A OUT** and **B OUT** to two equally tuned oscillators at 1 V/octave.
A climbs C major while B plays E over C, F over D, and so on. Plug a
second melody into **B IN** to take over B.

Right-click Volt to set up your own variation. **Use A when B is unpatched**
feeds the raw A signal to B, including **Learn**. Each side still has its own
controls. This routing also works with pitch processing off.

Under **Pitch after Steps**, select a **Scale** and **Root** for both
channels. Leave **Steps** at zero for smooth input to the quantizer. Each
voice snaps to the nearest scale note (0 V is C) and holds five cents
past the midpoint to prevent chatter. **B shift** then moves B by up to
seven scale degrees in either direction. The graphs show the key and
output voltage. **MATH** and **DIFF** use the resulting pitches. Both routing
and pitch processing default to off and save with the patch.

### Morph two signals

Click the central display to select an exact operation or turn **Operation**
to blend adjacent results. At full **Depth**, each volt moves one position.
Turn **Depth** left of center to reverse CV direction. The selection stops at
the first and last operations. The screen shows the blend for voice 1.

| Position | MATH output |
| --- | --- |
| **0 · Sum** | A + B |
| **1 · Mean** | (A + B) / 2 |
| **2 · Min** | Lower of A and B |
| **3 · Multiply** | A × B / 10, with unity gain at B = 10 V |
| **4 · Max** | Higher of A and B |
| **5 · &#124;A−B&#124;** | Absolute difference |
| **6 · A−B** | A − B |
| **7 · Power** | B shapes A. Limit A to ±5 V, raise its normalized magnitude to the power `2^(B/5)`, then restore polarity and scale. The exponent spans ¼ to 4. |

### Initialize and Randomize

**Initialize** clears calibrations, restores the graphs and turns off pitch
and input sharing. A and B pass through at unity. **MATH** starts at **Sum**
with full **Depth**, so CV can still move it. **DIFF** gives A minus B.

**Randomize** keeps routing, calibrations, range switches and meter views.
With pitch on, only **B shift** changes. With pitch off, Volt pairs opposing
curves and may add steps or gentle folding on one side. At **0–10 V**, Volt
keeps **Scale** and **Bias** so inverted envelopes still run backwards. At
**±5 V**, it varies gain while keeping polarity and resets **Bias** to zero.
Leave **CV** empty to vary **Operation** and **Depth**. Patch **CV** to
keep both settings fixed.

### Factory presets for Volt

- **Pentatonic mirror** turns a ±5 V triangle on A into two C minor pentatonic
  lines moving in opposite directions.
- **Velocity curves** turns 0–10 V on A into a softer response on **A OUT**
  and a more percussive response on **B OUT**.
- **Full-wave rectifier** takes a bipolar wave on A and sends its absolute
  value to **MATH**.
- **Diatonic thirds** harmonizes a melody on A in C major. Leave B unpatched.
- **Mid and side** takes left and right on A and B. **MATH** gives mid and
  **DIFF** gives side.
- **Null test** subtracts a processed copy on B from a reference on A. Match
  gain and timing first.
- **Envelope and inverse** takes a ±5 V source on A and gives opposing 0–10 V
  outputs.
- **Chromatic staircase and fifth** snaps A to semitones and shifts B up seven
  semitones. **Randomize** changes the interval.
- **Wavefold and ring modulate** folds A and multiplies it by a bipolar B.
- **Envelope intersection** combines two envelopes. A 0–10 V ramp on **CV**
  sweeps from **Min** through **Multiply** to **Max**.
- **Carved steps** blends **Max** and the absolute difference between two
  staircases. Try unrelated LFOs on A and B.

## Support and contributions

See [Support](SUPPORT.md) for troubleshooting and issue reports. The
[contributor guide](CONTRIBUTING.md) covers architecture, testing and pull
requests. See [agent instructions](AGENTS.md) for coding assistants and the
[release checklist](docs/release.md) for maintainers.

## Build and test

To rebuild the PDFs, see the [manual build instructions](docs/README.md).

From the repository root, follow the
[build and test instructions](CONTRIBUTING.md#development-and-testing)
for prerequisites, Rack SDK setup, packaging and local installation.
The tests run the registered Rack modules without a GUI.

Saved patches use plugin ID `ArhythmeticUnits-Basis`. Each model ID matches
the module name in the table above. Panel guides append `Manual` to the name,
as in `PascalManual`.

See the [changelog](CHANGELOG.md) for release notes.

## Citation

If you use Basis in research, cite Christian Kauten, *Basis: Modular
Synthesis Tools for VCV Rack*, Arhythmetic Units. Include the version or
commit you used. See [CITATION.cff](CITATION.cff) for software metadata.

## License

Basis source code uses [GPL-3.0-or-later](LICENSE). Original panel and guide
designs, branding and illustrations use [CC BY-NC-ND 4.0](docs/licenses/CC-BY-NC-ND-4.0.txt).
Liberation Sans Bold uses the [SIL Open Font License 1.1](docs/licenses/LiberationSans-OFL.txt).

You may use Basis in commercial recordings and show it in monetized demos.
See [LICENSING.md](LICENSING.md) for artwork attribution, reuse permissions,
trademark terms and third-party notices.
