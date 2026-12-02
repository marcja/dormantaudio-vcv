# Moire — behavior spec

**Dormant Audio · 4HP Eurorack gate masker / rhythmic switch**

---

## 1. Purpose

Moire thins an existing note stream in a predictable, repeatable, playable way. One gate stream goes in and is split into two complementary streams. It **only routes**: it never creates, delays or reshapes gates. (With only CLOCK patched, the clock is the stream it routes, making Moire a gate generator, §4.4.) It is not a sequencer and not a logic module. Its core gesture is turning Pulses to remove or restore notes in a stable order.

## 2. Inputs and outputs

| Jack | Kind | Behavior |
|---|---|---|
| GATE | in | The note stream. Its voltage is passed to the outputs unchanged. |
| CLOCK | in | Normalled to GATE. When patched, steps advance on CLOCK instead (§4.2). With GATE unpatched, CLOCK is also the note stream (§4.4). |
| RESET | in | Rising edge = Reset (§6.1). |
| FLIP | in | Gate. While high, flips the A/B routing (§5.2). |
| PULSES CV | in | CV added to Pulses (§7). |
| PHASE CV | in | CV added to Phase, wraps (§7). |
| A | out | Gates that pass the mask. |
| B | out | Gates that are dropped. In ACCENT, B carries every gate (§5.2). |

The hardware jacks are mono; VCV is polyphonic (§2.1). GATE and CLOCK use low thresholds, 0.4 V on and 0.2 V off, so quiet velocity gates still count. RESET and FLIP use Rack's standard trigger thresholds, 1 V on and 0.1 V off, so slow or noisy CV doesn't fire them.

### 2.1 Polyphony (VCV)

The hardware is mono. In VCV every jack takes a poly cable, and A and B are polyphonic.

- **Channel count** C: the largest channel count of any patched input, at least 1 and at most 16. A and B both carry C channels. A mono GATE with a 4-channel PULSES CV gives four differently thinned copies of the one gate stream.
- **One engine per channel.** Each channel c has its own cycle position, step, latch, late-reset timer and clock/gate alignment delay, and behaves exactly like a mono Moire fed with channel c of each input. In gate mode channel c steps on its own GATE rises; in clock mode on its own CLOCK rises.
- **Inputs:** a mono cable applies to every channel; a poly cable applies channel by channel, and its missing channels read 0 V.
- **Shared by all channels:** the knobs, switches, button, Shift, context-menu options, and the one random ranking. The modes are shared too: clock mode (§4.2) and clock only (§4.4) depend on which jacks are patched, not on channels.
- **Button:** a short press resets every channel.
- **Re-roll:** the ranking is re-rolled at most once per sample (a menu re-roll and a reset re-roll in the same sample count once). With **Reset also re-rolls (Random)** on, any channel's reset re-rolls it for every channel (§6.1), so a poly RESET that resets only channel 3 also changes the Random pattern of the others.
- **A channel that appears** (C grows) starts from power-on state: reset armed, no gate held, empty alignment delay. Channel 1 and the other existing channels carry on, so the new channel can be out of step with them until the next reset. If its GATE, CLOCK or RESET is already high on the sample it appears, that counts as a rise (unlike patch load, where an input already high does not). A channel that disappears is cleared.
- **Display:** the step LEDs, the cycle LED and the knob tooltips show channel 1. The PULSES and PHASE tooltips add "(channel 1)" when C > 1 (STEPS and STRIDE are the same for every channel). The A and B pills show the highest voltage over all channels.
- Bypass: see §10.

## 3. Pattern model

- **Steps S**: 1–16 steps. (A longer-range switch is possible later and is out of scope.)
- **Pulses P**: an absolute count from 0 to 16, clamped to S, in **all** patterns. Shortening S packs the same pulses into fewer steps, so density rises. In VCV a context-menu option, **Pulses range: 0–Steps (relative)**, makes the knob and CV span 0..S instead, so there is no dead zone at short lengths. The default is absolute.
- **Base pattern** `base[i]`, for i in 0..S-1, by the 3-position PATTERN switch:
  - **Burst**: `base[i] = i < P`. Passed steps form one contiguous run.
  - **Euclid**: `base[i] = P > 0 && (i·P mod S) < P`. Not nested: changing P can move existing hits, and this is accepted as the character of Euclidean rhythms.
  - **Random**, nested: a stored ranking `rank` is a random permutation of steps 0..15. Among the steps < S, the first P in rank order pass. Raising P only adds steps and lowering P only removes them, always in the same order. Changing S keeps the ranking.
- **Phase φ**: 0..S-1. `pattern[i] = base[(i − φ) mod S]`. Phase is stored as a fraction f of a cycle (0 ≤ f < 1), and φ = ⌊f·S⌋. Changing S therefore rescales φ, and the PHASE CV range always covers one full rotation.
- **Stride N**: 1–16, applied as `n = N mod S`. **Carry** mode: cycle position k visits step `visit(k) = (k·n + ⌊k·g/S⌋) mod S`, where `g = gcd(n, S)` (and gcd(0, S) = S). Every step is visited exactly once per cycle, so Stride only reorders and density and cycle length never change. N = 1 is the normal order.
- Cycle position k runs 0..S-1. The step played is `visit(k)`. Its pass/drop value is `pattern[visit(k)]`.

## 4. Stepping

### 4.1 Gate mode (CLOCK unpatched)
- Each GATE rising edge, detected at about **0.4 V on and 0.2 V off** (hysteresis), is a step event: k advances, then the gate is routed by the new step.
- Gates that stay under the threshold (for example soft velocity notes) do not advance k. They pass through to whichever output is currently selected.

### 4.2 Clock mode (CLOCK patched)
- Each CLOCK rising edge is a step event. Pulses, Steps, Phase and Stride count clock ticks, including rests.
- Gates on GATE are routed by the current step. Several gates within one step all go the same way. Quiet gates are still routed correctly, because the clock drives the routing.
- If a CLOCK edge and a GATE edge arrive within the alignment window of each other, the CLOCK is processed first. The hardware window is 2 ms. In VCV it is a context-menu setting, **Clock/gate alignment**: Off, 1 ms (default) or 2 ms (hardware).
- To get reliable stepping with quiet velocity gates, patch a full-level clock into CLOCK. Output amplitude always comes from GATE.
- *Implementation note (VCV):* so that a CLOCK edge up to the alignment window after a GATE edge is still processed first, in clock mode only the GATE signal passes through a fixed delay of that length before routing, and CLOCK does not. A and B are therefore that much late in clock mode (1 ms by default). This is the one exception to "never delays" in §1. Gate mode has no delay. A variable wait was rejected because it would lose triggers shorter than the window. 1 ms is the window VCV's voltage standards use between RESET and CLOCK. **Off** gives sample-tight outputs, for patches where CLOCK and GATE come from the same module, and CLOCK is still processed first within a sample. When clock mode starts (a cable is patched), the delayed copy holds the current GATE level for one window, so an edge that was already seen undelayed is not seen twice.

### 4.3 Step event
- If a reset is armed: k = 0, clear the arm. Otherwise k = ((k mod S) + 1) mod S. A Steps change wraps k.
- Knob and CV changes take effect from the next step event. There is no quantizing to the cycle end.

### 4.4 Clock only (GATE unpatched)
- With CLOCK patched and GATE unpatched, the CLOCK signal is used as GATE, exactly as if the clock were patched into GATE: gate mode (§4.1) on the clock. Each clock pulse steps the pattern and is routed to A or B like any gate (§5), so Moire becomes a gate generator: pattern steps on A, the rest on B (ROUTE switch and FLIP apply as usual). Pulse width and voltage are the clock's. No alignment delay.

## 5. Routing

### 5.1 Latch
- The A/B decision is fixed at the gate's rising edge and held until it falls. A held gate is never split or cut short, whatever changes while it is high.
- While no gate is held, the routing follows the current step state at once, so the outputs act as a true switch for sub-threshold or continuous signals.
- Unified rule: on a step event or a parameter change, apply the new routing at once if GATE is low. Otherwise apply it when the gate falls.

### 5.2 ROUTE switch and FLIP jack
| ROUTE position | A carries | B carries |
|---|---|---|
| **ACCENT** (left) | gates on passing steps | **every gate** (a copy of GATE) |
| **SPLIT** (A/B; centre, default) | gates on passing steps | gates on dropped steps |
| **SWAP** (B/A; right) | gates on dropped steps | gates on passing steps |

- FLIP high flips the pass/drop sense: SPLIT ↔ SWAP. In ACCENT, A gets the complement subset, and B still carries every gate.
- Outputs copy the GATE voltage exactly, including variable-voltage (velocity) gates.

## 6. Reset, Shift, re-roll

### 6.1 Reset and re-roll
- RESET rising edge, or a short press of the button: **arm reset**, so the next step event is cycle position 0.
- **Late reset**: a reset that arrives within 2 ms *after* a step event belongs to that step. That step becomes cycle position 0 at once, and nothing is armed. This covers a reset that reaches Moire a few samples after the clock (in VCV every cable adds one sample). A gate already held keeps its routing (§5.1); the new step applies from its fall. The window is 2 ms whatever the Clock/gate alignment setting (§4.2).
- In VCV with poly cables, each channel resets on its own RESET channel (§2.1).
- Reset does **not** re-roll the random ranking, so a patch can reset every bar and keep the same RANDOM pattern.
- **Re-roll** (new random ranking) is separate. In VCV: the context-menu item **Re-roll random pattern**, and **Randomize**. The context-menu option **Reset also re-rolls (Random)**, off by default, restores the old coupling: in Random mode, each reset also re-rolls. Euclid and Burst are not affected by re-roll.
- Hardware re-roll gesture: open.

### 6.2 Button = Reset / Shift (hardware)
- Press and release without turning a knob: reset, fired **on release**.
- Hold and turn **Steps**: changes **Phase**. Hold and turn **Pulses**: changes **Stride**. Release afterwards: no reset.
- While Shift is held, the knob moves the secondary parameter relatively, and the primary value stays frozen.
- **Catch-up**: after a Shift edit, that knob's physical position no longer matches its stored primary value. The knob does nothing until it passes the stored value (or comes within about 2%), then it controls its primary value again. This applies to both knobs.

### 6.3 Shift in VCV (a mouse can't hold and turn at once)
VCV uses an on-panel Shift toggle, in the style of Befaco Iroi, instead of hold-and-turn and catch-up:
- **Short press** (under 2 s): reset, fired on release. This is the same whether Shift is on or off.
- **Long press** (2 s): toggles Shift, at the 2 s mark while the button is still held. The release does not reset.
- While Shift is on, the button blinks, and the PULSES and STEPS knobs are replaced by **STRIDE** and **PHASE** knobs in the same places, with amber caps. Each knob is its own parameter and always shows its own value, so nothing needs to catch up. Undo, double-click to default, typed values, presets and MIDI-MAP work as for any knob.
- STRIDE is a whole number 1–16. PHASE is a fraction of a cycle (§3); its value box shows and takes a step count at the current Steps.
- The context-menu item **Shift** turns Shift on and off, with no reset.
- Shift is not saved: a patch always opens with Shift off.
- There is no keyboard Shift: Rack's own Shift-drag (fine adjustment) works as usual.
- A hidden knob can't be clicked, so STRIDE and PHASE can only be MIDI-mapped while Shift is on. Mappings keep working while they are hidden.

## 7. CV

- PULSES CV and PHASE CV have no attenuators. The CV is added to the knob position.
- **Continuous** (default): 10 V = the full range. For PULSES CV that is 0..16 (0..S in relative mode, §3); for PHASE CV it is one rotation. A ±5 V LFO around the knob's centre, or a 0–10 V source from the knob at 0, covers the range exactly once.
- **Stepped** (VCV context menu, set separately for PULSES CV and PHASE CV): 1 semitone (1/12 V) = one pulse or one step. P = clamp(round(knob·R) + round(cv·12), 0, R), then clamped to S, where R is 16 (or S in relative mode). φ = (⌊f·S⌋ + round(cv·12)) mod S. The knob is rounded on its own, so the CV boundaries do not move with the knob's fine position.
- Pulses CV clamps at 0 and 16 (0 and S in relative mode, §3). Phase CV **wraps**, so a ramp rotates the pattern continuously.
- A non-finite voltage (NaN, ±Inf) reads as 0 V.
- Steps, Stride, PATTERN and ROUTE have no CV.

## 8. Panel (layout E, 4HP, 20 × 128.5 mm)

From top to bottom (components between the rails, about y = 11–117 mm):
1. **A, B outputs**. Backlit pill labels above them glow with each gate (brightness ∝ voltage). The output jacks have a dark centre (Rack's PJ301M-dark); the inputs are all silver.
2. GATE · CLOCK, with an arrow from GATE to CLOCK (the normalling)
3. RESET · FLIP
4. PULSES · PHASE (CV inputs; row pitch about 11.4 mm)
5. **4×4 step LEDs**, read left to right, top to bottom, at 3.2 mm pitch. Bright = passes to A, dim = dropped, off = beyond S, blinking = current step (which jumps under Stride). The LED is single-colour, so brightness is the only cue.
6. PATTERN switch (Burst / Euclid / Random, shown as icons) · ROUTE switch (Accent / Split / Swap, shown as icons)
7. PULSES knob (about 8.6 mm), Shift function STRIDE in grey under it. In VCV an amber STRIDE knob takes its place while Shift is on (§6.3).
8. STEPS knob (S; about 8.6 mm), Shift function PHASE in grey under it. In VCV an amber PHASE knob takes its place while Shift is on.
9. RESET / SHIFT button, with the **cycle LED** inside it (flashes at cycle position 0)
- Panel text: "MOIRE" at the top, "DORMANT AUDIO" at the bottom.

## 9. State and persistence

The random ranking and all switch and knob-derived values (S, P, φ, N) are saved: with the patch in VCV, and across power cycles in hardware. In VCV, Stride and Phase are ordinary parameters, so Rack saves them with the knobs. VCV also saves the five context-menu options (Pulses range, Reset also re-rolls, Clock/gate alignment, Pulses CV, Phase CV) and a data version. Shift is not saved in VCV (§6.3). The random ranking survives unless it is re-rolled.

## 10. Edge cases

- P = 0: everything goes to B (in SPLIT). P ≥ S: everything goes to A.
- S = 1: all A or all B. Phase and Stride have no effect.
- Power-on: reset armed, so the first step event is cycle position 0.
- PATTERN change: k is kept, and only the pattern changes.
- Bypass (VCV): GATE goes straight to A, or CLOCK when GATE is unpatched (the gate generator case); B is silent. Poly cables pass all their channels.

## 11. Acceptance tests

The step-by-step checklist and test patch are in [ACCEPTANCE.md](ACCEPTANCE.md).

1. Thin an irregular stream (Chaos-like random gates) with Pulses sweeps. The result is predictable and reversible in all three patterns.
2. A and B feed two voices: a stream and its complement. ACCENT gives an accent lane.
3. Clock mode: a steady clock ANDed with an irregular gate stream, with quiet notes routed correctly.
4. Velocity gates pass at full amplitude, and soft notes are still handled per §4.
5. Reset/re-roll, Phase, Stride, ROUTE and FLIP are all usable in a 5-minute performance without looking anything up.
