# Changelog

## 2.0.0 (unreleased)

- First release of the Dormant Audio plugin.
- New module: **Moire**, a 4HP gate masker / rhythmic switch.
  - Reset no longer re-rolls the Random pattern. Re-roll is in the context menu, and Randomize re-rolls too. A menu option, "Reset also re-rolls (Random)", brings the old behaviour back.
  - A reset that arrives up to 2 ms after a step now counts for that step, so a reset that comes through a longer cable chain than the clock no longer puts the pattern one step out.
  - Context-menu options: Shift on/off, and Pulses range (0–16 absolute, or 0–Steps relative).
  - The INVERT jack is now FLIP, and the Route switch's right position is Swap (B/A). The A and B outputs use Rack's dark-centre jack.
  - One name per control across the panel, tooltips and docs: Steps, Pattern (Burst / Euclid / Random), Route (Accent / Split / Swap), Clock, Reset, Flip, Pulses CV, Phase CV.
  - PULSES and PHASE CV: 10 V now covers the full range (was ±5 V), so a 0–10 V source no longer saturates PULSES and a ±5 V saw rotates PHASE once per cycle instead of twice. New context-menu options, Pulses CV and Phase CV, add a stepped mode (1 semitone per pulse or step) for sequencers.
  - Polyphonic: up to 16 channels, one pattern engine per channel with shared knobs and random ranking. A and B get as many channels as the widest input, so a poly PULSES or PHASE CV gives each channel its own density or rotation. The step LEDs and tooltips show channel 1; the A and B pills light for any channel. Bypass passes GATE's channels.
  - NaN or infinite voltages on PULSES or PHASE CV now read as 0 V instead of producing undefined behaviour.
  - RESET and FLIP use Rack's standard trigger thresholds (1 V on, 0.1 V off).
  - The Pulses tooltip shows when a Stride value acts like a smaller one at the current length.
  - User manual: docs/Moire/MANUAL.md. Added the "Clock modulator" tag.
  - Shift works like Befaco Iroi's: hold the button 2 s to turn Shift on or off; a short press always resets. While Shift is on, amber STRIDE and PHASE knobs replace PULSES and STEPS. Stride and Phase are ordinary parameters (undo, typed values, presets and MIDI-MAP work), so there is no catch-up any more. Shift is not saved, and the keyboard Shift key no longer does anything special, so Rack's fine-adjust drag works.
  - New context-menu setting, Clock/gate alignment: Off, 1 ms (default) or 2 ms. Clock mode used to delay GATE by a fixed 2 ms.
  - The PATTERN and ROUTE switches list their positions left to right in the right-click menu, as on the panel.
  - Bypass sends CLOCK to A when GATE is unpatched (gate generator), and GATE to A otherwise.
  - Lights have names in their tooltips, and the A/B pills glow with a pill-shaped halo.
  - Initialize turns the A/B pills and the cycle LED flash off at once instead of letting them fade.
  - Plugin is built as C++17. The panel art builds from Rack component art kept in tools/Moire/vendor/, and CI checks that the committed art matches it.
