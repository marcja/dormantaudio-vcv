// Engine tests: no framework, no Rack. Run with `make test`.
#include "engine.hpp"
#include <cstdio>
#include <limits>
#include <fstream>
#include <sstream>
#include <string>

using namespace moire;

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static int count(const Steps& s, int S) { int n = 0; for (int i = 0; i < S; i++) n += s[i]; return n; }
static const Pattern PATTERNS[] = {Pattern::BURST, Pattern::EUCLID, Pattern::RANDOM};

static void testMapping() {
	CHECK(stepsFrom(0.f) == 1 && stepsFrom(1.f) == 16 && stepsFrom(2.f) == 16 && stepsFrom(-1.f) == 1);
	CHECK(strideFrom(1.f) == 1 && strideFrom(16.f) == 16 && strideFrom(3.4f) == 3 && strideFrom(0.f) == 1 && strideFrom(20.f) == 16);
	// Route values are the ROUTE switch positions, left to right
	auto v = [](auto e) { return static_cast<int>(e); };
	CHECK(v(Route::ACCENT) == 0 && v(Route::SPLIT) == 1 && v(Route::SWAP) == 2);
	CHECK(v(Pattern::BURST) == 0 && v(Pattern::EUCLID) == 1 && v(Pattern::RANDOM) == 2);
	CHECK(v(CvScale::CONTINUOUS) == 0 && v(CvScale::STEPPED) == 1); // saved in patches
	CHECK(pulsesFrom(1.f, 0.f, 16) == 16);
	CHECK(pulsesFrom(1.f, 0.f, 5) == 5);        // clamped to S
	CHECK(pulsesFrom(0.5f, 0.f, 16) == 8);
	CHECK(pulsesFrom(0.5f, 5.f, 16) == 16);     // CV clamps at 16
	CHECK(pulsesFrom(0.5f, -10.f, 16) == 0);    // ... and at 0
	CHECK(pulsesFrom(0.f, 5.f, 16) == 8);       // +5 V = half range (10 V = full range)
	CHECK(pulsesFrom(0.f, 10.f, 16) == 16 && pulsesFrom(0.f, 2.5f, 16) == 4); // 0–10 V from the knob at 0 covers 0..16
	// Relative mode: the whole range spans 0..S
	CHECK(pulsesFrom(0.5f, 0.f, 4, true) == 2 && pulsesFrom(1.f, 0.f, 4, true) == 4 && pulsesFrom(0.25f, 0.f, 4, true) == 1);
	CHECK(pulsesFrom(0.f, 5.f, 8, true) == 4 && pulsesFrom(0.5f, 5.f, 8, true) == 8 && pulsesFrom(0.5f, -5.f, 8, true) == 0);
	CHECK(pulsesFrom(0.5f, 0.f, 16, true) == pulsesFrom(0.5f, 0.f, 16)); // same as absolute at S = 16
	for (int S = 1; S <= 16; S++) CHECK(pulsesFrom(1.f, 0.f, S, true) == S && pulsesFrom(0.f, 0.f, S, true) == 0);
	CHECK(effectiveStride(1, 8) == 1 && effectiveStride(9, 8) == 1 && effectiveStride(8, 8) == 1 && effectiveStride(16, 16) == 1);
	CHECK(effectiveStride(3, 8) == 3 && effectiveStride(11, 8) == 3 && effectiveStride(5, 1) == 1);
	CHECK(phaseFrom(0.f, 0.f, 8) == 0);
	CHECK(phaseFrom(0.5f, 0.f, 8) == 4);
	CHECK(phaseFrom(0.f, -2.f, 8) == 6);        // negative CV wraps: -0.2 -> 0.8
	CHECK(phaseFrom(0.5f, -10.f, 8) == 4);      // -10 V = one full turn back
	CHECK(phaseFrom(0.75f, 2.5f, 8) == 0);      // wraps at exactly 1
	CHECK(phaseFrom(0.999999f, 0.f, 8) == 7);
	CHECK(phaseFrom(0.5f, 0.f, 1) == 0);
	// PHASE knob: full CCW is step 0, full CW is the last step (not 0 again); CV on top still wraps
	for (int S = 1; S <= 16; S++)
		CHECK(phaseFrom(phaseKnob(0.f), 0.f, S) == 0 && phaseFrom(phaseKnob(1.f), 0.f, S) == S - 1);
	CHECK(phaseKnob(0.5f) == 0.5f && phaseKnob(-1.f) == 0.f);
	CHECK(phaseFrom(phaseKnob(1.f), 2.f, 8) == 1); // 0.999999 + 0.2 (2 V) wraps to 0.2 -> step 1
	// Phase is a fraction, so changing S rescales it (SPEC §3)
	CHECK(phaseFrom(0.5f, 0.f, 16) == 8 && phaseFrom(0.5f, 0.f, 6) == 3);
	// A ±5 V saw turns Phase exactly once: every step value appears once over the sweep
	{
		int seen[16] = {}, prev = -1, changes = 0;
		for (int i = 0; i < 1000; i++) {
			int ph = phaseFrom(0.f, -5.f + 10.f * i / 1000.f, 16);
			seen[ph]++;
			if (ph != prev) changes++;
			prev = ph;
		}
		for (int v = 0; v < 16; v++) CHECK(seen[v] > 0);
		CHECK(changes == 16);
	}

	// Stepped CV: 1 semitone = one pulse or step; the knob is rounded first
	const float st = 1.f / 12.f;
	CHECK(pulsesFrom(0.f, 0.f, 16, false, CvScale::STEPPED) == 0);
	CHECK(pulsesFrom(0.f, 7 * st, 16, false, CvScale::STEPPED) == 7);
	CHECK(pulsesFrom(0.f, 16 * st, 16, false, CvScale::STEPPED) == 16);
	CHECK(pulsesFrom(0.f, 20 * st, 16, false, CvScale::STEPPED) == 16);           // clamps at 16
	CHECK(pulsesFrom(0.5f, -3 * st, 16, false, CvScale::STEPPED) == 5);           // 8 - 3
	CHECK(pulsesFrom(0.5f, -10.f, 16, false, CvScale::STEPPED) == 0);             // clamps at 0
	CHECK(pulsesFrom(0.5f, 3 * st, 8, false, CvScale::STEPPED) == 8);             // 11, capped at L
	CHECK(pulsesFrom(0.5f, 1 * st, 8, true, CvScale::STEPPED) == 5);              // relative: 4 + 1
	CHECK(pulsesFrom(0.53f, 2 * st, 16, false, CvScale::STEPPED) == pulsesFrom(0.5f, 2 * st, 16, false, CvScale::STEPPED)); // boundaries fixed
	CHECK(pulsesFrom(0.f, 5 * st + 0.04f, 16, false, CvScale::STEPPED) == 5);     // ±40 mV still the same step
	CHECK(pulsesFrom(0.f, 5 * st - 0.04f, 16, false, CvScale::STEPPED) == 5);
	for (int n = 0; n <= 16; n++) CHECK(pulsesFrom(0.f, n * st, 16, false, CvScale::STEPPED) == n);
	CHECK(phaseFrom(0.f, 3 * st, 8, CvScale::STEPPED) == 3);
	CHECK(phaseFrom(0.5f, 1 * st, 8, CvScale::STEPPED) == 5);                     // 4 + 1
	CHECK(phaseFrom(0.f, -1 * st, 8, CvScale::STEPPED) == 7);                     // wraps backwards
	CHECK(phaseFrom(0.f, 12 * st, 8, CvScale::STEPPED) == 4);                     // 12 mod 8
	CHECK(phaseFrom(0.f, 10.f, 16, CvScale::STEPPED) == 120 % 16);
	CHECK(phaseFrom(0.f, 1 * st, 1, CvScale::STEPPED) == 0);

	// Non-finite CV reads as 0 V (C++ review M1)
	const float nan = std::nanf(""), inf = std::numeric_limits<float>::infinity();
	for (float bad : {nan, inf, -inf})
		for (CvScale sc : {CvScale::CONTINUOUS, CvScale::STEPPED}) {
			CHECK(pulsesFrom(0.5f, bad, 16, false, sc) == 8);
			CHECK(pulsesFrom(0.5f, bad, 8, true, sc) == 4);
			for (int L : {1, 3, 5, 16}) CHECK(phaseFrom(0.f, bad, L, sc) == 0);
		}
	CHECK(clamp01(nan) == 0.f && clamp01(inf) == 1.f && clamp01(-inf) == 0.f);
	CHECK(wrap01(nan) == 0.f && wrap01(inf) == 0.f && wrap01(-1e-9f) < 1.f);
	CHECK(pulsesFrom(nan, 0.f, 16) == 0 && phaseFrom(nan, 0.f, 16) == 0);  // non-finite stored value too
	CHECK(pulsesFrom(0.f, 1e30f, 16, false, CvScale::STEPPED) == 16 && phaseFrom(0.f, -1e30f, 16, CvScale::STEPPED) >= 0);
}

static void testRank() {
	unsigned s = 12345;
	auto rng = [&] { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.f; };
	Rank r = newRank(rng);
	bool seen[MAX_LEN] = {};
	for (int k = 0; k < MAX_LEN; k++) { CHECK(r[k] < MAX_LEN); seen[r[k]] = true; }
	for (int i = 0; i < MAX_LEN; i++) CHECK(seen[i]);
	Rank edge = newRank([] { return 1.f; }); // out-of-range rng must not overflow
	for (int k = 0; k < MAX_LEN; k++) CHECK(edge[k] < MAX_LEN);
	CHECK(isRank(r) && isRank(edge));
	Rank dup = r; dup[3] = dup[4];
	CHECK(!isRank(dup));
	Rank big = r; big[0] = 16;
	CHECK(!isRank(big));
}

static void testCarryPermutation() {
	for (int S = 1; S <= 16; S++)
		for (int N = 1; N <= 16; N++) {
			bool seen[MAX_LEN] = {};
			for (int k = 0; k < S; k++) { int v = visit(k, N, S); CHECK(v >= 0 && v < S); seen[v] = true; }
			for (int i = 0; i < S; i++) CHECK(seen[i]); // every step exactly once per cycle
			if (N % S == 1 % S)
				for (int k = 0; k < S; k++) CHECK(visit(k, N, S) == k); // N ≡ 1 is the normal order
		}
}

static void testPatterns() {
	Rank rank = identityRank();
	for (Pattern a : PATTERNS)
		for (int S = 1; S <= 16; S++)
			for (int P = 0; P <= S; P++)
				for (int ph = 0; ph < S; ph++) {
					Steps base = basePattern(a, S, P, rank), pat = pattern(a, S, P, ph, rank);
					CHECK(count(base, S) == P);                       // Pulses is an absolute count
					for (int i = 0; i < S; i++) CHECK(pat[i] == base[((i - ph) % S + S) % S]); // phase rotates
					for (int i = S; i < MAX_LEN; i++) CHECK(!pat[i]); // nothing beyond S
				}
	// §10: P = 0 -> nothing passes; P >= S -> everything passes; S = 1 is uniform
	for (Pattern a : PATTERNS)
		for (int S = 1; S <= 16; S++) {
			CHECK(count(pattern(a, S, 0, 0, rank), S) == 0);
			CHECK(count(pattern(a, S, S, S - 1, rank), S) == S);
			CHECK(count(pattern(a, S, pulsesFrom(1.f, 0.f, S), 0, rank), S) == S);
		}
	for (int N = 1; N <= 16; N++) CHECK(visit(0, N, 1) == 0);
	// Burst: one contiguous run from step 0
	for (int S = 2; S <= 16; S++)
		for (int P = 1; P < S; P++) {
			Steps b = basePattern(Pattern::BURST, S, P, rank);
			for (int i = 0; i < S; i++) CHECK(b[i] == (i < P));
		}
	// Euclidean known cases
	auto bits = [](const Steps& s, int S) { std::string o; for (int i = 0; i < S; i++) o += s[i] ? '1' : '0'; return o; };
	CHECK(bits(basePattern(Pattern::EUCLID, 8, 3, rank), 8) == "10010010");
	CHECK(bits(basePattern(Pattern::EUCLID, 16, 5, rank), 16) == "1000100100100100");
	CHECK(bits(basePattern(Pattern::EUCLID, 4, 2, rank), 4) == "1010");
	// Random is nested: raising P only adds steps, for every S
	Rank r = {7, 2, 13, 0, 9, 4, 15, 11, 1, 6, 12, 3, 14, 8, 5, 10};
	for (int S = 1; S <= 16; S++)
		for (int P = 0; P < S; P++) {
			Steps lo = basePattern(Pattern::RANDOM, S, P, r), hi = basePattern(Pattern::RANDOM, S, P + 1, r);
			for (int i = 0; i < S; i++) CHECK(!lo[i] || hi[i]);
		}
	CHECK(bits(basePattern(Pattern::RANDOM, 8, 3, r), 8) == "10100001"); // steps 7, 2, 0 (13 is beyond S)
}

// Compare against the original prototype's Masker (test/Moire/golden.txt, cases dumped from it).
static void testGolden(const char* path) {
	std::ifstream f(path);
	if (!f) { std::printf("FAIL golden file not found: %s\n", path); failures++; return; }
	std::string line; int nP = 0, nV = 0, nS = 0;
	Engine e; int lastClock = -1; // trace state, reset whenever the case (clock mode) changes
	while (std::getline(f, line)) {
		std::istringstream in(line);
		std::string kind; in >> kind;
		if (kind == "P") {
			int a, S, P; std::string rs; in >> a >> S >> P >> rs;
			Rank rank; for (int i = 0; i < MAX_LEN; i++) rank[i] = (uint8_t)std::stoi(rs.substr(i, 1), nullptr, 16);
			for (int ph = 0; ph < S; ph++) {
				std::string want, got; in >> want;
				Steps s = pattern(static_cast<Pattern>(a), S, P, ph, rank);
				for (int i = 0; i < S; i++) got += s[i] ? '1' : '0';
				checks++;
				if (got != want) { failures++; std::printf("FAIL golden pattern algo=%d S=%d P=%d phase=%d: got %s want %s\n", a, S, P, ph, got.c_str(), want.c_str()); }
			}
		} else if (kind == "V") {
			int S, N; in >> S >> N;
			for (int k = 0; k < S; k++) {
				int want; in >> want; checks++;
				if (visit(k, N, S) != want) { failures++; std::printf("FAIL golden visit S=%d N=%d k=%d: got %d want %d\n", S, N, k, visit(k, N, S), want); }
			}
		} else if (kind == "S") {
			// Replay the prototype's reducer trace on our Engine (no resets in Random, so no rng needed).
			int clock, a, inv, pos, stp, armed, held, ra; std::string action; Params p;
			in >> clock >> action >> a >> p.S >> p.P >> p.phase >> p.stride >> inv >> pos >> stp >> armed >> held >> ra;
			p.pattern = static_cast<Pattern>(a); p.swap = inv;
			p.rank = {7, 2, 13, 0, 9, 4, 15, 11, 1, 6, 12, 3, 14, 8, 5, 10};
			if (clock != lastClock) { e = Engine{}; lastClock = clock; }
			if (action == "gateRise") e.gateRise(p, clock);
			else if (action == "gateFall") e.gateFall(p);
			else if (action == "clockRise") e.stepEvent(p);
			else if (action == "reset") { e.elapse(1.f); e.reset(p); } // trace events are far apart: never a late reset
			else e.settle(p);
			checks++;
			if (e.k != pos || e.step != stp || e.resetArmed != (bool)armed || e.gateHigh != (bool)held || e.routeA != (bool)ra) {
				failures++;
				std::printf("FAIL golden trace: %s\n  got k=%d step=%d armed=%d held=%d A=%d\n", line.c_str(), e.k, e.step, e.resetArmed, e.gateHigh, e.routeA);
			}
		}
		nP += kind == "P"; nV += kind == "V"; nS += kind == "S";
	}
	// Per kind, so a truncated file names the short section
	CHECK(nP == 608); CHECK(nV == 256); CHECK(nS == 6000);
}

static Params P(Pattern a, int S, int Pn, int ph = 0, int N = 1, bool inv = false) {
	Params p; p.pattern = a; p.S = S; p.P = Pn; p.phase = ph; p.stride = N; p.swap = inv; return p;
}

static void testStepping() {
	// Power-on: reset armed, first step event is cycle position 0 (§10)
	Engine e;
	CHECK(e.resetArmed && e.k == -1);
	Params p = P(Pattern::BURST, 4, 2);
	e.stepEvent(p);
	CHECK(e.k == 0 && e.step == 0 && !e.resetArmed);
	for (int i = 1; i < 9; i++) { e.stepEvent(p); CHECK(e.k == i % 4); } // wraps at S
	// Stride: the step played follows visit(k)
	Engine s; Params ps = P(Pattern::BURST, 8, 3, 0, 3);
	int order[8] = {0, 3, 6, 1, 4, 7, 2, 5};
	for (int i = 0; i < 16; i++) { s.stepEvent(ps); CHECK(s.step == order[i % 8]); }
	// Armed reset mid-cycle: next event is position 0
	e.stepEvent(p); CHECK(e.k == 1);
	e.elapse(0.1f); e.reset(p); e.stepEvent(p); CHECK(e.k == 0);
	// Steps change wraps k: k = 10, S -> 4 gives (10 mod 4) + 1 = 3
	Engine w; Params p16 = P(Pattern::EUCLID, 16, 5);
	for (int i = 0; i <= 10; i++) w.stepEvent(p16);
	CHECK(w.k == 10);
	w.stepEvent(P(Pattern::EUCLID, 4, 2)); CHECK(w.k == 3);
	// Pattern change keeps k (§10)
	w.stepEvent(P(Pattern::EUCLID, 4, 2)); int k = w.k;
	w.settle(P(Pattern::RANDOM, 4, 2)); w.settle(P(Pattern::BURST, 4, 2)); CHECK(w.k == k);
	// Reset never re-rolls; re-roll is separate (§6.1)
	unsigned seed = 99;
	auto rng = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.f; };
	Engine r; Params pr = P(Pattern::RANDOM, 16, 4); Rank before = pr.rank;
	r.reset(pr); CHECK(r.resetArmed);
	CHECK(!rerollOnReset(true, false, Pattern::RANDOM) && !rerollOnReset(true, true, Pattern::EUCLID) && !rerollOnReset(false, true, Pattern::RANDOM));
	CHECK(rerollOnReset(true, true, Pattern::RANDOM));
	Rank fresh = newRank(rng); CHECK(fresh != before && isRank(fresh));
}

// settle() caches its result; it must still follow every parameter, the ranking and the step (C++ review L1)
static void testSettleCache() {
	Engine e; Params p = P(Pattern::BURST, 4, 1); // A B B B
	e.stepEvent(p); CHECK(e.routeA);
	Params q = p; q.P = 0; e.settle(q); CHECK(!e.routeA);
	q.P = 1; q.swap = true; e.settle(q); CHECK(!e.routeA);
	q.swap = false; q.phase = 1; e.settle(q); CHECK(!e.routeA);
	q.phase = 0; q.pattern = Pattern::RANDOM; q.rank = identityRank(); e.settle(q); CHECK(e.routeA);
	q.rank[0] = 3; q.rank[3] = 0; e.settle(q); CHECK(!e.routeA);      // ranking changed: step 3 passes now
	q = p; e.settle(q); CHECK(e.routeA);
	e.stepEvent(q); CHECK(!e.routeA); e.settle(q); CHECK(!e.routeA);  // step changed with the same parameters
	e.gateRise(q, true); q.P = 4; e.settle(q); CHECK(!e.routeA);      // held gate: latched, cache not consulted
	e.gateFall(q); CHECK(e.routeA); e.settle(q); CHECK(e.routeA);
	// Every channel of a long random run agrees with an uncached target()
	unsigned seed = 5; auto rnd = [&](int n) { seed = seed * 1664525u + 1013904223u; return static_cast<int>((seed >> 8) % n); };
	Engine c; Params r = P(Pattern::EUCLID, 8, 3);
	for (int i = 0; i < 20000; i++) {
		if (rnd(50) == 0) c.stepEvent(r);
		if (rnd(20) == 0) { r.S = 1 + rnd(16); r.P = rnd(17); r.phase = rnd(r.S); r.stride = 1 + rnd(16);
		                    r.pattern = static_cast<Pattern>(rnd(3)); r.swap = rnd(2); }
		c.settle(r);
		if (c.routeA != c.target(r)) { CHECK(c.routeA == c.target(r)); break; }
	}
}

static void testParamsValid() {
	CHECK(Params{}.valid() && P(Pattern::BURST, 1, 0).valid() && P(Pattern::BURST, 16, 16, 15, 16).valid());
	CHECK(!P(Pattern::BURST, 0, 0).valid() && !P(Pattern::BURST, 17, 0).valid() && !P(Pattern::BURST, 4, -1).valid());
	CHECK(!P(Pattern::BURST, 4, 2, 4).valid() && !P(Pattern::BURST, 4, 2, -1).valid() && !P(Pattern::BURST, 4, 2, 0, 0).valid());
	// Whatever the knobs and CV, the mapping functions give valid parameters
	const float xs[] = {-1e30f, -10.f, -0.5f, 0.f, 0.3f, 0.5f, 0.999f, 1.f, 1.5f, 10.f, 1e30f,
	                    std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
	for (float k : xs) for (float cv : xs) for (int rel = 0; rel < 2; rel++)
		for (CvScale sc : {CvScale::CONTINUOUS, CvScale::STEPPED}) {
			Params p; p.S = stepsFrom(k); p.P = pulsesFrom(k, cv, p.S, rel, sc);
			p.phase = phaseFrom(phaseKnob(k), cv, p.S, sc); p.stride = strideFrom(k * 16.f);
			CHECK(p.valid());
		}
	// newRank tolerates an rng() outside [0, 1)
	CHECK(isRank(newRank([] { return -0.5f; })) && isRank(newRank([] { return 1.f; })));
}

static void testLateReset() {
	Params p = P(Pattern::BURST, 4, 2, 0, 1); // A A B B
	// Reset 1 sample after a step event: that step becomes position 0, nothing is armed
	{ Engine e; for (int i = 0; i < 3; i++) { e.elapse(0.1f); e.stepEvent(p); } // k = 2 (B)
	  CHECK(e.k == 2 && !e.routeA);
	  e.elapse(1.f / 48000.f); CHECK(e.reset(p));
	  CHECK(e.k == 0 && e.step == 0 && !e.resetArmed && e.routeA); // re-routed at once (no gate held)
	  e.elapse(0.1f); e.stepEvent(p); CHECK(e.k == 1); }            // and the next step is position 1
	// Exactly at the window still counts; just past it arms as before
	{ Engine e; e.stepEvent(p); e.elapse(0.1f); e.stepEvent(p); e.elapse(LATE_RESET); CHECK(e.reset(p) && e.k == 0); }
	{ Engine e; e.stepEvent(p); e.elapse(0.1f); e.stepEvent(p); e.elapse(LATE_RESET * 1.5f);
	  CHECK(!e.reset(p) && e.k == 1 && e.resetArmed);
	  e.stepEvent(p); CHECK(e.k == 0); }
	// Before any step (power-on) a reset just arms
	{ Engine e; CHECK(!e.reset(p) && e.resetArmed && e.k == -1); }
	// Reset coincident with the clock (processed first within the sample) still arms: unchanged behaviour
	{ Engine e; e.stepEvent(p); e.elapse(0.1f); e.stepEvent(p); e.elapse(0.1f);
	  CHECK(!e.reset(p)); e.stepEvent(p); CHECK(e.k == 0); }
	// A held gate keeps its routing; the new step applies when it falls (§5.1)
	{ Engine e; for (int i = 0; i < 3; i++) { e.elapse(0.1f); e.gateRise(p, false); if (i < 2) e.gateFall(p); }
	  CHECK(e.k == 2 && !e.routeA && e.gateHigh);
	  e.elapse(0.0005f); CHECK(e.reset(p)); CHECK(e.k == 0 && !e.routeA); // still B while held
	  e.gateFall(p); CHECK(e.routeA); }
	// Stride: position 0 is visit(0) = step 0 for every stride
	{ Params ps = P(Pattern::BURST, 8, 3, 0, 3); Engine e; for (int i = 0; i < 4; i++) { e.elapse(0.1f); e.stepEvent(ps); }
	  e.elapse(0.001f); CHECK(e.reset(ps) && e.step == 0); }
}

static void testRouting() {
	// Gate mode: a rise steps, then routes by the new step. Burst 2 of 4: A A B B
	Engine e; Params p = P(Pattern::BURST, 4, 2);
	bool want[8] = {1, 1, 0, 0, 1, 1, 0, 0};
	for (int i = 0; i < 8; i++) { e.gateRise(p, false); CHECK(e.routeA == want[i]); e.gateFall(p); }
	// §10: P = 0 -> all B, P >= S -> all A, S = 1 -> uniform, whatever Phase and Stride do
	for (Pattern a : PATTERNS) {
		Engine z, f, one;
		for (int i = 0; i < 20; i++) {
			z.gateRise(P(a, 7, 0, i % 7, 1 + i % 16), false); CHECK(!z.routeA); z.gateFall(P(a, 7, 0));
			f.gateRise(P(a, 7, 7, i % 7, 1 + i % 16), false); CHECK(f.routeA); f.gateFall(P(a, 7, 7));
			one.gateRise(P(a, 1, 1, 0, 1 + i % 16), false); CHECK(one.routeA && one.step == 0); one.gateFall(P(a, 1, 1));
		}
	}
	// Latch: a change while a gate is held waits for the fall (§5.1)
	Engine l; Params all = P(Pattern::BURST, 4, 4), none = P(Pattern::BURST, 4, 0);
	l.gateRise(all, false); CHECK(l.routeA);
	l.settle(none); CHECK(l.routeA);                       // held: unchanged
	l.settle(P(Pattern::BURST, 4, 4, 0, 1, true)); CHECK(l.routeA); // FLIP while held: unchanged
	l.gateFall(none); CHECK(!l.routeA);                    // applied on the fall
	// Gate low: changes apply at once (true switch for quiet / continuous signals)
	l.settle(all); CHECK(l.routeA);
	l.settle(none); CHECK(!l.routeA);
	// Clock mode: GATE does not step; several gates in one step all go the same way
	Engine c; Params pc = P(Pattern::BURST, 4, 2); // A A B B
	c.stepEvent(pc); // CLK -> position 0 (A)
	for (int i = 0; i < 3; i++) { c.gateRise(pc, true); CHECK(c.routeA && c.k == 0); c.gateFall(pc); }
	c.stepEvent(pc); c.stepEvent(pc); // position 2 (B)
	CHECK(!c.routeA);                 // quiet (undetected) gates follow the current route
	c.gateRise(pc, true); CHECK(!c.routeA && c.k == 2);
	// CLK while a gate is held: the gate stays latched until it falls
	c.stepEvent(pc); c.stepEvent(pc); c.stepEvent(pc); // positions 3, 0, 1: would be A
	CHECK(!c.routeA && c.k == 1);
	c.gateFall(pc); CHECK(c.routeA);
}

static void testOutputs() {
	// §5.2 table. routeA already includes the swap, so check through the engine.
	auto route = [](Route out, bool invJack, bool passes) {
		Engine e; Params p = P(Pattern::BURST, 1, passes ? 1 : 0);
		p.swap = swapFor(out, invJack); e.settle(p);
		return outputs(e.routeA, out);
	};
	for (int inv = 0; inv < 2; inv++)
		for (int pass = 0; pass < 2; pass++) {
			bool sense = pass != inv; // FLIP flips the pass/drop sense
			Gates ab = route(Route::SPLIT, inv, pass), acc = route(Route::ACCENT, inv, pass), ba = route(Route::SWAP, inv, pass);
			CHECK(ab.a == sense && ab.b == !sense);   // A/B: exactly one
			CHECK(acc.a == sense && acc.b);           // Accent: A = subset, B = every gate
			CHECK(ba.a == !sense && ba.b == sense);   // Swap: swapped
		}
}

static void testStepLight() {
	Engine e; Params p = P(Pattern::BURST, 4, 1); // step 0 passes, steps 1-3 drop
	Steps pat = pattern(p.pattern, p.S, p.P, p.phase, p.rank);
	CHECK(stepLight(0, pat, p, e, true) == 1.f);       // armed: no blink yet
	CHECK(stepLight(1, pat, p, e, true) == LED_DIM);
	CHECK(stepLight(4, pat, p, e, true) == 0.f);       // beyond S
	p.swap = true;                                    // FLIP / Swap: bright = goes to A
	CHECK(stepLight(0, pat, p, e, true) == LED_DIM);
	CHECK(stepLight(1, pat, p, e, true) == 1.f);
	e.stepEvent(p); e.stepEvent(p);                     // now on step 1
	CHECK(stepLight(1, pat, p, e, true) == 1.f && stepLight(1, pat, p, e, false) == 0.05f);
	e.elapse(1.f); e.reset(p);                          // reset stops the blink until the next step
	CHECK(stepLight(1, pat, p, e, false) == 1.f);
}

static void testResetButton() {
	struct Rig {
		ResetButton b; int resets = 0, toggles = 0;
		void run(float seconds, bool down) {
			for (int i = 0; i < (int)(seconds * 1000.f + 0.5f); i++) {
				ResetButton::Event e = b.process(1.f / 1000.f, down);
				resets += e.reset; toggles += e.toggleShift;
			}
		}
	};
	// Short press: reset fires on release, not on press
	{ Rig r; r.run(0.1f, true); CHECK(r.resets == 0 && r.b.holding()); r.run(0.01f, false); CHECK(r.resets == 1 && r.toggles == 0); }
	// 1.9 s is still a short press
	{ Rig r; r.run(1.9f, true); CHECK(r.toggles == 0); r.run(0.01f, false); CHECK(r.resets == 1); }
	// Hold 2 s: Shift toggles while still held, once; the release does not reset
	{ Rig r; r.run(2.1f, true); CHECK(r.toggles == 1 && !r.b.holding()); r.run(3.f, true); CHECK(r.toggles == 1);
	  r.run(0.1f, false); CHECK(r.resets == 0);
	  // A short press always resets, whatever the Shift state; another long press toggles back
	  r.run(0.1f, true); r.run(0.1f, false); CHECK(r.resets == 1 && r.toggles == 1);
	  r.run(2.1f, true); r.run(0.1f, false); CHECK(r.resets == 1 && r.toggles == 2); }
	// The 2 s hold is 2 s at any sample rate, within one sample (C++ review L5: a float sum came out 1.988 s)
	for (float sr : {44100.f, 48000.f, 384000.f, 768000.f}) {
		ResetButton b; long n = 0;
		while (!b.process(1.f / sr, true).toggleShift && n < 10L * 768000) n++;
		CHECK(std::fabs(n / sr - 2.f) <= 1.5f / sr);
	}
}

static void testDelayLine() {
	DelayLine d; d.setTime(0.002f, 48000.f);
	CHECK(d.n == 96);
	DelayLine hi; hi.setTime(0.002f, 768000.f); CHECK(hi.n == 1536);
	DelayLine one; one.setTime(0.001f, 48000.f); CHECK(one.n == 48);
	DelayLine tiny; tiny.setTime(0.001f, 100.f); CHECK(tiny.n == 1);      // at least one sample when on
	DelayLine big; big.setTime(0.01f, 768000.f); CHECK(big.n == DelayLine::MAX);
	// Off: no delay at all
	DelayLine off; off.setTime(0.f, 48000.f); CHECK(off.n == 0);
	for (int i = 0; i < 10; i++) CHECK(off.process((float)i) == (float)i);
	// fill(): the delayed copy holds that level, then the input follows n samples later (no replayed edge)
	{ DelayLine f; f.setTime(0.001f, 48000.f);
	  for (int i = 0; i < 100; i++) f.process(i >= 20 && i < 30 ? 5.f : 0.f); // an edge already seen undelayed
	  f.fill(0.f); int highs = 0;
	  for (int i = 0; i < 48; i++) highs += f.process(0.f) > 0.f;
	  CHECK(highs == 0);
	  f.fill(5.f); bool allHigh = true;                                      // entering clock mode with a gate held
	  for (int i = 0; i < 48; i++) allHigh &= f.process(0.f) == 5.f;
	  CHECK(allHigh && f.process(0.f) == 0.f); }
	// A 1 ms trigger survives intact, 2 ms late
	int firstHigh = -1, highCount = 0;
	for (int i = 0; i < 500; i++) {
		float out = d.process(i >= 100 && i < 148 ? 5.f : 0.f);
		if (out > 0.f) { if (firstHigh < 0) firstHigh = i; highCount++; }
	}
	CHECK(firstHigh == 196 && highCount == 48);
	// Clock mode: a CLK 1.5 ms after the GATE is still processed first
	DelayLine g; g.setTime(0.002f, 48000.f);
	Engine e; Params p = P(Pattern::BURST, 2, 1); // steps: A B
	bool gateWas = false; int aHigh = 0, bHigh = 0;
	for (int i = 0; i < 2000; i++) {
		bool clk = i == 100 || i == 1072;          // position 0 (A), then position 1 (B)
		float gate = g.process(i >= 1000 && i < 1048 ? 5.f : 0.f);
		if (clk) e.stepEvent(p);                    // CLK first within a sample
		bool gateNow = gate > 0.4f;
		if (gateNow && !gateWas) e.gateRise(p, true);
		if (!gateNow && gateWas) e.gateFall(p);
		gateWas = gateNow;
		e.settle(p);
		Gates o = outputs(e.routeA, Route::SPLIT);
		aHigh += o.a && gate > 0.f; bHigh += o.b && gate > 0.f;
	}
	CHECK(aHigh == 0 && bHigh == 48);
}

// Polyphony in VCV (SPEC §2.1)
static void testPoly() {
	// Channel count: the most channels on any input, at least 1, at most 16
	CHECK(polyChannels({0, 0, 0}) == 1 && polyChannels({1, 0, 4, 2}) == 4 && polyChannels({16, 1}) == 16);
	CHECK(polyChannels({}) == 1 && polyChannels({20}) == 16 && polyChannels({-1}) == 1);
	// The ranking is a shared parameter: Random routing follows Params::rank, not per-engine state
	{ Params a = P(Pattern::RANDOM, 4, 1), b = a;
	  a.rank = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};   // step 0 passes
	  b.rank = {3, 1, 2, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};   // step 3 passes
	  Engine ea, eb; ea.gateRise(a, false); eb.gateRise(b, false);
	  CHECK(ea.step == 0 && eb.step == 0 && ea.routeA && !eb.routeA); }
	// Same gates, different PHASE CV per channel: the channels diverge, each behaves like a mono Moire
	{ Poly v; v.resize(2);
	  Params p0 = P(Pattern::BURST, 4, 1, 0), p1 = P(Pattern::BURST, 4, 1, 1); // channel 1 rotated one step
	  bool a0[4], a1[4];
	  for (int i = 0; i < 4; i++) {
		v.eng[0].gateRise(p0, false); v.eng[1].gateRise(p1, false);
		a0[i] = v.eng[0].routeA; a1[i] = v.eng[1].routeA;
		v.eng[0].gateFall(p0); v.eng[1].gateFall(p1);
	  }
	  CHECK(a0[0] && !a0[1] && !a0[2] && !a0[3]);
	  CHECK(!a1[0] && a1[1] && !a1[2] && !a1[3]);
	  Engine mono; for (int i = 0; i < 4; i++) { mono.gateRise(p1, false); CHECK(mono.routeA == a1[i]); mono.gateFall(p1); } }
	// A channel that appears starts from power-on state; one that disappears is cleared
	{ Poly v; CHECK(v.channels == 1);
	  Params p = P(Pattern::BURST, 4, 2);
	  CHECK(v.resize(3) == 1 && v.channels == 3);
	  for (int c = 0; c < 3; c++) { v.eng[c].stepEvent(p); v.eng[c].stepEvent(p); v.eng[c].gateRise(p, true); }
	  CHECK(v.resize(1) == 3);
	  CHECK(v.eng[0].k == 1 && v.eng[0].gateHigh);                       // channel 1 keeps going
	  CHECK(v.eng[1].resetArmed && v.eng[1].k == -1 && !v.eng[1].gateHigh && !v.eng[2].gateHigh);
	  v.resize(2); v.eng[1].stepEvent(p); CHECK(v.eng[1].k == 0);        // back again: starts at position 0
	  CHECK(v.resize(0) == 2 && v.channels == 1 && v.resize(99) == 1 && v.channels == 16); }
	// Reset pass: per-channel edges, the button resets all, one shared re-roll only with the option on in Random
	{ unsigned seed = 7; int calls = 0;
	  auto rng = [&] { calls++; seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.f; };
	  Poly v; v.resize(4); bool reset[16], edge[16] = {false, false, true, false};
	  Rank rank = identityRank(), before = rank;
	  CHECK(v.resets(reset, edge, false, false, true, Pattern::RANDOM, rank, rng));
	  CHECK(!reset[0] && !reset[1] && reset[2] && !reset[3]);
	  CHECK(rank != before && isRank(rank) && calls == MAX_LEN - 1);     // one re-roll (15 draws), not one per channel
	  before = rank; calls = 0;
	  CHECK(v.resets(reset, edge, false, false, false, Pattern::RANDOM, rank, rng) && rank == before && calls == 0); // option off
	  CHECK(v.resets(reset, edge, false, false, true, Pattern::EUCLID, rank, rng) && rank == before && calls == 0);  // not Random
	  bool none[16] = {};
	  CHECK(v.resets(reset, none, true, false, false, Pattern::RANDOM, rank, rng) && reset[0] && reset[1] && reset[2] && reset[3]); // button
	  CHECK(!v.resets(reset, none, false, false, true, Pattern::RANDOM, rank, rng) && rank == before && !reset[2]);
	  // A menu re-roll and a reset re-roll in the same sample: still one re-roll
	  calls = 0; CHECK(v.resets(reset, edge, false, true, true, Pattern::RANDOM, rank, rng) && rank != before && calls == MAX_LEN - 1);
	  before = rank; calls = 0;                                          // menu re-roll works in any pattern, no reset needed
	  CHECK(!v.resets(reset, none, false, true, false, Pattern::EUCLID, rank, rng) && rank != before && calls == MAX_LEN - 1); }
}

int main(int argc, char** argv) {
	testMapping();
	testRank();
	testCarryPermutation();
	testPatterns();
	testStepping();
	testSettleCache();
	testParamsValid();
	testLateReset();
	testRouting();
	testOutputs();
	testStepLight();
	testResetButton();
	testDelayLine();
	testPoly();
	testGolden(argc > 1 ? argv[1] : "test/Moire/golden.txt");
	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
