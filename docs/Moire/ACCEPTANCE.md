# Moire acceptance in Rack (SPEC §11)

Patch: `test/Moire/moire-acceptance.vcv` (regenerate with `python3 test/Moire/make_acceptance_patch.py`). It needs VCV Fundamental and Audible Instruments (both free) and Moire installed. Open it with **File → Open**, then pick an output device on the AUDIO module.

What's in it:

| Row | Chain | Tests |
|---|---|---|
| Top | LFO (8 Hz square) → Branches (60% heads) → **Moire 1** GATE. A → envelope → saw voice, B → envelope → square voice a fifth up. Scope 1: A (top), B (bottom). | 1, 2, 5 (gate mode, audible) |
| Bottom | LFO → SEQ3 clock. SEQ3 levels (8, 5, **0.3**, 7, 3, **0.3**, 9, 6 V) × its gates (steps 4 and 7 off) → VCA → **Moire 2** GATE; the same LFO → Moire 2 CLK. Scope 2: A and B. Scope 3: incoming gates and A. | 3, 4 (clock mode, velocity, quiet notes) |

Mark each check ✅ or ❌, with a note for anything that fails.

## 1. Thinning a random stream (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 1.1 | EUCLID (middle icon), STEPS fully right (16). Sweep PULSES slowly from left to right and back. | Notes on the saw voice join one at a time as PULSES rises and leave in reverse; the square voice gets exactly the rest. Sweeping back gives the same pattern back. | |
| 1.2 | Same, in BURST (left icon). | The passing steps are one unbroken run that grows from step 1. | |
| 1.3 | Same, in RANDOM (right icon). | Nested: raising PULSES only ever adds steps, never swaps them. | |
| 1.4 | Watch the LED grid during 1.1–1.3. | Bright = goes to A, dim = goes to B, dark = beyond STEPS, the current step blinks. | |
| 1.5 | PULSES fully left, then fully right. | Fully left: everything on B. Fully right: everything on A (§10). | |
| 1.6 | STEPS fully left (1 step). | Everything on one output; Phase and Stride do nothing (§10). | |

## 2. Two voices and the accent lane (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 2.1 | ROUTE: SPLIT (middle icon). | Saw and square voices never sound together; together they play every gate. | |
| 2.2 | ROUTE: ACCENT (left icon). | The square voice plays every gate; the saw voice doubles only the pattern steps (accents). | |
| 2.3 | ROUTE: INVERT (right icon). | The two voices swap parts compared with 2.1. | |
| 2.4 | Patch any gate or LFO square into INVERT. | While INVERT is high, the routing flips; with ROUTE on INVERT, a high INVERT jack flips it back. | |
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
| 4.2 | Unpatch Moire 2's CLK (gate mode). | The 0.3 V notes no longer step the pattern but still pass to the current output (§4.1). | |
| 4.3 | Re-patch CLK, then unpatch Moire 2's GATE (clock only). | Moire 2 becomes a gate generator: each clock pulse goes to A on pattern steps and B on the rest, matching the LED grid. ROUTE ACCENT: B gets every pulse; INVERT: A and B swap; a high INV jack flips it (§4.4). | |

## 5. A five-minute performance (Moire 1)

| # | Do | Expect | Result |
|---|---|---|---|
| 5.1 | Short-press RESET. | On release, the next gate starts the pattern at step 1. In RANDOM it also re-rolls the pattern; in BURST and EUCLID it doesn't. | |
| 5.2 | Hold RESET for 2 s. | The button blinks: Shift is latched. Releasing doesn't reset. | |
| 5.3 | While latched: turn STEPS, then PULSES. | STEPS moves Phase (the pattern rotates); PULSES moves Stride (the playing order jumps). The tooltips show "Phase n" and "Stride n". | |
| 5.4 | Press RESET again. | Shift ends, with no reset. | |
| 5.5 | Turn STEPS and PULSES a little. | Each does nothing until it passes its stored value (tooltip: "turn past stored value"), then takes over again. | |
| 5.6 | Hold the keyboard Shift key while dragging STEPS. | Same as 5.3, without latching. | |
| 5.7 | Patch the LFO square into RESET or PHASE / PULSES CV. | Resets on each rise; CV moves Phase (wrapping) or Pulses (clamped). | |
| 5.8 | Save the patch, close Rack, reopen it. | Same pattern (RANDOM ranking kept), same stored PULSES, STEPS, Phase, Stride, and a latched Shift stays latched. The pattern restarts at step 1. | |
| 5.9 | Right-click Moire → Initialize, then Randomize. | Initialize: default knobs, new ranking. Randomize: knobs jump and take effect at once, no catch-up. | |
