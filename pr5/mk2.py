import json
mods, cables = [], []
def mod(plugin, model, ver, x, params=None, data=None):
    m = {"id": len(mods)+1, "plugin": plugin, "model": model, "version": ver,
         "params": [{"id": k, "value": v} for k, v in (params or {}).items()], "pos": [x, 0]}
    if data is not None: m["data"] = data
    mods.append(m); return m["id"]
def cable(o, oi, i, ii, c="#f3d03f"):
    cables.append({"id": len(cables)+1, "outputModuleId": o, "outputId": oi, "inputModuleId": i, "inputId": ii, "color": c})
F, FV, M, MV = "Fundamental", "2.6.4", "DormantAudio", "2.0.0"
GATE, PUL, PHS, A = 0, 4, 5, 0
# Fundamental LFO params: OFFSET 0 (1 = unipolar), INVERT 1, FREQ 2 (log2 Hz); outputs SIN 0 TRI 1 SAW 2 SQR 3
clk = mod(F, "LFO", FV, 0, {2: 4.0})                    # 16 Hz clock
l1 = mod(F, "LFO", FV, 9, {0: 1.0, 2: -4.0})            # 0-10 V saw, 1/16 Hz (16 s period)
mp = mod(M, "Moire", MV, 18, {0: 0.0, 1: 1.0, 6: 0.0})  # PULSES fully left, STEPS 16
l2 = mod(F, "LFO", FV, 23, {0: 0.0, 2: -4.0})           # +-5 V saw, 1/16 Hz
mq = mod(M, "Moire", MV, 32, {0: 0.25, 1: 1.0, 6: 0.0}) # PULSES 4, PHASE stored 0
sc = mod(F, "Scope", FV, 37)
cable(clk, 3, mp, GATE); cable(clk, 3, mq, GATE)
cable(l1, 2, mp, PUL, "#0986ad"); cable(l2, 2, mq, PHS, "#c91847")
cable(l1, 2, sc, 0, "#0986ad"); cable(mp, A, sc, 1, "#0c8e15")
json.dump({"version": "2.6.6", "zoom": 1.0, "gridOffset": [0, 0], "modules": mods, "cables": cables},
          open("pr5-lfo-sweep.vcv", "w"), indent=1)
