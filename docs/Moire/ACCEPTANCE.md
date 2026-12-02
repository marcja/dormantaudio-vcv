# Moire acceptance in Rack (SPEC §11)

Patch: `test/Moire/moire-acceptance.vcv` (regenerate with `python3 test/Moire/make_acceptance_patch.py`). Apart from Moire it uses only VCV's own free modules: Core and Fundamental. Open it with **File → Open**, then pick an output device on the AUDIO module.

What's in it:

| Row | Chain | Tests |
|---|---|---|
| Top | LFO (8 Hz square) → random gates on 60% of clocks (Random draws a value on each clock's fall, Compare tests it against 4 V, Logic ANDs that with the clock) → **Moire 1** GATE. A → envelope → saw voice, B → envelope → square voice a fifth up. Scope 1: A (top), B (bottom). | 1, 2, 5 (gate mode, audible) |
| Middle | LFO → SEQ3 clock. SEQ3 levels (8, 5, **0.3**, 7, 3, **0.3**, 9, 6 V) × its gates (steps 4 and 7 off) → VCA → **Moire 2** GATE; the same LFO → Moire 2 CLOCK. Scope 2: A and B. Scope 3: incoming gates and A. | 3, 4 (clock mode, velocity, quiet notes) |
| Bottom | 8VERT (0, 2.5, 5, 7.5 V) → Merge → 4-channel cable → **Moire 3** PULSES CV; the 8 Hz LFO square → Moire 3 GATE (mono). PULSES knob at 0, PATTERN Burst. Scope 4: A, all four channels. | 8 (polyphony) |

Mark each check ✅ or ❌, with a note for anything that fails.

## 1. Thinning a random stream (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 1.1 | PATTERN: EUCLID (middle icon), STEPS fully right (16). Sweep PULSES slowly from left to right and back. | Notes on the saw voice join one at a time as PULSES rises and leave in reverse; the square voice gets exactly the rest. Sweeping back gives the same pattern back. | |
| 1.2 | Same, in PATTERN: BURST (left icon). | The passing steps are one unbroken run that grows from step 1. | |
| 1.3 | Same, in PATTERN: RANDOM (right icon). | Nested: raising PULSES only ever adds steps, never swaps them. | |
| 1.4 | Watch the LED grid during 1.1–1.3. | Bright = goes to A, dim = goes to B, dark = beyond STEPS, the current step blinks. | |
| 1.5 | PULSES fully left, then fully right. | Fully left: everything on B. Fully right: everything on A (§10). | |
| 1.6 | STEPS fully left (1 step). | Everything on one output; Phase and Stride do nothing (§10). | |

## 2. Two voices and the accent lane (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 2.1 | ROUTE: SPLIT (middle icon). | Saw and square voices never sound together; together they play every gate. | |
| 2.2 | ROUTE: ACCENT (left icon). | The square voice plays every gate; the saw voice doubles only the pattern steps (accents). | |
| 2.3 | ROUTE: SWAP (right icon). | The two voices swap parts compared with 2.1. | |
| 2.4 | Patch any gate or LFO square into FLIP. | While FLIP is high, the routing flips; with ROUTE on SWAP, a high FLIP jack flips it back. | |
| 2.5 | Watch the A/B pills. | Each pill flashes with its output's gates. | |

## 3. Clock mode with quiet notes (Moire 2)

| # | Do | Expect | Result |
|---|---|---|---|
| 3.1 | Watch Scope 3. | The incoming gates include two very low (0.3 V) notes per bar. | |
| 3.2 | Watch Moire 2's LED grid. | It steps once per clock tick (8 Hz), even on steps with no gate. | |
| 3.3 | Watch Scope 2 at the 0.3 V notes. | Each quiet note appears on exactly one of A or B, following the current route; it never steps the pattern. | |
| 3.4 | Change PULSES on Moire 2 while it runs. | Routing changes take effect between gates; a held gate never jumps from A to B mid-note (latch, §5.1). | |

## 4. Velocity gates (Moire 2)

| # | Do | Expect | Result |
|---|---|---|---|
| 4.1 | Compare Scope 3 (input) with Scope 2 (outputs). | A and B show the same voltages as the input: 8, 5, 7, 3, 9, 6 V and 0.3 V, never boosted or clipped. | |
| 4.2 | Unpatch Moire 2's CLOCK (gate mode). | The 0.3 V notes no longer step the pattern but still pass to the current output (§4.1). | |
| 4.3 | Re-patch CLOCK, then unpatch Moire 2's GATE (clock only). | Moire 2 becomes a gate generator: each clock pulse goes to A on pattern steps and B on the rest, matching the LED grid. ROUTE ACCENT: B gets every pulse; SWAP: A and B swap; a high FLIP jack flips it (§4.4). | |

## 5. A five-minute performance (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 5.1 | Short-press RESET, in each PATTERN. | On release, the next gate starts the pattern at step 1. The pattern itself never changes, in RANDOM too. | |
| 5.1a | RANDOM: right-click → **Re-roll random pattern**. | A new random pattern; PULSES still adds and removes steps in a fixed order. | |
| 5.1b | RANDOM: right-click → tick **Reset also re-rolls (Random)**, then short-press RESET. | Each reset now also re-rolls. Untick it again afterwards. | |
| 5.2 | Hold RESET for 2 s. | At 2 s, while still held, Shift turns on: the button blinks and amber STRIDE and PHASE knobs replace PULSES and STEPS. Releasing doesn't reset. | |
| 5.3 | While Shift is on: turn PHASE, then STRIDE. | PHASE rotates the pattern; STRIDE changes the playing order. The tooltips show "Phase: n of S steps" and "Stride: n". Right-click PHASE → type 2: the pattern is rotated by exactly 2 steps. | |
| 5.4 | Short-press RESET while Shift is on. | A reset (next gate is step 1); Shift stays on. | |
| 5.5 | Hold RESET 2 s again. | Shift turns off, with no reset. PULSES and STEPS are back, still at their own values (no jump, no catch-up). | |
| 5.6 | Drag a knob with the keyboard Shift key held. | Rack's fine adjustment, nothing else: Moire has no keyboard Shift. Ctrl+Z undoes a STRIDE or PHASE change. | |
| 5.7 | Patch the LFO square into RESET or PHASE / PULSES CV. | Resets on each rise; CV moves Phase (wrapping) or Pulses (clamped). | |
| 5.7a | Right-click → **Shift** on, turn PHASE, then **Shift** off. | Same as 5.2 and 5.5, with no reset. | |
| 5.7b | STEPS at 4. Right-click → **Pulses range → 0–Steps (relative)**, then sweep PULSES. | The whole knob sweep now covers 0–4 pulses (in absolute mode, everything above about a quarter is 4). The tooltip says "Pulses: n of 4". | |
| 5.7c | PULSES fully left, PHASE stored at 0. Patch a 0–10 V saw LFO into PULSES CV, then a ±5 V saw LFO into PHASE CV. | PULSES climbs from 0 to 16 once per LFO cycle, without sitting at 16 for most of it. PHASE rotates the pattern exactly once per LFO cycle. | |
| 5.7d | Right-click → **Pulses CV → Stepped** and **Phase CV → Stepped**. PULSES fully left. Patch a quantized sequencer playing C, D, E, G into PULSES CV. | The tooltip shows Pulses 0, 2, 4, 7 on the four notes. The same notes into PHASE CV rotate by 0, 2, 4, 7 steps (mod STEPS). | |
| 5.8 | Turn Shift on, save the patch, close Rack, reopen it. | Same pattern (RANDOM ranking kept), same PULSES, STEPS, Phase, Stride and menu options. Shift is off. The pattern restarts at step 1. | |
| 5.9 | Right-click Moire → Initialize, then Randomize. | Initialize: default knobs (Stride 1, Phase 0), Shift off, new ranking, menu options back to default, A/B pills and cycle LED dark at once (no fade). Randomize: all four knobs and the switches jump, and RANDOM gets a new ranking. | |

## 6. Late reset (Moire 2, clock mode)

| # | Do | Expect | Result |
|---|---|---|---|
| 6.1 | Patch SEQ3's **Step 1** output (high while SEQ3 is on step 1, so once every 8 clocks) through a Fundamental 8VERT (row 1 at 1.0) into Moire 2 RESET. Each cable adds one sample, so the reset now arrives a sample or two after the clock it belongs to. | Every 8 clocks the pattern starts again on step 1: the cycle LED flashes on that clock and the first lit LED blinks. Before this fix it restarted one step late. | |
| 6.2 | Patch RESET from a 0–10 V slow sine instead (a second Fundamental LFO at about 0.5 Hz, Offset unipolar, SIN output). | It fires once per cycle on the way up through 1 V, never on small wiggles near 0.4 V. | |

## 7. Clock/gate alignment and bypass (Moire 2)

| # | Do | Expect | Result |
|---|---|---|---|
| 7.1 | Scope 3: compare GATE with A at the default setting (right-click → **Clock/gate alignment → 1 ms**). | A is 1 ms later than GATE. | |
| 7.2 | Set it to **Off**, then **2 ms (hardware)**. | Off: no delay, and routing still follows the clock. 2 ms: A is 2 ms late. Each setting is kept after save and reload. | |
| 7.3 | With Moire 2 in gate mode (CLOCK unpatched) and a long gate held, patch CLOCK. | The held gate is not cut or doubled on A or B. | |
| 7.4 | Bypass Moire 1 (Ctrl+E). | Every gate comes out of A; B is silent. | |
| 7.5 | Bypass Moire 2 with GATE unpatched (clock only). | The clock comes out of A; B is silent. | |
| 7.6 | Hover over the step LEDs, the pills and the button. | Tooltips (Rack adds " light" and the brightness): "Step n light", "A output light", "B output light", "Cycle start / Shift light". At the button's edge, outside its light: "Reset (hold 2 s: Shift on/off)". The lit pills glow with a rounded halo. | |
| 7.7 | Right-click the PATTERN and ROUTE switches. | The menu lists the positions left to right, in panel order (Burst, Euclid, Random; Accent, Split, Swap), and clicking the switch steps left → centre → right. | |

## 8. Polyphony (Moire 3, and a MIDI keyboard)

| # | Do | Expect | Result |
|---|---|---|---|
| 8.1 | Look at Scope 4, and hover over Moire 3's A output. | A has 4 channels. Channel 1 is silent (0 pulses); channels 2, 3 and 4 play the first 4, 8 and 12 of every 16 clocks. | |
| 8.2 | Hover over Moire 3's PULSES knob. | "Pulses: 0 of 16 (channel 1)". The step LEDs are all dim (channel 1 has no pulses). | |
| 8.3 | Unpatch the PULSES CV cable. | A and B drop to 1 channel (0 pulses, so A is silent). Patch it back: channel 1 carries on where it was; channels 2 to 4 start again from step 1. | |
| 8.4 | Patch Core MIDI-CV (polyphony 4, Reset mode) GATE → Moire 1 GATE in place of the random gates, A → a poly ADSR → a poly VCO's VCA (or use Fundamental's ADSR, VCO and VCA, which are polyphonic). Press RESET once, so all channels start together. Play the same 3-note chord repeatedly. | Each chord either sounds in full or not at all, following the pattern (every voice steps on every chord). | |
| 8.5 | Press the RESET button on Moire 3. | Every channel restarts from step 1. | |
| 8.5a | Patch a mono trigger (a second Fundamental LFO, square, FREQ 0.37 Hz) into Moire 3 RESET. Not 0.5 Hz: one cycle is 16 clocks at 8 Hz = 2 s, so a 0.5 Hz reset would line up with the cycle and hide a broken reset. To see it, take channel 2 out with a Split and scope it against the LFO square (TIME about 8 s). | Every channel restarts from step 1 on each trigger: every rising edge of the LFO is followed at once by channel 2's 4 pulses. The only other run of 4 comes 2 s after a reset, where the cycle wraps. | |
| 8.5b | Instead, patch a poly RESET where only channel 3 fires (Merge with the trigger on input 3 only). Set PATTERN to Random and tick **Reset also re-rolls (Random)**. | Only channel 3 restarts; the others keep their position, but all channels' Random patterns change together on each trigger (one shared ranking): watch channels 2 and 4 on Scope 4. | |
| 8.6 | Bypass Moire 3 (Ctrl+E). | A carries the GATE cable's channels (1 here: bypass copies GATE, not the widest input); B is silent. | |
