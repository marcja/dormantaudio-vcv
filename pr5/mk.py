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
PUL, PHS = 4, 5
knobs = {0: 0.0, 1: 1.0, 6: 0.0}  # PULSES fully left, STEPS 16, PHASE 0
st = [0, 2, 4, 7]
va = mod(F, "8vert", FV, 0, {i: st[i % 4] / 120.0 for i in range(8)})   # 10 V * gain = semitones/12 V
s = []
for k in range(4):
    data = {"pulsesCv": 1, "phaseCv": 1} if k < 3 else None    # S4 stays Continuous: set Stepped from the menu
    s.append(mod(M, "Moire", MV, 10 + 5 * k, knobs, data))
for k in range(4):
    cable(va, k, s[k], PUL); cable(va, 4 + k, s[k], PHS, "#0986ad")
vb = mod(F, "8vert", FV, 32, {0: 0.5, 1: 1.0, 2: 0.25, 3: -0.25})       # 5 V, 10 V, 2.5 V, -2.5 V
c1 = mod(M, "Moire", MV, 42, knobs); c2 = mod(M, "Moire", MV, 47, knobs)
cable(vb, 0, c1, PUL); cable(vb, 2, c1, PHS, "#0986ad")
cable(vb, 1, c2, PUL); cable(vb, 3, c2, PHS, "#0986ad")
json.dump({"version": "2.6.6", "zoom": 1.0, "gridOffset": [0, 0], "modules": mods, "cables": cables},
          open("pr5-cv-test.vcv", "w"), indent=1)
