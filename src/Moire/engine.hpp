// Moire engine: pure and Rack-independent (docs/Moire/SPEC.md §3–§7). Checked against the original prototype by test/Moire/golden.txt.
// No allocation, no Rack includes, safe to call from the audio thread.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numeric>

// Engine preconditions are checked with assert() in the test build (make test defines ENGINE_ASSERTS) and cost
// nothing in the plugin, where the mapping functions already guarantee them.
// Not assert(), so NDEBUG can't silently turn them off.
#ifdef ENGINE_ASSERTS
#include <cstdio>
#include <cstdlib>
#define MOIRE_ASSERT(cond) \
	do { if (!(cond)) { std::fprintf(stderr, "%s:%d: MOIRE_ASSERT(%s) failed\n", __FILE__, __LINE__, #cond); std::abort(); } } while (0)
#else
#define MOIRE_ASSERT(cond) ((void)0)
#endif

namespace moire {

inline constexpr int MAX_LEN = 16;

enum class Pattern : std::uint8_t { BURST = 0, EUCLID = 1, RANDOM = 2 }; // PATTERN switch value, left to right

using Steps = std::array<bool, MAX_LEN>;   // only [0, S) is meaningful
using Rank = std::array<std::uint8_t, MAX_LEN>; // rank[k] = step with priority k (k = 0 passes first)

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
enum class CvScale : std::uint8_t { CONTINUOUS = 0, STEPPED = 1 }; // saved in patches as 0 / 1
inline constexpr float CV_FULL = 10.f;
inline constexpr float CV_PER_STEP = 1.f / 12.f;
// Whole semitones in `cv`, limited to ±lim so the int cast is always defined.
inline int semitones(float cv, int lim) {
	float s = std::round(finiteOr0(cv) / CV_PER_STEP);
	return static_cast<int>(s < -lim ? -lim : s > lim ? lim : s);
}

inline int stepsFrom(float norm) { return 1 + static_cast<int>(std::round(clamp01(norm) * (MAX_LEN - 1))); }
// Stride is its own knob in VCV, 1..16 (§6.3).
// Clamped before the cast, so any float (NaN, ±Inf, huge) is defined.
inline int strideFrom(float count) {
	float c = std::round(finiteOr0(count));
	return c < 1.f ? 1 : c > MAX_LEN ? MAX_LEN : static_cast<int>(c);
}
// Absolute count 0..16, clamped to S, in every pattern (§3). With `relative` (context-menu option), the full
// knob and CV range spans 0..S instead, so there is no dead zone at short lengths.
// Stepped CV: the knob is rounded on its own, then whole semitones are added, so the CV boundaries don't move
// with the knob's fine position.
inline int pulsesFrom(float norm, float cv, int S, bool relative = false, CvScale scale = CvScale::CONTINUOUS) {
	int range = relative ? S : MAX_LEN, p;
	if (scale == CvScale::STEPPED) {
		p = static_cast<int>(std::round(clamp01(norm) * range)) + semitones(cv, MAX_LEN);
		p = p < 0 ? 0 : p > range ? range : p;
	} else {
		p = static_cast<int>(std::round(clamp01(norm + finiteOr0(cv) / CV_FULL) * range));
	}
	return p < S ? p : S;
}
// Phase is a fraction of a cycle; φ = ⌊f·S⌋. CV wraps (§3, §7): continuous 10 V = one rotation, stepped
// 1 semitone = one step.
inline int phaseFrom(float frac, float cv, int S, CvScale scale = CvScale::CONTINUOUS) {
	if (scale == CvScale::STEPPED) {
		int base = static_cast<int>(std::floor(wrap01(frac) * S)) % S;
		int s = semitones(cv, 1 << 20) % S;
		return ((base + s) % S + S) % S;
	}
	return static_cast<int>(std::floor(wrap01(frac + finiteOr0(cv) / CV_FULL) * S)) % S;
}
// The PHASE knob (VCV) is a fraction 0..1. Full clockwise must be the last step, not wrap to 0 like full
// counter-clockwise, so the knob's own part stays just below 1. CV added in phaseFrom still wraps.
inline float phaseKnob(float knob) { return knob < 0.f ? 0.f : knob < 0.999999f ? knob : 0.999999f; }

// Fisher–Yates over steps 0..15. `rng()` returns a float in [0, 1).
template <class Rng>
Rank newRank(Rng&& rng) {
	Rank r;
	for (int i = 0; i < MAX_LEN; i++) r[i] = static_cast<std::uint8_t>(i);
	for (int i = MAX_LEN - 1; i > 0; i--) {
		int j = static_cast<int>(rng() * (i + 1));
		if (j > i) j = i; // guard against rng() == 1.0
		if (j < 0) j = 0; // and against an rng() below 0
		std::uint8_t t = r[i]; r[i] = r[j]; r[j] = t;
	}
	return r;
}

// Is r a permutation of 0..15? Used to check a ranking loaded from a patch file.
inline bool isRank(const Rank& r) {
	bool seen[MAX_LEN] = {};
	for (std::uint8_t v : r) {
		if (v >= MAX_LEN || seen[v]) return false;
		seen[v] = true;
	}
	return true;
}

// ---- pattern model (§3) ----
inline Steps basePattern(Pattern algo, int S, int P, const Rank& rank) {
	MOIRE_ASSERT(S >= 1 && S <= MAX_LEN && P >= 0);
	Steps out{};
	if (algo == Pattern::BURST) {
		for (int i = 0; i < P && i < S; i++) out[i] = true;
	} else if (algo == Pattern::EUCLID) {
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

// Stride as it acts at length S: n = N mod S, and n = 0 plays the normal order like N = 1 (§3). For the tooltip.
inline int effectiveStride(int stride, int S) { MOIRE_ASSERT(S >= 1); int n = stride % S; return n == 0 ? 1 : n; }

// Stride with carry: cycle position k visits step (k·n + ⌊k·g/S⌋) mod S, n = N mod S, g = gcd(n, S).
// std::gcd(0, S) = S, so n = 0 plays the normal order like N = 1.
inline int visit(int k, int stride, int S) {
	MOIRE_ASSERT(S >= 1 && S <= MAX_LEN && stride >= 1 && k >= 0);
	int n = stride % S, g = std::gcd(n, S);
	return (k * n + k * g / S) % S;
}

// ---- stepping and routing (§4–§6) ----

enum class Route : std::uint8_t { ACCENT = 0, SPLIT = 1, SWAP = 2 }; // panel order, left to right (= ROUTE switch value)

inline Rank identityRank() { Rank r; for (int i = 0; i < MAX_LEN; i++) r[i] = static_cast<std::uint8_t>(i); return r; }

// Resolved parameters for one moment: knobs + CV already mapped. In VCV each poly channel has its own (PULSES CV,
// PHASE CV and FLIP may differ), but the random ranking is the same for all channels (§2.1).
// Ranges, which the mapping functions above guarantee and the engine relies on (array bounds, % S):
// 1 <= S <= MAX_LEN, 0 <= P (P > S acts as S), 0 <= phase < S, 1 <= stride <= MAX_LEN.
struct Params {
	Pattern pattern = Pattern::EUCLID;
	int S = 16, P = 8, phase = 0, stride = 1;
	bool swap = false; // pass/drop sense flipped: ROUTE = Swap xor FLIP jack high (§5.2)
	Rank rank = identityRank(); // the random ranking (§3); the module owns it and copies it in

	bool valid() const { return S >= 1 && S <= MAX_LEN && P >= 0 && phase >= 0 && phase < S && stride >= 1 && stride <= MAX_LEN; }
	// Must compare every field: Engine::settle() caches target() on it.
	bool operator==(const Params& o) const {
		return pattern == o.pattern && S == o.S && P == o.P && phase == o.phase && stride == o.stride && swap == o.swap && rank == o.rank;
	}
	bool operator!=(const Params& o) const { return !(*this == o); }
};

// FLIP high turns Split into Swap and back; in Accent it flips which subset A gets.
inline bool swapFor(Route out, bool invJackHigh) { return (out == Route::SWAP) != invJackHigh; }

struct Gates { bool a, b; };
// Which outputs carry the GATE voltage. routeA = "this gate goes to A" (swap already applied).
inline Gates outputs(bool routeA, Route out) {
	return out == Route::ACCENT ? Gates{routeA, true} : Gates{routeA, !routeA};
}

// A reset this soon after a step event belongs to that step (late through a cable chain, SPEC §6.1).
inline constexpr float LATE_RESET = 0.002f; // seconds

struct Engine {
	int k = -1;              // cycle position; -1 = no step played yet
	int step = -1;           // physical step played at k
	bool resetArmed = true;  // power-on: first step event is cycle position 0 (§10)
	bool gateHigh = false;   // a detected gate is held, so routing is latched (§5.1)
	bool routeA = false;     // current routing; starts on B like the prototype
	float sinceStep = 1e9f;  // seconds since the last step event, for late resets

	// settle() runs every sample on every channel, so it keeps the last target() result and recomputes only when
	// the parameters or the step change (C++ review L1).
	Params cacheP;
	int cacheStep = -2;      // -2: nothing cached
	bool cacheA = false;

	// Would a gate on the current step go to A? Reads only `p` and `step`: settle() caches the result on those two.
	bool target(const Params& p) const {
		MOIRE_ASSERT(p.valid());
		// Only the current step is needed: read the base pattern at the rotated index (same as pattern()[step]).
		Steps base = basePattern(p.pattern, p.S, p.P, p.rank);
		int i = (step < 0 ? 0 : step) % p.S;
		bool pass = base[((i - p.phase) % p.S + p.S) % p.S];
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
	void settle(const Params& p) {
		if (gateHigh) return;
		if (step != cacheStep || p != cacheP) { cacheA = target(p); cacheStep = step; cacheP = p; }
		routeA = cacheA;
	}
};

// Step LED brightness (§8): off beyond S, bright if the step's gates go to A (FLIP and SWAP included),
// dim if they go to B. Once a step has played, the current step blinks (blinkOn = phase of the blink).
inline constexpr float LED_DIM = 0.28f;
inline float stepLight(int i, const Steps& pat, const Params& p, const Engine& e, bool blinkOn) {
	if (i >= p.S) return 0.f;
	if (!e.resetArmed && i == e.step) return blinkOn ? 1.f : 0.05f;
	return pat[i] != p.swap ? 1.f : LED_DIM;
}

// ---- RESET / SHIFT button in VCV (§6.3): short press = reset, long press = toggle Shift ----
struct ResetButton {
	static constexpr float LONG_PRESS = 2.f; // seconds held -> Shift toggles (while still held)

	bool down = false;    // button state last time
	bool toggled = false; // this press has already toggled Shift, so its release does not reset
	double holdTime = 0.0; // double: a float sum drifts about 0.6% short at 768 kHz (C++ review L5)

	struct Event { bool reset = false, toggleShift = false; };

	// Call every sample (or block). A press shorter than LONG_PRESS resets on release, whatever the Shift state.
	Event process(float dt, bool buttonDown) {
		Event e;
		if (buttonDown && !down) { holdTime = 0.0; toggled = false; }  // press
		else if (buttonDown) {                                         // still held
			holdTime += dt;
			if (!toggled && holdTime >= LONG_PRESS) { toggled = true; e.toggleShift = true; }
		}
		else if (down && !toggled) e.reset = true;                     // release of a short press
		down = buttonDown;
		return e;
	}

	// A press that may still become a long press (the cycle LED shows it dimly).
	bool holding() const { return down && !toggled; }
};

// ---- polyphony in VCV (§2.1) ----
inline constexpr int MAX_CHANNELS = 16;

// Channel count of A and B: the most channels on any input (0 = unpatched), at least 1, at most 16.
inline int polyChannels(std::initializer_list<int> counts) {
	int c = 1;
	for (int n : counts) c = n > c ? n : c;
	return c < MAX_CHANNELS ? c : MAX_CHANNELS;
}

// Re-roll is shared: at most once per sample, when any channel reset with the option on in Random (§2.1, §6.1).
inline bool rerollOnReset(bool anyReset, bool resetRerolls, Pattern p) { return anyReset && resetRerolls && p == Pattern::RANDOM; }

// One engine per channel. Channels at or past the count are kept at power-on state, so a channel that appears
// starts with reset armed and no gate held.
struct Poly {
	std::array<Engine, MAX_CHANNELS> eng{};
	int channels = 1;

	// Reset pass for one sample, before any channel steps (§2.1, §6.1). Channel c resets on its own RESET edge
	// (edge[c]) or on the button, which resets every channel. The shared ranking is re-rolled at most once: when
	// `rerollRequested` (menu, Randomize), or when any channel reset with the option on in Random. So every channel
	// steps with the same ranking. Fills reset[0..channels); returns whether any channel reset.
	template <class Rng>
	bool resets(bool* reset, const bool* edge, bool button, bool rerollRequested, bool resetRerolls, Pattern pat,
	            Rank& rank, Rng&& rng) const {
		bool any = false;
		for (int c = 0; c < channels; c++) any |= reset[c] = edge[c] || button;
		if (rerollRequested || rerollOnReset(any, resetRerolls, pat)) rank = newRank(rng);
		return any;
	}

	// Set the channel count (clamped to 1..16) and clear the engines that dropped out. Returns the previous count,
	// so the caller can clear its own per-channel state (triggers, delay lines) for channels [new, previous).
	int resize(int C) {
		C = C < 1 ? 1 : C > MAX_CHANNELS ? MAX_CHANNELS : C;
		int prev = channels;
		for (int c = C; c < prev; c++) eng[c] = Engine{};
		channels = C;
		return prev;
	}
};

// ---- clock/gate alignment: GATE delay in clock mode (SPEC §4.2 implementation note) ----
struct DelayLine {
	static constexpr int MAX = 1600; // 2 ms at 768 kHz = 1536 samples
	std::array<float, MAX> buf{};
	int n = 48, pos = 0;             // n = 0: no delay
	// Delay in seconds (0 = off, at most 2 ms). Clears the line.
	void setTime(float seconds, float sr) {
		int m = seconds > 0.f ? static_cast<int>(std::round(seconds * sr)) : 0;
		if (seconds > 0.f && m < 1) m = 1;
		if (m > MAX) m = MAX;
		n = m;
		clear();
	}
	void clear() { fill(0.f); }
	// Every delayed sample becomes v. Used when clock mode starts, so the delayed copy doesn't replay an edge that
	// was already seen undelayed.
	void fill(float v) { buf.fill(v); pos = 0; }
	// Feed every sample, whatever the mode, so the line is never stale.
	float process(float in) {
		if (n == 0) return in;
		float out = buf[pos];
		buf[pos] = in;
		pos = (pos + 1) % n;
		return out;
	}
};

} // namespace moire
