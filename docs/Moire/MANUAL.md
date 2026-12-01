# Moire

**Dormant Audio · 4HP gate masker / rhythmic switch for VCV Rack 2**

<img src="panel.png" alt="Moire panel" width="160" align="right">

Moire takes one stream of gates and splits it in two. Each gate goes to **A** or to **B** according to a step pattern, so A plays some of the notes and B plays the rest. Turn **PULSES** and notes are removed from A or put back, one at a time and always in the same order. Turn it back and you get the same notes back.

Moire only routes. It never makes new gates, never changes their length or voltage, and never cuts a held gate in half. A 3 V velocity gate comes out of A or B at 3 V.

Use it to thin a busy random rhythm into something sparser, to split a line between two voices that answer each other, or to pull an accent lane out of a sequence.

*The panel image is a render of the panel art, so the lights are only approximate.*

## Quick start

1. Patch a gate stream (a sequencer's gate, or a random gate source) into **GATE**.
2. Patch **A** to one voice's envelope and **B** to another's.
3. Sweep **PULSES**. With the default EUCLID pattern, 16 steps and 8 pulses, A gets every other gate and B gets the rest.

## Controls

### Jacks

| Jack | What it does |
|---|---|
| **A** (out) | Gates on the steps the pattern lets through. |
| **B** (out) | The gates A didn't get. In ACCENT mode, every gate. |
| **GATE** | The notes to route. Their voltage is passed on unchanged. |
| **CLOCK** | Optional. When patched, the pattern steps on CLOCK instead of on each gate (see *Gate mode and clock mode*). The arrow on the panel shows that GATE is normalled to CLOCK. |
| **RESET** | A rising edge restarts the pattern: the next step is step 1. |
| **FLIP** | While high, A and B trade places. |
| **PULSES** | CV added to the PULSES knob. |
| **PHASE** | CV added to Phase. It wraps, so a ramp rotates the pattern round and round. |

The outputs have dark centres; the inputs are all silver. The **A** and **B** pills above the outputs light with each gate, brighter for higher voltages.

Moire is polyphonic (up to 16 channels). A and B get as many channels as the input with the most channels. Each channel is masked as if it had its own Moire, all with the same knobs and switches, so a poly MIDI-CV gate gives each voice its own copy of the pattern. Each voice steps on its own notes, so with MIDI-CV in Rotate mode or with chords of different sizes the voices drift apart. To thin whole chords together, patch a mono clock into CLOCK: then every channel steps on the same clock. A mono cable (for example one RESET or CLOCK) applies to every channel; a poly cable applies channel by channel, so a 4-channel PULSES CV gives four channels four different densities. The step LEDs, the cycle LED and the tooltips show channel 1; the A and B pills light for any channel. A short press of the button resets every channel. A channel that appears (for example when you raise MIDI-CV's polyphony) starts from step 1 while the others carry on; press RESET to line them up.

### Knobs, switches, button

| Control | What it does |
|---|---|
| **PULSES** | How many steps send their gate to A. 0 = everything to B; all the way up = everything to A. With Shift on, the amber **STRIDE** knob is here instead. |
| **STEPS** | Pattern length, 1 to 16 steps. With Shift on, the amber **PHASE** knob is here instead. |
| **PATTERN** switch (left, dot icons) | How the pulses are spread over the steps: **Burst** (left), **Euclid** (middle), **Random** (right). |
| **ROUTE** switch (right, line icons) | **Accent** (left): A = pattern steps, B = every gate. **Split** (middle, default): A = pattern steps, B = the rest. **Swap** (right): the other way round. |
| **RESET / SHIFT** button | Short press: reset. Hold 2 s: Shift on or off (while on, the button blinks). |
| **LED grid** | The 16 steps, read left to right, top to bottom. Bright = goes to A, dim = goes to B, dark = beyond STEPS. The current step blinks. |

Hover over a knob to see the value Moire is actually using, CV included, for example "Pulses: 5 of 8" or "Phase: 2 of 8 steps".

## The three patterns

- **Burst**: the pulses are one unbroken run from step 1. Raising PULSES makes the run longer.
- **Euclid**: the pulses are spread as evenly as possible (3 in 8 gives the tresillo, x..x..x.). Changing PULSES can move existing hits; that's the nature of Euclidean rhythms.
- **Random**: Moire keeps a random ranking of the 16 steps. PULSES lets through the first *n* steps in that ranking. Raising PULSES only adds steps and lowering it only removes them, always in the same order, so a sweep is repeatable. The ranking stays until you re-roll it (see *Reset and re-roll*) and is saved with the patch.

Euclid always starts with a hit on step 1. For some pulse counts its rotation differs from other Euclidean modules (5 in 8 gives x.x.xx.x rather than x.xx.xx.); use PHASE to rotate it.

## Phase and Stride (Shift)

- **Phase** rotates the pattern around the steps. The PHASE knob's full range is one full rotation.
- **Stride** changes the order the steps are played in. Stride 1 is the normal order. Stride 3 plays steps 1, 4, 7, … and wraps so every step is still played once per cycle. The pattern's density and length don't change, only the order. Stride is taken modulo STEPS, so some values act the same; the STRIDE tooltip says so ("Stride: 9 (acts as 1 at 8 steps)").

To set them, hold the button for 2 s (or tick **Shift** in the right-click menu). The button blinks, and amber **STRIDE** and **PHASE** knobs take the places of PULSES and STEPS. Turn them, then hold the button 2 s again to go back. A short press still resets while Shift is on.

Each of the four knobs keeps its own value, so nothing jumps when you switch. They work like any Rack knob: double-click for the default, right-click to type a value (Phase in steps), undo, presets. Shift is always off when a patch opens.

To MIDI-map STRIDE or PHASE, turn Shift on first, because a hidden knob can't be clicked. The mapping keeps working when Shift is off.

## Gate mode and clock mode

- **Gate mode** (CLOCK unpatched): each gate is one step. Rests don't count.
- **Clock mode** (CLOCK patched): each clock is one step, rests included, so the pattern stays locked to the bar. Gates on GATE are routed by the current step. In clock mode A and B are 1 ms later than GATE, so that a clock and a gate that arrive together are always handled clock first. Right-click → **Clock/gate alignment** sets this window: **Off** (no delay; use it when CLOCK and GATE come from the same module), **1 ms** (default) or **2 ms (hardware)**.
- **Clock only** (CLOCK patched, GATE unpatched): the clock pulses themselves are routed, and Moire becomes a gate generator: pattern steps on A, the rest on B.

Gates are detected from 0.4 V, so quiet velocity notes still count in gate mode. Notes below 0.4 V don't step the pattern, but they still pass to whichever output is selected. If your quiet notes must step the pattern, use clock mode.

Legato sources (MIDI-CV with the gate held across tied notes) give no new gate edge, so they don't step the pattern in gate mode. Use CLOCK for those.

## Reset and re-roll

- **RESET** jack or a short press: the next step is step 1. The cycle LED in the button flashes on step 1.
- A reset that arrives up to 2 ms after a clock or gate counts for that step, which becomes step 1. This keeps Moire in time when the reset comes through a longer cable chain than the clock.
- **Reset never changes the Random pattern**, so you can reset every bar and keep it.
- To get a new Random pattern: right-click → **Re-roll random pattern**, or **Randomize** the module.
- If you'd rather have every reset re-roll in Random mode, tick **Reset also re-rolls (Random)** in the right-click menu.

RESET and FLIP fire at 1 V and release below 0.1 V, the usual VCV trigger levels.

## CV

PULSES and PHASE CV are added to the knob. No attenuators. By default 10 V covers the whole range, so both bipolar and unipolar sources work without scaling.

- **PULSES**: a ±5 V LFO with the knob at noon sweeps from 0 to the maximum. A 0–10 V source with the knob fully left does the same. The result stops at 0 and at the maximum.
- **PHASE**: 10 V is one full rotation, and it wraps. A ±5 V saw or a 0–10 V ramp rotates the pattern exactly once per cycle.

**Stepped CV** (right-click menu, separately for each jack): 1 semitone (1/12 V) is one pulse or one step of rotation. Patch a quantized sequencer or a keyboard and each note picks an exact value: C adds 0, D adds 2, E an octave up adds 16. The knob is rounded to a whole count first and the CV adds to it, so the knob's fine position never shifts where the notes land. Pulses still stop at 0 and at the maximum; Phase wraps.

A broken signal (NaN or infinity) on either jack reads as 0 V.

## Right-click menu

| Item | What it does |
|---|---|
| **Shift (knobs show Stride and Phase)** | Turns Shift on or off. No reset. |
| **Re-roll random pattern** | New random ranking for the Random pattern. |
| **Reset also re-rolls (Random)** | Off by default. When on, each reset in Random mode also re-rolls. |
| **Pulses range** | **0–16 (absolute)**, the default: PULSES counts 0 to 16, capped at STEPS. With 4 steps, everything above about a quarter of the knob gives 4 pulses. **0–Steps (relative)**: the whole knob and CV range spans 0 to STEPS, so short patterns get the whole knob. |
| **Clock/gate alignment** | How much GATE is delayed in clock mode so that a clock just after a gate is handled first: **Off**, **1 ms** (default), **2 ms (hardware)**. |
| **Pulses CV** | **Continuous (10 V = full range)**, the default, or **Stepped (1 semitone per pulse)**. See [CV](#cv). |
| **Phase CV** | **Continuous (10 V = one rotation)**, the default, or **Stepped (1 semitone per step)**. See [CV](#cv). |

Initialize sets the knobs, switches and menu options back to default and makes a new random ranking. Randomize moves all four knobs (Stride and Phase too) and the switches, and re-rolls the ranking.

Bypass sends GATE straight to A (or CLOCK, when GATE is unpatched); B is silent.

## Patch ideas

1. **Thin a random stream.** A random gate source (Bernoulli gate, chaos) into GATE, A to a voice. Random pattern, 16 steps. Sweep PULSES slowly: notes drop out one at a time and come back in the same order.
2. **Call and response.** A to one voice, B to another. SPLIT. Every gate plays on exactly one of the two voices. Patch a slow square into FLIP to swap the parts every few bars.
3. **Accent lane.** ACCENT mode. B to the main envelope (every note), A to a second envelope that opens a filter or adds a layer, so pattern steps are accented. Euclid with 3 or 5 pulses in 8 works well.
4. **Locked to the bar.** Sequencer gate into GATE and its clock into CLOCK, RESET from the clock module's reset. Moire now counts rests too, so the pattern stays on the beat whatever the sequencer plays.
5. **Gate generator.** Clock into CLOCK, GATE unpatched. A and B are two complementary rhythms from one clock. A slow ramp into PHASE makes them rotate.
6. **One gate, four densities.** A clock into GATE, and four different voltages merged into one poly cable (Fundamental 8VERT into Merge) into PULSES CV. A now has four channels, each a different thinning of the same clock: feed it to four drum voices through a Split.

## More detail

- [SPEC.md](SPEC.md): the exact behaviour, for checking edge cases.
- [ACCEPTANCE.md](ACCEPTANCE.md): a test patch and a checklist that walks through every feature.
