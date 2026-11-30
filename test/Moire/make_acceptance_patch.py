"""Writes test/Moire/moire-acceptance.vcv: the SPEC §11 test patch (see docs/Moire/ACCEPTANCE.md).

Uses only VCV Fundamental, Audible Instruments (Branches) and Core. Port and parameter numbers come from those
modules' sources (Fundamental 2.6, AudibleInstruments 2.0, Rack 2.6). Run: python3 test/Moire/make_acceptance_patch.py
"""
import json
from pathlib import Path

modules, cables = [], []


def mod(plugin, model, version, x, row, params=None, data=None):
    m = {"id": len(modules) + 1, "plugin": plugin, "model": model, "version": version,
         "params": [{"id": k, "value": v} for k, v in (params or {}).items()], "pos": [x, row]}
    if data is not None:
        m["data"] = data
    modules.append(m)
    return m["id"]


def cable(out_mod, out_id, in_mod, in_id, color):
    cables.append({"id": len(cables) + 1, "outputModuleId": out_mod, "outputId": out_id,
                   "inputModuleId": in_mod, "inputId": in_id, "color": color})


F, F_V = "Fundamental", "2.6.4"
M, M_V = "DormantAudio", "2.0.0"
# Moire ids: inputs GATE 0, CLK 1, RST 2, INV 3, PLS 4, PHS 5; outputs A 0, B 1
GATE, CLK, A, B = 0, 1, 0, 1
YELLOW, BLUE, RED, GREEN, PURPLE = "#f3d03f", "#0986ad", "#c91847", "#0c8e15", "#b74bb2"

# ---- row 0: gate mode, audible. Random gates (8 Hz clock, 60% chance) -> Moire 1 -> two voices ----
lfo = mod(F, "LFO", F_V, 0, 0, {2: 3.0})                     # FREQ = log2(Hz): 8 Hz, sixteenths at 120 BPM
branches = mod("AudibleInstruments", "Branches", "2.0.0", 10, 0, {0: 0.6})  # channel 1: 60% to A
moire1 = mod(M, "Moire", M_V, 17, 0)
vco_a = mod(F, "VCO", F_V, 22, 0, {2: 0.0})                  # FREQ in semitones from C4
vco_b = mod(F, "VCO", F_V, 32, 0, {2: 7.0})                  # a fifth up
adsr_a = mod(F, "ADSR", F_V, 42, 0, {0: 0.0, 1: 0.35, 2: 0.0, 3: 0.3})  # plucky: no sustain
adsr_b = mod(F, "ADSR", F_V, 52, 0, {0: 0.0, 1: 0.35, 2: 0.0, 3: 0.3})
vca = mod(F, "VCA", F_V, 62, 0)
mixer = mod(F, "VCMixer", F_V, 68, 0)
audio = mod("Core", "AudioInterface2", "2.6.6", 78, 0)
scope1 = mod(F, "Scope", F_V, 84, 0)

cable(lfo, 3, branches, 0, YELLOW)            # LFO SQR -> Branches IN1
cable(branches, 0, moire1, GATE, YELLOW)      # Branches OUT1A (random gates) -> Moire GATE
cable(moire1, A, adsr_a, 4, RED)              # A -> ADSR A gate
cable(moire1, B, adsr_b, 4, BLUE)             # B -> ADSR B gate
cable(vco_a, 2, vca, 2, GREEN)                # VCO A saw -> VCA IN1
cable(vco_b, 3, vca, 5, GREEN)                # VCO B square -> VCA IN2
cable(adsr_a, 0, vca, 1, RED)                 # envelope A -> VCA LIN1
cable(adsr_b, 0, vca, 4, BLUE)                # envelope B -> VCA LIN2
cable(vca, 0, mixer, 1, PURPLE)               # -> mixer ch 1
cable(vca, 1, mixer, 2, PURPLE)               # -> mixer ch 2
cable(mixer, 0, audio, 0, PURPLE)             # mix -> audio L
cable(mixer, 0, audio, 1, PURPLE)             # mix -> audio R
cable(moire1, A, scope1, 0, RED)              # scope: A on X (top), B on Y
cable(moire1, B, scope1, 1, BLUE)

# ---- row 1: clock mode, velocity-level gates with quiet notes. SEQ3 -> VCA -> Moire 2 GATE, LFO -> CLK ----
levels = [8.0, 5.0, 0.3, 7.0, 3.0, 0.3, 9.0, 6.0]            # volts; 0.3 V is a quiet note (below the 0.4 V threshold)
seq_params = {4 + i: v for i, v in enumerate(levels)}        # CV row 1 = CV_PARAMS + 8 * 0 + step
seq = mod(F, "SEQ3", F_V, 0, 1, seq_params, {"running": True, "gates": [1, 1, 1, 0, 1, 1, 0, 1], "clockPassthrough": True})
vca2 = mod(F, "VCA", F_V, 23, 1)
moire2 = mod(M, "Moire", M_V, 29, 1)
scope2 = mod(F, "Scope", F_V, 34, 1)
scope3 = mod(F, "Scope", F_V, 48, 1)

cable(lfo, 3, seq, 1, YELLOW)                 # LFO SQR -> SEQ3 CLOCK
cable(seq, 1, vca2, 2, GREEN)                 # SEQ3 CV row 1 (levels) -> VCA IN1
cable(seq, 0, vca2, 1, GREEN)                 # SEQ3 TRIG (gates) -> VCA LIN1: level x gate
cable(vca2, 0, moire2, GATE, YELLOW)          # velocity-level gates -> Moire 2 GATE
cable(lfo, 3, moire2, CLK, YELLOW)            # clock -> Moire 2 CLK (clock mode)
cable(moire2, A, scope2, 0, RED)              # scope 2: A and B levels
cable(moire2, B, scope2, 1, BLUE)
cable(vca2, 0, scope3, 0, YELLOW)             # scope 3: the incoming gates, and A for comparison
cable(moire2, A, scope3, 1, RED)

patch = {"version": "2.6.6", "zoom": 1.0, "gridOffset": [0, 0], "modules": modules, "cables": cables}
out = Path(__file__).resolve().parent / "moire-acceptance.vcv"
out.write_text(json.dumps(patch, indent=1))
print("wrote", out, len(modules), "modules,", len(cables), "cables")
