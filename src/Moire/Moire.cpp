// Moire: Rack plumbing around the pure engine in engine.hpp (docs/Moire/SPEC.md).
#include "plugin.hpp"
#include "engine.hpp"
#include "layout.hpp"

// Everything but modelMoire stays local to this file, so other modules can reuse names like Toggle3 or StepLight.
namespace {

static constexpr float TH_ON = 0.4f, TH_OFF = 0.2f;    // GATE and CLK: low, so quiet velocity gates count (SPEC §2)
static constexpr float CTL_ON = 1.f, CTL_OFF = 0.1f;    // RESET and FLIP: Rack's standard trigger thresholds

// 3-position switches: value 2 draws the lever left, 0 right.
// PATTERN left to right: Burst, Euclid, Random. ROUTE left to right: Accent, Split (centre, default), Swap.
static moire::Pattern patternFrom(float v) { return (moire::Pattern)(2 - (int)std::round(v)); }
static moire::Route routeFrom(float v) {
	static const moire::Route byValue[3] = {moire::ROUTE_SWAP, moire::ROUTE_SPLIT, moire::ROUTE_ACCENT};
	return byValue[clamp((int)std::round(v), 0, 2)];
}

// Tooltips show the effective values (stored value + CV), defined after Moire.
// The right-click value box shows the knob's count as a whole number (the knob itself stays continuous).
struct CountQuantity : ParamQuantity {
	std::string getDisplayValueString() override { return string::f("%d", (int)std::round(getDisplayValue())); }
};
struct PulsesQuantity : CountQuantity {
	std::string getString() override;
	float scale();
	float getDisplayValue() override;
	void setDisplayValue(float v) override;
};
struct StepsQuantity : CountQuantity { std::string getString() override; };

struct Moire : Module {
	enum ParamId { PULSES_PARAM, STEPS_PARAM, PATTERN_PARAM, ROUTE_PARAM, RESET_PARAM, PARAMS_LEN };
	enum InputId { GATE_INPUT, CLOCK_INPUT, RESET_INPUT, FLIP_INPUT, PULSES_INPUT, PHASE_INPUT, INPUTS_LEN };
	enum OutputId { A_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(STEP_LIGHT, 16), A_LIGHT, B_LIGHT, CYCLE_LIGHT, LIGHTS_LEN };

	moire::Engine eng;
	moire::Controls ctl;
	moire::DelayLine delay;
	moire::Params cur;               // last resolved params, read by the tooltips
	dsp::SchmittTrigger gateT, clkT, rstT, flipT;
	std::atomic<bool> kbdShift{false}; // keyboard Shift held while dragging a knob (§6.3)

	// Context-menu options (saved with the patch)
	bool pulsesRelative = false; // PULSES spans 0..Steps instead of 0..16 (§3)
	bool resetRerolls = false;   // in RANDOM, a reset also re-rolls the ranking (§6.1)
	moire::CvScale plsScale = moire::CV_CONTINUOUS; // PULSES CV: 10 V = full range, or 1 semitone per pulse (§7)
	moire::CvScale phsScale = moire::CV_CONTINUOUS; // PHASE CV: 10 V = one rotation, or 1 semitone per step (§7)
	// Requests from the UI thread, applied at the start of process()
	std::atomic<bool> rerollRequest{false};
	std::atomic<int> shiftRequest{-1}; // -1 none, 0 off, 1 on

	// lights
	dsp::ClockDivider lightDiv;
	double time = 0.0;               // for blinking
	float flashLeft = 0.f;           // cycle LED flash, seconds left
	float peakA = 0.f, peakB = 0.f;  // |output| peak since the last light update
	float pillA = 0.f, pillB = 0.f;

	Moire() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// Display units are the knob's own count, so typing a value sets the knob as expected.
		configParam<PulsesQuantity>(PULSES_PARAM, 0.f, 1.f, 0.5f, "Pulses", "", 0.f, 16.f);
		configParam<StepsQuantity>(STEPS_PARAM, 0.f, 1.f, 1.f, "Steps", "", 0.f, 15.f, 1.f);
		configSwitch(PATTERN_PARAM, 0.f, 2.f, 1.f, "Pattern", {"Random", "Euclid", "Burst"});
		configSwitch(ROUTE_PARAM, 0.f, 2.f, 1.f, "Route", {"Swap (B/A)", "Split (A/B)", "Accent (B gets every gate)"});
		configButton(RESET_PARAM, "Reset (hold 2 s: Shift)");
		configInput(GATE_INPUT, "Gate");
		configInput(CLOCK_INPUT, "Clock (normalled to Gate; patched alone, its pulses are routed to A/B)");
		configInput(RESET_INPUT, "Reset");
		configInput(FLIP_INPUT, "Flip (while high, A and B trade places)");
		configInput(PULSES_INPUT, "Pulses CV");
		configInput(PHASE_INPUT, "Phase CV");
		configOutput(A_OUTPUT, "A (pattern steps)");
		configOutput(B_OUTPUT, "B (the other steps; every gate in Accent)");
		configBypass(GATE_INPUT, A_OUTPUT);

		ctl.sync(0.5f, 1.f);
		eng.rank = moire::newRank([] { return random::uniform(); });
		delay.setSampleRate(APP->engine->getSampleRate());
		lightDiv.setDivision(64);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { delay.setSampleRate(e.sampleRate); }

	// Initialize: knobs/switches back to default (Rack), stored values follow them, power-on state,
	// fresh ranking.
	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		ctl = moire::Controls{};
		ctl.sync(params[PULSES_PARAM].getValue(), params[STEPS_PARAM].getValue());
		eng = moire::Engine{};
		eng.rank = moire::newRank([] { return random::uniform(); });
		pulsesRelative = resetRerolls = false;
		plsScale = phsScale = moire::CV_CONTINUOUS;
	}

	// Randomize: Rack moves the knobs; the stored values jump to them (no catch-up). New random ranking too.
	void onRandomize(const RandomizeEvent& e) override {
		Module::onRandomize(e);
		ctl.sync(params[PULSES_PARAM].getValue(), params[STEPS_PARAM].getValue());
		rerollRequest = true;
	}

	// Knob and switch positions are saved by Rack. Here: what the knobs don't show (SPEC §9).
	// The cycle position is not saved, so a loaded patch starts with reset armed (§10).
	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* rank = json_array();
		for (uint8_t v : eng.rank) json_array_append_new(rank, json_integer(v));
		json_object_set_new(root, "rank", rank);
		json_object_set_new(root, "pulses", json_real(ctl.plsStored));
		json_object_set_new(root, "steps", json_real(ctl.stepsStored));
		json_object_set_new(root, "phase", json_real(ctl.phaseFrac));
		json_object_set_new(root, "stride", json_real(ctl.strideNorm));
		json_object_set_new(root, "catchPulses", json_boolean(ctl.catchPls));
		json_object_set_new(root, "catchSteps", json_boolean(ctl.catchSteps));
		json_object_set_new(root, "shiftLatched", json_boolean(ctl.latched));
		json_object_set_new(root, "pulsesRelative", json_boolean(pulsesRelative));
		json_object_set_new(root, "resetRerolls", json_boolean(resetRerolls));
		json_object_set_new(root, "pulsesCv", json_integer(plsScale));
		json_object_set_new(root, "phaseCv", json_integer(phsScale));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* rank = json_object_get(root, "rank");
		if (json_array_size(rank) == moire::MAX_LEN) {
			moire::Rank r;
			bool ok = true;
			for (int i = 0; i < moire::MAX_LEN; i++) {
				json_int_t v = json_integer_value(json_array_get(rank, i));
				ok &= v >= 0 && v < moire::MAX_LEN;
				r[i] = (uint8_t)(ok ? v : 0);
			}
			if (ok && moire::isRank(r)) eng.rank = r; // otherwise keep the fresh random ranking
		}
		auto num = [&](const char* key, float& out) {
			if (json_t* j = json_object_get(root, key)) out = moire::clamp01((float)json_number_value(j));
		};
		auto flag = [&](const char* key, bool& out) {
			if (json_t* j = json_object_get(root, key)) out = json_is_true(j);
		};
		num("pulses", ctl.plsStored);
		num("steps", ctl.stepsStored);
		num("phase", ctl.phaseFrac);
		num("stride", ctl.strideNorm);
		flag("catchPulses", ctl.catchPls);
		flag("catchSteps", ctl.catchSteps);
		flag("shiftLatched", ctl.latched);
		flag("pulsesRelative", pulsesRelative);
		flag("resetRerolls", resetRerolls);
		auto scale = [&](const char* key, moire::CvScale& out) {
			if (json_t* j = json_object_get(root, key)) out = json_integer_value(j) == 1 ? moire::CV_STEPPED : moire::CV_CONTINUOUS;
		};
		scale("pulsesCv", plsScale);
		scale("phaseCv", phsScale);
		ctl.primed = false; // first process() records the loaded knob positions, so loading isn't a turn
	}

	moire::Params resolve(moire::Route out, bool flipHigh) {
		moire::Params p;
		p.pattern = patternFrom(params[PATTERN_PARAM].getValue());
		p.S = moire::stepsFrom(ctl.stepsStored);
		p.P = moire::pulsesFrom(ctl.plsStored, inputs[PULSES_INPUT].getVoltage(), p.S, pulsesRelative, plsScale);
		p.phase = moire::phaseFrom(ctl.phaseFrac, inputs[PHASE_INPUT].getVoltage(), p.S, phsScale);
		p.stride = moire::strideFrom(ctl.strideNorm);
		p.swap = moire::swapFor(out, flipHigh);
		return p;
	}

	void process(const ProcessArgs& args) override {
		auto rng = [] { return random::uniform(); };
		if (rerollRequest.exchange(false)) eng.reroll(rng);
		int sr = shiftRequest.exchange(-1);
		if (sr >= 0) ctl.setLatched(sr == 1);
		eng.elapse(args.sampleTime);

		// CLK alone is the gate stream (gate generator, SPEC §4.4): plain gate mode on the clock.
		bool gatePatched = inputs[GATE_INPUT].isConnected();
		bool clockMode = gatePatched && inputs[CLOCK_INPUT].isConnected();
		float gateIn = inputs[gatePatched ? GATE_INPUT : CLOCK_INPUT].getVoltage();
		float delayed = delay.process(gateIn); // always fed, so it is never stale
		float gate = clockMode ? delayed : gateIn;

		bool buttonReset = ctl.process(args.sampleTime, params[RESET_PARAM].getValue() > 0.5f, kbdShift,
		                               params[PULSES_PARAM].getValue(), params[STEPS_PARAM].getValue());
		moire::Route out = routeFrom(params[ROUTE_PARAM].getValue());
		flipT.process(inputs[FLIP_INPUT].getVoltage(), CTL_OFF, CTL_ON);
		moire::Params p = resolve(out, flipT.isHigh());
		cur = p;

		// Order within a sample: reset, then CLK, then GATE (SPEC §4.2).
		bool stepped = false, lateReset = false;
		if (rstT.processEvent(inputs[RESET_INPUT].getVoltage(), CTL_OFF, CTL_ON) == dsp::SchmittTrigger::TRIGGERED || buttonReset) {
			if (resetRerolls && p.pattern == moire::RANDOM) eng.reroll(rng);
			lateReset = eng.reset(p);
		}
		if (clkT.processEvent(inputs[CLOCK_INPUT].getVoltage(), TH_OFF, TH_ON) == dsp::SchmittTrigger::TRIGGERED && clockMode) {
			eng.stepEvent(p);
			stepped = true;
		}
		auto ev = gateT.processEvent(gate, TH_OFF, TH_ON);
		if (ev == dsp::SchmittTrigger::TRIGGERED) {
			eng.gateRise(p, clockMode);
			stepped |= !clockMode;
		}
		else if (ev == dsp::SchmittTrigger::UNTRIGGERED) eng.gateFall(p);
		eng.settle(p);

		moire::Gates g = moire::outputs(eng.routeA, out);
		float a = g.a ? gate : 0.f, b = g.b ? gate : 0.f;
		outputs[A_OUTPUT].setVoltage(a);
		outputs[B_OUTPUT].setVoltage(b);

		if ((stepped || lateReset) && eng.k == 0) flashLeft = 0.09f; // cycle position 0
		peakA = std::max(peakA, std::fabs(a));
		peakB = std::max(peakB, std::fabs(b));
		if (lightDiv.process()) updateLights(p, args.sampleTime * lightDiv.getDivision());
	}

	void updateLights(const moire::Params& p, float dt) {
		time += dt;
		bool blink160 = std::fmod(time, 0.32) < 0.16, blink220 = std::fmod(time, 0.44) < 0.22;

		moire::Steps pat = moire::pattern(p.pattern, p.S, p.P, p.phase, eng.rank);
		for (int i = 0; i < 16; i++)
			lights[STEP_LIGHT + i].setBrightness(moire::stepLight(i, pat, p, eng, blink160));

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

		// Cycle LED: flash at position 0 > blink while Shift is latched > dim while Shift is held.
		flashLeft = std::max(0.f, flashLeft - dt);
		float c = flashLeft > 0.f ? 1.f
		        : ctl.latched ? (blink220 ? 0.8f : 0.f)
		        : (ctl.held || kbdShift) ? 0.3f : 0.f;
		lights[CYCLE_LIGHT].setBrightness(c);
	}
};

static const char* CATCH_NOTE = " (turn past stored value)";

std::string PulsesQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	int eff = moire::effectiveStride(m->cur.stride, m->cur.S);
	std::string stride = eff == m->cur.stride ? string::f("%d", eff)
	                                          : string::f("%d (acts as %d at %d steps)", m->cur.stride, eff, m->cur.S);
	return string::f("Pulses: %d of %d · Shift: Stride %s%s", m->cur.P, m->cur.S, stride.c_str(),
	                 m->ctl.catchPls ? CATCH_NOTE : "");
}

// In relative mode the knob's count runs 0..Steps, so the value box shows and takes that count.
float PulsesQuantity::scale() {
	Moire* m = dynamic_cast<Moire*>(module);
	return m && m->pulsesRelative ? (float)m->cur.S : (float)moire::MAX_LEN;
}
float PulsesQuantity::getDisplayValue() { return getValue() * scale(); }
void PulsesQuantity::setDisplayValue(float v) { setValue(v / scale()); }

std::string StepsQuantity::getString() {
	Moire* m = dynamic_cast<Moire*>(module);
	if (!m) return ParamQuantity::getString();
	return string::f("Steps: %d · Shift: Phase %d%s", m->cur.S, m->cur.phase, m->ctl.catchSteps ? CATCH_NOTE : "");
}

static std::shared_ptr<window::Svg> art(const char* name) {
	return Svg::load(asset::plugin(pluginInstance, std::string("res/Moire/") + name));
}

// Rack's Befaco tiny knob, reporting a held keyboard Shift while dragging (SPEC §6.3).
// No smoothing, so every value change lands while the Shift flag is still correct.
struct MoireKnob : BefacoTinyKnob {
	MoireKnob() { smooth = false; }
	void setShift(bool on) {
		if (Moire* m = dynamic_cast<Moire*>(module)) m->kbdShift = on;
	}
	bool shiftKey() { return APP->window->getMods() & GLFW_MOD_SHIFT; }
	void onDragStart(const DragStartEvent& e) override { setShift(shiftKey()); BefacoTinyKnob::onDragStart(e); }
	void onDragMove(const DragMoveEvent& e) override { setShift(shiftKey()); BefacoTinyKnob::onDragMove(e); }
	void onDragEnd(const DragEndEvent& e) override { BefacoTinyKnob::onDragEnd(e); setShift(false); }
};

// Each jack, knob and switch has its own art with the nut turned to its own angle (tools/Moire/panel.py), numbered N.
template <int N>
struct Jack : SvgPort {
	Jack() { setSvg(art(string::f("Jack_%d.svg", N).c_str())); }
};

template <int N>
struct NutKnob : MoireKnob {
	NutKnob() {
		setSvg(art("KnobPointer.svg"));
		bg->setSvg(art(string::f("KnobBg_%d.svg", N).c_str()));
	}
};

// Chrome 3-position toggle (Rack's Befaco switch, recoloured, on its side). Frame index = value; value 2 = lever left.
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

		for (int i = 0; i < 16; i++) // 4x4, left to right, top to bottom
			addChild(createLightCentered<SmallLight<StepLight>>(
				mm(LED_X0 + LED_PITCH_X * (i % 4), LED_Y0 + LED_PITCH_Y * (i / 4)), module, Moire::STEP_LIGHT + i));

		addParam(createParamCentered<Toggle3<0>>(mm(SWITCH_X[0], SWITCH_Y), module, Moire::PATTERN_PARAM));
		addParam(createParamCentered<Toggle3<1>>(mm(SWITCH_X[1], SWITCH_Y), module, Moire::ROUTE_PARAM));
		addParam(createParamCentered<NutKnob<0>>(mm(KNOB_X[0], KNOB_Y[0]), module, Moire::PULSES_PARAM));
		addParam(createParamCentered<NutKnob<1>>(mm(KNOB_X[1], KNOB_Y[1]), module, Moire::STEPS_PARAM));
		// RESET: dark ring with a grey edge; its cap is the cycle LED
		addParam(createLightParamCentered<MoireButton>(mm(BUTTON_X, BUTTON_Y), module, Moire::RESET_PARAM, Moire::CYCLE_LIGHT));
	}

	void appendContextMenu(Menu* menu) override {
		Moire* m = getModule<Moire>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Shift (knobs edit Stride and Phase)", "",
			[=] { return m->ctl.latched; },
			[=](bool on) { m->shiftRequest = on ? 1 : 0; }));
		menu->addChild(createMenuItem("Re-roll random pattern", "", [=] { m->rerollRequest = true; }));
		menu->addChild(createBoolPtrMenuItem("Reset also re-rolls (Random)", "", &m->resetRerolls));
		menu->addChild(createIndexSubmenuItem("Pulses range", {"0–16 (absolute)", "0–Steps (relative)"},
			[=] { return m->pulsesRelative ? 1 : 0; },
			[=](size_t i) { m->pulsesRelative = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Pulses CV", {"Continuous (10 V = full range)", "Stepped (1 semitone per pulse)"},
			[=] { return (size_t)m->plsScale; },
			[=](size_t i) { m->plsScale = i == 1 ? moire::CV_STEPPED : moire::CV_CONTINUOUS; }));
		menu->addChild(createIndexSubmenuItem("Phase CV", {"Continuous (10 V = one rotation)", "Stepped (1 semitone per step)"},
			[=] { return (size_t)m->phsScale; },
			[=](size_t i) { m->phsScale = i == 1 ? moire::CV_STEPPED : moire::CV_CONTINUOUS; }));
	}
};

} // namespace

Model* modelMoire = createModel<Moire, MoireWidget>("Moire");
