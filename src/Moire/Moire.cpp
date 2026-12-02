// Moire: Rack plumbing around the pure engine in engine.hpp (docs/Moire/SPEC.md).
#include "plugin.hpp"
#include "engine.hpp"
#include "layout.hpp"
#include <atomic>

// Everything but modelMoire stays local to this file, so other modules can reuse names like Toggle3 or StepLight.
namespace {

constexpr float TH_ON = 0.4f, TH_OFF = 0.2f;    // GATE and CLK: low, so quiet velocity gates count (SPEC §2)
constexpr float CTL_ON = 1.f, CTL_OFF = 0.1f;    // RESET and FLIP: Rack's standard trigger thresholds

// 3-position switches: value 0 is the lever left, as listed in the right-click menu and on the panel.
// PATTERN left to right: Burst, Euclid, Random. ROUTE left to right: Accent, Split (centre, default), Swap.
int switchPos(float v) { return v >= 1.5f ? 2 : v >= 0.5f ? 1 : 0; } // rounds like std::round; NaN or below 0 -> 0
moire::Pattern patternFrom(float v) { return static_cast<moire::Pattern>(switchPos(v)); }
moire::Route routeFrom(float v) { return static_cast<moire::Route>(switchPos(v)); }

// Tooltips show the effective values (knob + CV), published by the module (defined after Moire).
// The right-click value box shows the knob's own count as a whole number (the knob itself stays continuous).
struct CountQuantity : ParamQuantity {
	std::string getDisplayValueString() override { return string::f("%d", static_cast<int>(std::round(getDisplayValue()))); }
};
struct PulsesQuantity : CountQuantity {
	std::string getString() override;
	float scale();
	float getDisplayValue() override;
	void setDisplayValue(float v) override;
};
struct StepsQuantity : CountQuantity { std::string getString() override; };
struct StrideQuantity : CountQuantity { std::string getString() override; };
// Phase is stored as a fraction of a cycle (SPEC §3); the value box shows and takes it in steps at the current length.
struct PhaseQuantity : ParamQuantity {
	std::string getString() override;
	float steps();
	float getDisplayValue() override { return moire::phaseKnob(getValue()) * steps(); }
	void setDisplayValue(float v) override;
	std::string getDisplayValueString() override { return string::f("%d", static_cast<int>(std::floor(getDisplayValue() + 1e-4f))); }
};

struct Moire : Module {
	// Ids are saved in patches: append only.
	enum ParamId { PULSES_PARAM, STEPS_PARAM, PATTERN_PARAM, ROUTE_PARAM, RESET_PARAM, STRIDE_PARAM, PHASE_PARAM, PARAMS_LEN };
	enum InputId { GATE_INPUT, CLOCK_INPUT, RESET_INPUT, FLIP_INPUT, PULSES_INPUT, PHASE_INPUT, INPUTS_LEN };
	enum OutputId { A_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(STEP_LIGHT, moire::MAX_LEN), A_LIGHT, B_LIGHT, CYCLE_LIGHT, LIGHTS_LEN };
	static_assert(A_LIGHT - STEP_LIGHT == moire::MAX_LEN, "one step light per step");

	static constexpr int DATA_VERSION = 1;

	// One engine, alignment delay and set of triggers per poly channel (SPEC §2.1); one shared random ranking.
	static constexpr int NCH = moire::MAX_CHANNELS;
	moire::Poly poly;
	moire::Rank rank = moire::identityRank();
	moire::ResetButton button;
	moire::DelayLine delay[NCH];
	dsp::SchmittTrigger gateT[NCH], clkT[NCH], rstT[NCH], flipT[NCH];
	bool wasClockMode = false;
	bool started = false; // false until the first process() after construction or Initialize

	// Shift: PULSES and STEPS are swapped for the STRIDE and PHASE knobs (§6.3). Not saved: a patch always opens
	// with Shift off. Written on the audio thread, read by the widget.
	std::atomic<bool> shiftOn{false};

	// Context-menu options (saved with the patch). Atomic: the menu writes them on the UI thread while process() reads.
	std::atomic<bool> pulsesRelative{false}; // PULSES spans 0..Steps instead of 0..16 (§3)
	std::atomic<bool> resetRerolls{false};   // in RANDOM, a reset also re-rolls the ranking (§6.1)
	std::atomic<int> alignMode{1};           // clock/gate alignment: 0 off, 1 = 1 ms, 2 = 2 ms (§4.2)
	int alignApplied = -1;         // audio thread: the setting and rate the delay line was last set for
	float alignRate = 0.f;
	std::atomic<moire::CvScale> plsScale{moire::CvScale::CONTINUOUS}; // PULSES CV: 10 V = full range, or 1 semitone per pulse (§7)
	std::atomic<moire::CvScale> phsScale{moire::CvScale::CONTINUOUS}; // PHASE CV: 10 V = one rotation, or 1 semitone per step (§7)
	// Requests from the UI thread, applied at the start of process()
	std::atomic<bool> rerollRequest{false};
	std::atomic<int> shiftRequest{-1}; // -1 none, 0 off, 1 on

	// Effective values for the tooltips, published from the audio thread every light update.
	std::atomic<int> uiP{8}, uiS{moire::MAX_LEN}, uiStride{1}, uiPhase{0}; // channel 1
	std::atomic<int> uiChannels{1};

	// lights
	dsp::ClockDivider lightDiv;
	double time = 0.0;               // for blinking
	float flashLeft = 0.f;           // cycle LED flash, seconds left
	float peakA = 0.f, peakB = 0.f;  // |output| peak since the last light update
	float pillA = 0.f, pillB = 0.f;

	Moire() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// Display units are the knob's own count, so typing a value sets the knob as expected.
		constexpr float LEN = moire::MAX_LEN;
		configParam<PulsesQuantity>(PULSES_PARAM, 0.f, 1.f, 0.5f, "Pulses", "", 0.f, LEN);
		configParam<StepsQuantity>(STEPS_PARAM, 0.f, 1.f, 1.f, "Steps", "", 0.f, LEN - 1.f, 1.f);
		configParam<StrideQuantity>(STRIDE_PARAM, 1.f, LEN, 1.f, "Stride");
		paramQuantities[STRIDE_PARAM]->snapEnabled = true;
		configParam<PhaseQuantity>(PHASE_PARAM, 0.f, 1.f, 0.f, "Phase");
		configSwitch(PATTERN_PARAM, 0.f, 2.f, 1.f, "Pattern", {"Burst", "Euclid", "Random"});
		configSwitch(ROUTE_PARAM, 0.f, 2.f, 1.f, "Route", {"Accent (B gets every gate)", "Split (A/B)", "Swap (B/A)"});
		configButton(RESET_PARAM, "Reset (hold 2 s: Shift on/off)");
		// Polyphonic (SPEC §2.1): a mono cable applies to every channel, a poly cable channel by channel.
		configInput(GATE_INPUT, "Gate (polyphonic)");
		configInput(CLOCK_INPUT, "Clock (normalled to Gate; patched alone, its pulses are routed to A/B; mono: all channels, poly: per channel)");
		configInput(RESET_INPUT, "Reset (mono: all channels, poly: per channel)");
		configInput(FLIP_INPUT, "Flip (while high, A and B trade places; mono: all channels, poly: per channel)");
		configInput(PULSES_INPUT, "Pulses CV (mono: all channels, poly: per channel)");
		configInput(PHASE_INPUT, "Phase CV (mono: all channels, poly: per channel)");
		configOutput(A_OUTPUT, "A (pattern steps; polyphonic, as many channels as the widest input)");
		configOutput(B_OUTPUT, "B (the other steps; every gate in Accent; polyphonic)");
		configBypass(GATE_INPUT, A_OUTPUT); // documentation only: processBypass() below does the routing
		for (int i = 0; i < moire::MAX_LEN; i++) configLight(STEP_LIGHT + i, string::f("Step %d", i + 1));
		configLight(A_LIGHT, "A output");
		configLight(B_LIGHT, "B output");
		configLight(CYCLE_LIGHT, "Cycle start / Shift");

		rank = moire::newRank([] { return random::uniform(); });
		lightDiv.setDivision(64);
	}

	// Initialize: knobs and switches back to default (Rack), power-on state, fresh ranking, menu options to default.
	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		poly = moire::Poly{};
		rank = moire::newRank([] { return random::uniform(); });
		button = moire::ResetButton{};
		for (int c = 0; c < NCH; c++) clearChannel(c);
		started = false;
		wasClockMode = false;
		shiftOn = false;
		pulsesRelative = resetRerolls = false;
		alignMode = 1;
		plsScale = phsScale = moire::CvScale::CONTINUOUS;
		// Lights start dark at once instead of fading out (C++ review L7)
		flashLeft = peakA = peakB = pillA = pillB = 0.f;
	}

	// Randomize: Rack moves the knobs (Stride and Phase too). New random ranking too.
	void onRandomize(const RandomizeEvent& e) override {
		Module::onRandomize(e);
		rerollRequest = true;
	}

	// Knobs and switches (Stride and Phase included) are saved by Rack. Here: what they don't show (SPEC §9).
	// The cycle position and Shift are not saved, so a loaded patch starts with reset armed and Shift off (§10).
	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "dataVersion", json_integer(DATA_VERSION));
		json_t* jrank = json_array();
		for (uint8_t v : rank) json_array_append_new(jrank, json_integer(v));
		json_object_set_new(root, "rank", jrank);
		json_object_set_new(root, "pulsesRelative", json_boolean(pulsesRelative));
		json_object_set_new(root, "resetRerolls", json_boolean(resetRerolls));
		json_object_set_new(root, "align", json_integer(alignMode));
		json_object_set_new(root, "pulsesCv", json_integer(static_cast<int>(plsScale.load())));
		json_object_set_new(root, "phaseCv", json_integer(static_cast<int>(phsScale.load())));
		return root;
	}

	// Missing keys keep their current values. Branch on the version here when the format changes.
	void dataFromJson(json_t* root) override {
		int version = static_cast<int>(json_integer_value(json_object_get(root, "dataVersion"))); // 0 if missing
		(void)version;
		json_t* jrank = json_object_get(root, "rank");
		if (json_array_size(jrank) == moire::MAX_LEN) {
			moire::Rank r;
			bool ok = true;
			for (int i = 0; i < moire::MAX_LEN; i++) {
				json_int_t v = json_integer_value(json_array_get(jrank, i));
				ok &= v >= 0 && v < moire::MAX_LEN;
				r[i] = static_cast<std::uint8_t>(ok ? v : 0);
			}
			if (ok && moire::isRank(r)) rank = r; // otherwise keep the fresh random ranking
		}
		auto flag = [&](const char* key, std::atomic<bool>& out) {
			if (json_t* j = json_object_get(root, key)) out = json_is_true(j);
		};
		flag("pulsesRelative", pulsesRelative);
		flag("resetRerolls", resetRerolls);
		if (json_t* j = json_object_get(root, "align")) { json_int_t v = json_integer_value(j); alignMode = v < 0 ? 0 : v > 2 ? 2 : static_cast<int>(v); }
		auto scale = [&](const char* key, std::atomic<moire::CvScale>& out) {
			if (json_t* j = json_object_get(root, key)) out = json_integer_value(j) == 1 ? moire::CvScale::STEPPED : moire::CvScale::CONTINUOUS;
		};
		scale("pulsesCv", plsScale);
		scale("phaseCv", phsScale);
	}

	// Menu options as read once per sample, so every channel sees the same values.
	struct Options { bool pulsesRelative; moire::CvScale pls, phs; };

	// Parameters for channel c: knobs and switches are shared, PULSES CV, PHASE CV and FLIP are per channel (§2.1).
	moire::Params resolve(int c, moire::Pattern pattern, moire::Route out, bool flipHigh, const Options& o) {
		moire::Params p;
		p.pattern = pattern;
		p.S = moire::stepsFrom(params[STEPS_PARAM].getValue());
		p.P = moire::pulsesFrom(params[PULSES_PARAM].getValue(), inputs[PULSES_INPUT].getPolyVoltage(c), p.S, o.pulsesRelative, o.pls);
		p.phase = moire::phaseFrom(moire::phaseKnob(params[PHASE_PARAM].getValue()), inputs[PHASE_INPUT].getPolyVoltage(c), p.S, o.phs);
		p.stride = moire::strideFrom(params[STRIDE_PARAM].getValue());
		p.swap = moire::swapFor(out, flipHigh);
		p.rank = rank;
		return p;
	}

	// A channel that drops out is cleared, so it comes back from power-on state (§2.1). Poly::resize clears its engine.
	void clearChannel(int c) {
		gateT[c].reset(); clkT[c].reset(); rstT[c].reset(); flipT[c].reset();
		delay[c].clear();
	}

	void triggersLow(int c) {
		gateT[c].process(0.f, TH_OFF, TH_ON); clkT[c].process(0.f, TH_OFF, TH_ON);
		rstT[c].process(0.f, CTL_OFF, CTL_ON); flipT[c].process(0.f, CTL_OFF, CTL_ON);
	}

	void applyAlign(int mode, float sampleRate) {
		static constexpr float seconds[3] = {0.f, 0.001f, 0.002f};
		for (int c = 0; c < NCH; c++) delay[c].setTime(seconds[clamp(mode, 0, 2)], sampleRate);
		alignApplied = mode;
		alignRate = sampleRate;
	}

	void process(const ProcessArgs& args) override {
		auto rng = [] { return random::uniform(); };
		int sr = shiftRequest.exchange(-1);
		if (sr >= 0) shiftOn = sr == 1;
		int am = alignMode.load();
		if (am != alignApplied || args.sampleRate != alignRate) applyAlign(am, args.sampleRate);

		// Channel count: the widest input (§2.1). Channels that dropped out are cleared.
		int C = moire::polyChannels({inputs[GATE_INPUT].getChannels(), inputs[CLOCK_INPUT].getChannels(),
			inputs[RESET_INPUT].getChannels(), inputs[FLIP_INPUT].getChannels(),
			inputs[PULSES_INPUT].getChannels(), inputs[PHASE_INPUT].getChannels()});
		int prevC = poly.resize(C);
		for (int c = C; c < prevC; c++) clearChannel(c);
		// A channel that appears after the first sample may bring a gate that is already high: that counts as a rise
		// (§2.1). A cleared trigger would take it as the level at load and miss it, so start the new triggers low.
		if (started) for (int c = prevC; c < C; c++) triggersLow(c);
		started = true;

		// CLK alone is the gate stream (gate generator, SPEC §4.4): plain gate mode on the clock. Modes are shared.
		bool gatePatched = inputs[GATE_INPUT].isConnected();
		bool clockMode = gatePatched && inputs[CLOCK_INPUT].isConnected();
		bool enteringClockMode = clockMode && !wasClockMode;
		wasClockMode = clockMode;
		Input& gateSrc = inputs[gatePatched ? GATE_INPUT : CLOCK_INPUT];

		moire::ResetButton::Event be = button.process(args.sampleTime, params[RESET_PARAM].getValue() > 0.5f);
		if (be.toggleShift) shiftOn = !shiftOn;
		moire::Pattern pattern = patternFrom(params[PATTERN_PARAM].getValue());
		moire::Route out = routeFrom(params[ROUTE_PARAM].getValue());

		// Resets first, for every channel, so a shared re-roll happens once and before any channel steps (§2.1, §6.1).
		bool edge[NCH], reset[NCH];
		for (int c = 0; c < C; c++)
			edge[c] = rstT[c].processEvent(inputs[RESET_INPUT].getPolyVoltage(c), CTL_OFF, CTL_ON) == dsp::SchmittTrigger::TRIGGERED;
		poly.resets(reset, edge, be.reset, rerollRequest.exchange(false), resetRerolls, pattern, rank, rng);

		const Options opt{pulsesRelative.load(std::memory_order_relaxed), plsScale.load(std::memory_order_relaxed),
			phsScale.load(std::memory_order_relaxed)};
		moire::Params p0;
		for (int c = 0; c < C; c++) {
			moire::Engine& eng = poly.eng[c];
			eng.elapse(args.sampleTime);
			float gateIn = gateSrc.getPolyVoltage(c);
			// Entering clock mode: the delayed copy would replay edges already seen undelayed, so hold the current level.
			if (enteringClockMode) delay[c].fill(gateIn);
			float delayed = delay[c].process(gateIn); // always fed, so it is never stale
			float gate = clockMode ? delayed : gateIn;

			flipT[c].process(inputs[FLIP_INPUT].getPolyVoltage(c), CTL_OFF, CTL_ON);
			moire::Params p = resolve(c, pattern, out, flipT[c].isHigh(), opt);

			// Order within a sample: reset, then CLK, then GATE (SPEC §4.2).
			bool stepped = false, lateReset = false;
			if (reset[c]) lateReset = eng.reset(p);
			if (clkT[c].processEvent(inputs[CLOCK_INPUT].getPolyVoltage(c), TH_OFF, TH_ON) == dsp::SchmittTrigger::TRIGGERED && clockMode) {
				eng.stepEvent(p);
				stepped = true;
			}
			auto ev = gateT[c].processEvent(gate, TH_OFF, TH_ON);
			if (ev == dsp::SchmittTrigger::TRIGGERED) {
				eng.gateRise(p, clockMode);
				stepped |= !clockMode;
			}
			else if (ev == dsp::SchmittTrigger::UNTRIGGERED) eng.gateFall(p);
			eng.settle(p);

			moire::Gates g = moire::outputs(eng.routeA, out);
			float a = g.a ? gate : 0.f, b = g.b ? gate : 0.f;
			outputs[A_OUTPUT].setVoltage(a, c);
			outputs[B_OUTPUT].setVoltage(b, c);
			peakA = std::max(peakA, std::fabs(a));
			peakB = std::max(peakB, std::fabs(b));
			if (c == 0) { // the panel shows channel 1
				if ((stepped || lateReset) && eng.k == 0) flashLeft = 0.09f; // cycle position 0
				p0 = p;
			}
		}
		outputs[A_OUTPUT].setChannels(C);
		outputs[B_OUTPUT].setChannels(C);

		if (lightDiv.process()) updateLights(p0, C, args.sampleTime * lightDiv.getDivision());
	}

	// Bypassed: every gate passes on A; B is silent (SPEC §10). GATE, or CLK when GATE is unpatched (gate generator).
	// Rack's default processBypass can't express "GATE if patched, else CLK", so this replaces it.
	void processBypass(const ProcessArgs& args) override {
		Input& in = inputs[inputs[GATE_INPUT].isConnected() ? GATE_INPUT : CLOCK_INPUT];
		int ch = in.getChannels();
		for (int c = 0; c < ch; c++) outputs[A_OUTPUT].setVoltage(in.getVoltage(c), c);
		outputs[A_OUTPUT].setChannels(ch); // B stays as Rack left it on bypass: silent
	}

	// p: channel 1's parameters. Step and cycle LEDs show channel 1; the pills show the peak over all channels.
	void updateLights(const moire::Params& p, int channels, float dt) {
		time += dt;
		bool blink160 = std::fmod(time, 0.32) < 0.16, blink220 = std::fmod(time, 0.44) < 0.22;

		uiP.store(p.P, std::memory_order_relaxed);
		uiS.store(p.S, std::memory_order_relaxed);
		uiStride.store(p.stride, std::memory_order_relaxed);
		uiPhase.store(p.phase, std::memory_order_relaxed);
		uiChannels.store(channels, std::memory_order_relaxed);

		moire::Steps pat = moire::pattern(p.pattern, p.S, p.P, p.phase, p.rank);
		for (int i = 0; i < moire::MAX_LEN; i++)
			lights[STEP_LIGHT + i].setBrightness(moire::stepLight(i, pat, p, poly.eng[0], blink160));

		// Pills: brightness follows the output voltage, held with a short fade so 1 ms triggers show.
		float fade = std::exp(-dt / 0.06f);
		auto pill = [&](float& lvl, float& peak) {
			float target = peak > 1e-3f ? std::min(1.f, peak / 8.f + 0.15f) : 0.f;
			lvl = std::max(target, lvl * fade);
			peak = 0.f;
			return lvl;
		};
		lights[A_LIGHT].setBrightness(pill(pillA, peakA));
		lights[B_LIGHT].setBrightness(pill(pillB, peakB));

		// Cycle LED: flash at position 0 > blink while Shift is on > dim while the button is held.
		flashLeft = std::max(0.f, flashLeft - dt);
		float c = flashLeft > 0.f ? 1.f
		        : shiftOn ? (blink220 ? 0.8f : 0.f)
		        : button.holding() ? 0.3f : 0.f;
		lights[CYCLE_LIGHT].setBrightness(c);
	}
};

// With a poly cable the tooltips show channel 1, like the LEDs (SPEC §2.1).
const char* ch1Note(Moire* m) { return m->uiChannels.load(std::memory_order_relaxed) > 1 ? " (channel 1)" : ""; }

std::string PulsesQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	return string::f("Pulses: %d of %d%s", m->uiP.load(std::memory_order_relaxed), m->uiS.load(std::memory_order_relaxed), ch1Note(m));
}

// In relative mode the knob's count runs 0..Steps, so the value box shows and takes that count.
float PulsesQuantity::scale() {
	Moire* m = dynamic_cast<Moire*>(module);
	return static_cast<float>(m && m->pulsesRelative ? m->uiS.load(std::memory_order_relaxed) : moire::MAX_LEN);
}
float PulsesQuantity::getDisplayValue() { return getValue() * scale(); }
void PulsesQuantity::setDisplayValue(float v) { setValue(v / scale()); }

std::string StepsQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	return string::f("Steps: %d", m->uiS.load(std::memory_order_relaxed));
}

std::string StrideQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	int N = m->uiStride.load(std::memory_order_relaxed), S = m->uiS.load(std::memory_order_relaxed);
	int eff = moire::effectiveStride(N, S);
	return eff == N ? string::f("Stride: %d", N) : string::f("Stride: %d (acts as %d at %d steps)", N, eff, S);
}

float PhaseQuantity::steps() {
	Moire* m = dynamic_cast<Moire*>(module);
	return static_cast<float>(m ? m->uiS.load(std::memory_order_relaxed) : moire::MAX_LEN);
}
// Aim for the middle of the step, so φ = ⌊f·S⌋ gives back the typed count.
void PhaseQuantity::setDisplayValue(float v) {
	if (!std::isfinite(v)) return;
	int S = static_cast<int>(steps());
	int n = (static_cast<int>(std::round(clamp(v, -1e6f, 1e6f))) % S + S) % S;
	setValue((n + 0.5f) / S);
}
std::string PhaseQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	return string::f("Phase: %d of %d steps%s", m->uiPhase.load(std::memory_order_relaxed), m->uiS.load(std::memory_order_relaxed), ch1Note(m));
}

std::shared_ptr<window::Svg> art(const char* name) {
	return Svg::load(asset::plugin(pluginInstance, std::string("res/Moire/") + name));
}

// Each jack, knob and switch has its own art with the nut turned to its own angle (tools/Moire/panel.py), numbered N.
template <int N>
struct Jack : SvgPort {
	Jack() { setSvg(art(string::f("Jack_%d.svg", N).c_str())); }
};

// Rack's Befaco tiny knob with Moire's own back. Shift knobs (Stride, Phase) have an amber cap and sit on top of
// PULSES and STEPS; MoireWidget::step() shows one of each pair (Iroi-style, SPEC §6.3).
template <int N, bool SHIFT = false>
struct NutKnob : BefacoTinyKnob {
	NutKnob() {
		setSvg(art(SHIFT ? "KnobPointerShift.svg" : "KnobPointer.svg"));
		bg->setSvg(art(string::f(SHIFT ? "KnobBgShift_%d.svg" : "KnobBg_%d.svg", N).c_str()));
	}
};

// Chrome 3-position toggle (Rack's Befaco switch, recoloured, on its side). Frame index = value; value 0 = lever left.
template <int N>
struct Toggle3 : SvgSwitch {
	Toggle3() {
		for (int i = 0; i < 3; i++) addFrame(art(string::f("ChromeSwitch%d_%d.svg", N, i).c_str()));
		// Rack sizes the shadow disc from the width, which is now the long side. Size it like the PJ301M's instead:
		// 1.4% wider than the bezel (the bezel is 91.1% of the short side), centred, and 10% of itself down.
		float d = box.size.y * 0.911f * 1.014f;
		shadow->box.size = Vec(d, d);
		shadow->box.pos = Vec((box.size.x - d) / 2, d * 0.10f);
	}
};

// Step LEDs: warm white on a dark lens.
struct StepLight : GrayModuleLightWidget {
	StepLight() {
		addBaseColor(nvgRGB(0xff, 0xe7, 0xb0));
		bgColor = nvgRGB(0x2c, 0x2a, 0x27);
	}
};

// The RESET button's cap is the cycle LED.
struct CapLight : StepLight {
	CapLight() {
		bgColor = nvgRGB(0x47, 0x47, 0x4c);
		borderColor = nvgRGBA(0, 0, 0, 0);
		box.size = mm2px(Vec(5.2f, 5.2f));
	}
};

struct MoireButton : SvgSwitch {
	ModuleLightWidget* light;
	MoireButton() {
		momentary = true;
		shadow->opacity = 0.f;
		addFrame(art("Button_0.svg"));
		addFrame(art("Button_1.svg"));
		light = new CapLight;
		light->box.pos = box.size.div(2).minus(light->box.size.div(2));
		addChild(light);
	}
	ModuleLightWidget* getLight() { return light; }
};

// Backlit pill window above an output: the label is printed over a window lit from behind,
// so the letter is drawn on top of both the unlit and the lit window.
struct PillLight : ModuleLightWidget {
	std::shared_ptr<window::Svg> letter, lit;
	PillLight() {
		addBaseColor(nvgRGB(0xff, 0xc1, 0x4d));
		bgColor = nvgRGB(0x8e, 0x89, 0x7f);
		box.size = mm2px(Vec(4.6f, 2.3f));
	}
	void drawBackground(const DrawArgs& args) override { // unlit window with the letter printed on it
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, box.size.y / 2);
		nvgFillColor(args.vg, bgColor);
		nvgFill(args.vg);
		if (letter && letter->handle) window::svgDraw(args.vg, letter->handle);
	}
	// Rack's halo is round; this one is a rounded-rect glow that follows the pill (about 1.2 x its height around it).
	void drawHalo(const DrawArgs& args) override {
		float halo = settings::haloBrightness;
		if (args.fb || halo == 0.f || color.a <= 0.f) return;
		float pad = box.size.y * 1.2f;
		NVGcolor ic = color;
		ic.a *= halo;
		NVGpaint paint = nvgBoxGradient(args.vg, 0, 0, box.size.x, box.size.y, box.size.y / 2, pad, ic, nvgRGBA(0, 0, 0, 0));
		nvgBeginPath(args.vg);
		nvgRect(args.vg, -pad, -pad, box.size.x + 2 * pad, box.size.y + 2 * pad);
		nvgFillPaint(args.vg, paint);
		nvgFill(args.vg);
	}
	// Rack adds lights onto what's below, so the lit window has the letter cut out of it.
	void drawLight(const DrawArgs& args) override {
		if (color.a <= 0.f || !lit || !lit->handle) return;
		nvgSave(args.vg);
		nvgGlobalAlpha(args.vg, color.a);
		window::svgDraw(args.vg, lit->handle);
		nvgRestore(args.vg);
	}
};
template <char S>
struct Pill : PillLight {
	Pill() {
		letter = art(S == 'A' ? "PillA.svg" : "PillB.svg");
		lit = art(S == 'A' ? "PillA_lit.svg" : "PillB_lit.svg");
	}
};

struct MoireWidget : ModuleWidget {
	ParamWidget *pulsesKnob, *lengthKnob, *strideKnob, *phaseKnob;

	MoireWidget(Moire* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Moire/Moire.svg")));

		using namespace layout;
		auto mm = [](float x, float y) { return mm2px(Vec(x, y)); };
		addChild(createLightCentered<Pill<'A'>>(mm(JACK_X[0], PILL_Y), module, Moire::A_LIGHT));
		addChild(createLightCentered<Pill<'B'>>(mm(JACK_X[1], PILL_Y), module, Moire::B_LIGHT));
		addOutput(createOutputCentered<Jack<0>>(mm(JACK_X[0], JACK_Y[0]), module, Moire::A_OUTPUT));
		addOutput(createOutputCentered<Jack<1>>(mm(JACK_X[1], JACK_Y[0]), module, Moire::B_OUTPUT));
		addInput(createInputCentered<Jack<2>>(mm(JACK_X[0], JACK_Y[1]), module, Moire::GATE_INPUT));
		addInput(createInputCentered<Jack<3>>(mm(JACK_X[1], JACK_Y[1]), module, Moire::CLOCK_INPUT));
		addInput(createInputCentered<Jack<4>>(mm(JACK_X[0], JACK_Y[2]), module, Moire::RESET_INPUT));
		addInput(createInputCentered<Jack<5>>(mm(JACK_X[1], JACK_Y[2]), module, Moire::FLIP_INPUT));
		addInput(createInputCentered<Jack<6>>(mm(JACK_X[0], JACK_Y[3]), module, Moire::PULSES_INPUT));
		addInput(createInputCentered<Jack<7>>(mm(JACK_X[1], JACK_Y[3]), module, Moire::PHASE_INPUT));

		for (int i = 0; i < moire::MAX_LEN; i++) // 4x4, left to right, top to bottom
			addChild(createLightCentered<SmallLight<StepLight>>(
				mm(LED_X0 + LED_PITCH_X * (i % 4), LED_Y0 + LED_PITCH_Y * (i / 4)), module, Moire::STEP_LIGHT + i));

		addParam(createParamCentered<Toggle3<0>>(mm(SWITCH_X[0], SWITCH_Y), module, Moire::PATTERN_PARAM));
		addParam(createParamCentered<Toggle3<1>>(mm(SWITCH_X[1], SWITCH_Y), module, Moire::ROUTE_PARAM));
		pulsesKnob = createParamCentered<NutKnob<0>>(mm(KNOB_X[0], KNOB_Y[0]), module, Moire::PULSES_PARAM);
		lengthKnob = createParamCentered<NutKnob<1>>(mm(KNOB_X[1], KNOB_Y[1]), module, Moire::STEPS_PARAM);
		strideKnob = createParamCentered<NutKnob<0, true>>(mm(KNOB_X[0], KNOB_Y[0]), module, Moire::STRIDE_PARAM);
		phaseKnob = createParamCentered<NutKnob<1, true>>(mm(KNOB_X[1], KNOB_Y[1]), module, Moire::PHASE_PARAM);
		strideKnob->visible = phaseKnob->visible = false;
		addParam(pulsesKnob);
		addParam(lengthKnob);
		addParam(strideKnob);
		addParam(phaseKnob);
		// RESET: dark ring with a grey edge; its cap is the cycle LED
		addParam(createLightParamCentered<MoireButton>(mm(BUTTON_X, BUTTON_Y), module, Moire::RESET_PARAM, Moire::CYCLE_LIGHT));
	}

	// Shift on: the amber STRIDE and PHASE knobs replace PULSES and STEPS. Each knob always shows its own value.
	void step() override {
		Moire* m = getModule<Moire>();
		bool shift = m && m->shiftOn.load(std::memory_order_relaxed);
		pulsesKnob->visible = lengthKnob->visible = !shift;
		strideKnob->visible = phaseKnob->visible = shift;
		ModuleWidget::step();
	}

	void appendContextMenu(Menu* menu) override {
		Moire* m = getModule<Moire>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Shift (knobs show Stride and Phase)", "",
			[=] { return m->shiftOn.load(); },
			[=](bool on) { m->shiftRequest = on ? 1 : 0; }));
		menu->addChild(createMenuItem("Re-roll random pattern", "", [=] { m->rerollRequest = true; }));
		menu->addChild(createBoolMenuItem("Reset also re-rolls (Random)", "",
			[=] { return m->resetRerolls.load(); },
			[=](bool on) { m->resetRerolls = on; }));
		menu->addChild(createIndexSubmenuItem("Pulses range", {"0–16 (absolute)", "0–Steps (relative)"},
			[=] { return m->pulsesRelative ? 1 : 0; },
			[=](size_t i) { m->pulsesRelative = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Clock/gate alignment", {"Off", "1 ms", "2 ms (hardware)"},
			[=] { return static_cast<size_t>(m->alignMode.load()); },
			[=](size_t i) { m->alignMode = static_cast<int>(i); }));
		menu->addChild(createIndexSubmenuItem("Pulses CV", {"Continuous (10 V = full range)", "Stepped (1 semitone per pulse)"},
			[=] { return static_cast<size_t>(m->plsScale.load()); },
			[=](size_t i) { m->plsScale = i == 1 ? moire::CvScale::STEPPED : moire::CvScale::CONTINUOUS; }));
		menu->addChild(createIndexSubmenuItem("Phase CV", {"Continuous (10 V = one rotation)", "Stepped (1 semitone per step)"},
			[=] { return static_cast<size_t>(m->phsScale.load()); },
			[=](size_t i) { m->phsScale = i == 1 ? moire::CvScale::STEPPED : moire::CvScale::CONTINUOUS; }));
	}
};

} // namespace

Model* modelMoire = createModel<Moire, MoireWidget>("Moire");
