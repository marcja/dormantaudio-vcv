// Moire engine: pure and Rack-independent (docs/Moire/SPEC.md §3–§7). Checked against the original prototype by test/Moire/golden.txt.
// No allocation, no Rack includes, safe to call from the audio thread.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace moire {

constexpr int MAX_LEN = 16;

enum Pattern : uint8_t { BURST = 0, EUCLID = 1, RANDOM = 2 };

using Steps = std::array<bool, MAX_LEN>;   // only [0, S) is meaningful
using Rank = std::array<uint8_t, MAX_LEN>; // rank[k] = step with priority k (k = 0 passes first)

// Total: NaN maps to 0 and ±Inf to an end (clamp01) or to 0 (wrap01), so no non-finite value reaches an int cast.
inline float clamp01(float x) { return x > 0.f ? (x < 1.f ? x : 1.f) : 0.f; }
inline float wrap01(float x) {
	if (!std::isfinite(x)) return 0.f;
	float f = x - std::floor(x);
	return f < 1.f ? f : 0.f;
}
inline float finiteOr0(float v) { return std::isfinite(v) ? v : 0.f; } // Rack doesn't sanitise voltages

// ---- control mapping: knob positions are 0..1, CV in volts (§7) ----
// CV scale for PULSES CV and PHASE CV (context menu in VCV). Continuous: 10 V = the full range, so a ±5 V LFO around the
// knob or a 0–10 V source from the knob at 0 covers it once. Stepped: 1 semitone (1/12 V) = one pulse or step.
enum CvScale : uint8_t { CV_CONTINUOUS = 0, CV_STEPPED = 1 };
constexpr float CV_FULL = 10.f;
constexpr float CV_PER_STEP = 1.f / 12.f;
// Whole semitones in `cv`, limited to ±lim so the int cast is always defined.
inline int semitones(float cv, int lim) {
	float s = std::round(finiteOr0(cv) / CV_PER_STEP);
	return (int)(s < -lim ? -lim : s > lim ? lim : s);
}

inline int stepsFrom(float norm) { return 1 + (int)std::round(clamp01(norm) * (MAX_LEN - 1)); }
inline int strideFrom(float norm) { return 1 + (int)std::round(clamp01(norm) * (MAX_LEN - 1)); }
// Absolute count 0..16, clamped to S, in every pattern (§3). With `relative` (context-menu option), the full
// knob and CV range spans 0..S instead, so there is no dead zone at short lengths.
// Stepped CV: the knob is rounded on its own, then whole semitones are added, so the CV boundaries don't move
// with the knob's fine position.
inline int pulsesFrom(float norm, float cv, int S, bool relative = false, CvScale scale = CV_CONTINUOUS) {
	int range = relative ? S : MAX_LEN, p;
	if (scale == CV_STEPPED) {
		p = (int)std::round(clamp01(norm) * range) + semitones(cv, MAX_LEN);
		p = p < 0 ? 0 : p > range ? range : p;
	} else {
		p = (int)std::round(clamp01(norm + finiteOr0(cv) / CV_FULL) * range);
	}
	return p < S ? p : S;
}
// Phase is a fraction of a cycle; φ = ⌊f·S⌋. CV wraps (§3, §7): continuous 10 V = one rotation, stepped
// 1 semitone = one step.
inline int phaseFrom(float frac, float cv, int S, CvScale scale = CV_CONTINUOUS) {
	if (scale == CV_STEPPED) {
		int base = (int)std::floor(wrap01(frac) * S) % S;
		int s = semitones(cv, 1 << 20) % S;
		return ((base + s) % S + S) % S;
	}
	return (int)std::floor(wrap01(frac + finiteOr0(cv) / CV_FULL) * S) % S;
}

// Fisher–Yates over steps 0..15. `rng()` returns a float in [0, 1).
template <class Rng>
Rank newRank(Rng&& rng) {
	Rank r;
	for (int i = 0; i < MAX_LEN; i++) r[i] = (uint8_t)i;
	for (int i = MAX_LEN - 1; i > 0; i--) {
		int j = (int)(rng() * (i + 1));
		if (j > i) j = i; // guard against rng() == 1.0
		uint8_t t = r[i]; r[i] = r[j]; r[j] = t;
	}
	return r;
}

// Is r a permutation of 0..15? Used to check a ranking loaded from a patch file.
inline bool isRank(const Rank& r) {
	bool seen[MAX_LEN] = {};
	for (uint8_t v : r) {
		if (v >= MAX_LEN || seen[v]) return false;
		seen[v] = true;
	}
	return true;
}

// ---- pattern model (§3) ----
inline Steps basePattern(Pattern algo, int S, int P, const Rank& rank) {
	Steps out{};
	if (algo == BURST) {
		for (int i = 0; i < P && i < S; i++) out[i] = true;
	} else if (algo == EUCLID) {
		for (int i = 0; i < S; i++) out[i] = P > 0 && (i * P) % S < P;
	} else { // RANDOM, nested: the first P ranked steps among 0..S-1
		int n = 0;
		for (int k = 0; k < MAX_LEN && n < P; k++)
			if (rank[k] < S) { out[rank[k]] = true; n++; }
	}
	return out;
}

inline Steps pattern(Pattern algo, int S, int P, int phase, const Rank& rank) {
	Steps b = basePattern(algo, S, P, rank), out{};
	for (int i = 0; i < S; i++) out[i] = b[((i - phase) % S + S) % S];
	return out;
}

inline int gcd(int a, int b) { return b ? gcd(b, a % b) : a; } // gcd(0, S) = S

// Stride as it acts at length S: n = N mod S, and n = 0 plays the normal order like N = 1 (§3). For the tooltip.
inline int effectiveStride(int stride, int S) { int n = stride % S; return n == 0 ? 1 : n; }

// Stride with carry: cycle position k visits step (k·n + ⌊k·g/S⌋) mod S, n = N mod S, g = gcd(n, S).
inline int visit(int k, int stride, int S) {
	int n = stride % S, g = gcd(n, S);
	return (k * n + k * g / S) % S;
}

// ---- stepping and routing (§4–§6) ----

enum Route : uint8_t { ROUTE_SPLIT = 0, ROUTE_ACCENT = 1, ROUTE_SWAP = 2 }; // panel order is Accent, Split, Swap (Moire.cpp routeFrom)

// Resolved parameters for one moment: knobs + CV already mapped.
struct Params {
	Pattern pattern = EUCLID;
	int S = 16, P = 8, phase = 0, stride = 1;
	bool swap = false; // pass/drop sense flipped: ROUTE = Swap xor FLIP jack high (§5.2)
};

// FLIP high turns Split into Swap and back; in Accent it flips which subset A gets.
inline bool swapFor(Route out, bool invJackHigh) { return (out == ROUTE_SWAP) != invJackHigh; }

struct Gates { bool a, b; };
// Which outputs carry the GATE voltage. routeA = "this gate goes to A" (swap already applied).
inline Gates outputs(bool routeA, Route out) {
	return out == ROUTE_ACCENT ? Gates{routeA, true} : Gates{routeA, !routeA};
}

// A reset this soon after a step event belongs to that step (late through a cable chain, SPEC §6.1).
constexpr float LATE_RESET = 0.002f; // seconds

struct Engine {
	Rank rank = []{ Rank r; for (int i = 0; i < MAX_LEN; i++) r[i] = (uint8_t)i; return r; }();
	int k = -1;              // cycle position; -1 = no step played yet
	int step = -1;           // physical step played at k
	bool resetArmed = true;  // power-on: first step event is cycle position 0 (§10)
	bool gateHigh = false;   // a detected gate is held, so routing is latched (§5.1)
	bool routeA = false;     // current routing; starts on B like the prototype
	float sinceStep = 1e9f;  // seconds since the last step event, for late resets

	// Would a gate on the current step go to A?
	bool target(const Params& p) const {
		Steps pat = pattern(p.pattern, p.S, p.P, p.phase, rank);
		bool pass = pat[(step < 0 ? 0 : step) % p.S];
		return pass != p.swap;
	}

	// Call once per sample (or block) with the elapsed time.
	void elapse(float dt) { if (sinceStep < 1e9f) sinceStep += dt; }

	// RST edge or button (§6.1). Normally arms, so the next step event is cycle position 0. A reset that arrives
	// within LATE_RESET after a step event is applied to that step instead: it becomes position 0 now. A held gate
	// keeps its routing (§5.1); the new step applies from its fall. Returns true for such a late reset.
	bool reset(const Params& p) {
		if (!resetArmed && k >= 0 && sinceStep <= LATE_RESET) {
			k = 0;
			step = visit(0, p.stride, p.S);
			settle(p);
			return true;
		}
		resetArmed = true;
		return false;
	}

	// New random ranking (§6.1). Separate from reset; Moire.cpp decides when.
	template <class Rng>
	void reroll(Rng&& rng) { rank = newRank(rng); }

	// A step event: GATE rise in gate mode, CLK rise in clock mode (§4.3).
	void stepEvent(const Params& p) {
		k = resetArmed ? 0 : ((k < 0 ? 0 : k) % p.S + 1) % p.S;
		resetArmed = false;
		sinceStep = 0.f;
		step = visit(k, p.stride, p.S);
		settle(p);
	}

	// Detected GATE rise. Gate mode steps first; then the decision is latched until the fall.
	void gateRise(const Params& p, bool clockMode) {
		if (!clockMode) stepEvent(p);
		routeA = target(p);
		gateHigh = true;
	}

	void gateFall(const Params& p) { gateHigh = false; routeA = target(p); }

	// Parameters may have changed: apply at once unless a gate is held (§5.1). Safe to call every sample.
	void settle(const Params& p) { if (!gateHigh) routeA = target(p); }
};

// Step LED brightness (§8): off beyond S, bright if the step's gates go to A (FLIP and SWAP included),
// dim if they go to B. Once a step has played, the current step blinks (blinkOn = phase of the blink).
static constexpr float LED_DIM = 0.28f;
inline float stepLight(int i, const Steps& pat, const Params& p, const Engine& e, bool blinkOn) {
	if (i >= p.S) return 0.f;
	if (!e.resetArmed && i == e.step) return blinkOn ? 1.f : 0.05f;
	return pat[i] != p.swap ? 1.f : LED_DIM;
}

// ---- controls: RESET/SHIFT button, Shift edits, catch-up (§6.2, §6.3) ----
// Knob values are physical positions 0..1. The stored values are what the module actually uses.
struct Controls {
	static constexpr float LATCH_TIME = 2.f;  // s held without turning -> Shift latches (VCV only)
	static constexpr float CATCH_WINDOW = 0.02f;

	// Stored values (persisted)
	float plsStored = 0.5f, stepsStored = 1.f; // primaries
	float phaseFrac = 0.f;                   // secondary of STEPS, wraps
	float strideNorm = 0.f;                  // secondary of PULSES, clamps; strideFrom(0) = 1
	bool catchPls = false, catchSteps = false; // knob must pass its stored value before it works again
	bool latched = false;

	// Transient
	bool primed = false;      // first process() only records knob positions
	float lastPls = 0.f, lastSteps = 0.f;
	bool down = false;        // physical button state last time
	bool held = false;        // button down as a Shift hold (not the press that exits or made a latch)
	bool exitPress = false;   // the current press exits a latched Shift: no reset on release
	bool moved = false;       // a knob was turned during this hold
	float holdTime = 0.f;

	bool shift(bool kbdShift) const { return held || latched || kbdShift; }

	// Latch or release Shift directly (context menu). Never resets.
	void setLatched(bool on) {
		latched = on;
		held = false;
		exitPress = down; // a press still in progress must not reset on release
	}

	// Make stored values follow the knobs (Initialize, Randomize, first use).
	void sync(float plsKnob, float stepsKnob) {
		plsStored = lastPls = plsKnob; stepsStored = lastSteps = stepsKnob;
		catchPls = catchSteps = false; primed = true;
	}

	// Call every sample (or block). Returns true when a reset should fire.
	bool process(float dt, bool buttonDown, bool kbdShift, float plsKnob, float stepsKnob) {
		bool reset = false;
		if (buttonDown && !down) {                    // press
			if (latched) { latched = false; exitPress = true; }
			else { held = true; moved = false; holdTime = 0.f; }
		} else if (!buttonDown && down) {             // release
			if (exitPress) exitPress = false;
			else if (held && !moved) reset = true;     // a plain short press resets, on release
			held = false;
		} else if (held) {                            // still held
			holdTime += dt;
			if (holdTime >= LATCH_TIME && !moved) { latched = true; held = false; } // release won't reset
		}
		down = buttonDown;

		if (!primed) { lastPls = plsKnob; lastSteps = stepsKnob; primed = true; }
		bool sh = shift(kbdShift);
		knob(plsKnob, lastPls, plsStored, catchPls, sh, [&](float d) { strideNorm = clamp01(strideNorm + d); });
		knob(stepsKnob, lastSteps, stepsStored, catchSteps, sh, [&](float d) { phaseFrac = wrap01(phaseFrac + d); });
		return reset;
	}

private:
	template <class Secondary>
	void knob(float now, float& last, float& stored, bool& catching, bool sh, Secondary&& secondary) {
		float d = now - last;
		if (d == 0.f) return;
		if (sh) {                         // Shift: move the secondary relatively; primary stays frozen
			secondary(d);
			catching = true;
			moved = true;
		} else if (catching) {            // catch-up: wait until the knob passes the stored value
			if ((last - stored) * (now - stored) <= 0.f || std::fabs(now - stored) < CATCH_WINDOW) {
				catching = false;
				stored = now;
			}
		} else {
			stored = now;
		}
		last = now;
	}
};

// ---- fixed 2 ms delay for GATE in clock mode (SPEC §4.2 implementation note) ----
struct DelayLine {
	static constexpr int MAX = 1600; // 2 ms at 768 kHz = 1536 samples
	std::array<float, MAX> buf{};
	int n = 96, pos = 0;
	void setSampleRate(float sr) {
		int m = (int)std::round(0.002f * sr);
		n = m < 1 ? 1 : m > MAX ? MAX : m;
		pos = 0;
		buf.fill(0.f);
	}
	// Feed every sample, whatever the mode, so the line is never stale.
	float process(float in) {
		float out = buf[pos];
		buf[pos] = in;
		pos = (pos + 1) % n;
		return out;
	}
};

} // namespace moire
