// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "rack_extensions/frame_sweep.hpp"
#include "dsp/radian.hpp"
#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace rack;

namespace {

constexpr int ratios[] = {-16, -8, -6, -4, -3, -2, 1, 2, 3, 4, 6, 8, 16};

const char* const patterns[] = {"Quadrature", "Harmonic", "Subharmonic", "Octaves", "Polyrhythm", "Pendulum"};

const char* const families[] = {"Classic", "Random", "Window"};

struct Radian : Module {
    enum Family { Classic, Random, Window };
    enum Params { RATE, RATIO, SPREAD, SHAPE, SKEW, CURVE, UNI, WARP, ORBIT, MODE, FAMILY, SEED, PARAMS };
    enum Inputs { CLOCK, RESET, FREEZE, ADDRESS, PITCH, WIDTH, MORPH, SYMMETRY, BEND, WARP_CV, ORBIT_CV, INPUTS };
    enum Outputs { A, B, C, D, PHASE, OUTPUTS };
    enum Lights { ENUMS(POSITION, 4), WAVE, PEAK, RESPONSE, DISTORTION, LIGHTS };
    Basis::DSP::Radian voices[PORT_MAX_CHANNELS];
    int active = 0;
    dsp::ClockDivider display;
    Basis::MotionHistory<4> phases;

    Radian() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        configParam(RATE, -10, 6, 0, "Free rate", " Hz", 2);
        configSwitch(RATIO, 0, 12, 6, "Clock ratio",
            {"/16", "/8", "/6", "/4", "/3", "/2", "x1", "x2", "x3", "x4", "x6", "x8", "x16"});
        configParam(SPREAD, 0, 1, 0.25f, "Phase between outputs", "°", 0, 360);
        configParam(SHAPE, -1, 1, -1, "Shape", "%", 0, 100);
        paramQuantities[SHAPE]->description =
            "Classic moves from sine through triangle to pulse. Random moves from smooth through linear to stepped. "
            "Window moves from rounded to triangular to flat gates.";
        configParam(SKEW, 0.01f, 0.99f, 0.5f, "Skew", "%", 0, 100);
        paramQuantities[SKEW]->description = "Window width, Classic peak position or Random transition midpoint.";
        configParam(CURVE, -1, 1, 0, "Curvature", "%", 0, 100);
        configSwitch(UNI, 0, 1, 0, "Output range", {"Bipolar (±5 V)", "Unipolar (0–10 V)"});
        configParam(WARP, -1, 1, 0, "Phase warp", "%", 0, 100);
        configParam(ORBIT, -1, 1, 0, "Orbit speed", "%", 0, 100);
        configSwitch(MODE, 0, Basis::DSP::Radian::Modes - 1, 0, "Output ratios",
            {"Quadrature  1 : 1 : 1 : 1", "Harmonic  1 : 2 : 3 : 4", "Subharmonic  1 : ½ : ⅓ : ¼",
             "Octaves  1 : 2 : 4 : 8", "Polyrhythm  2 : 3 : 5 : 7", "Pendulum  1 : -1 : 2 : -2"});
        configSwitch(FAMILY, Classic, Window, Classic, "Wave family", {families, families + 3});
        std::vector<std::string> seeds;
        for (int i = 1; i <= 16; ++i) seeds.push_back("Seed " + std::to_string(i));
        configSwitch(SEED, 0, 15, 0, "Random seed", seeds);
        configInput(WARP_CV, "Warp CV (20%/V)");
        configInput(ORBIT_CV, "Orbit CV (20%/V)");
        configInput(CLOCK, "Clock");
        configInput(RESET, "Reset");
        configInput(FREEZE, "Freeze phase");
        configInput(ADDRESS, "External phase (0–10 V)");
        configInput(PITCH, "Free rate (1 V/oct)");
        configInput(WIDTH, "Spread CV (36°/V)");
        configInput(MORPH, "Shape CV (20%/V)");
        configInput(SYMMETRY, "Skew CV (10%/V)");
        configInput(BEND, "Curve CV (20%/V)");
        for (int i = 0; i < 4; ++i)
            configOutput(A + i, std::string("Wave ") + char('A' + i));
        configOutput(PHASE, "Master phase (0–10 V)");
        display.setDivision(32);
        // The scope can draw before the first audio block arrives.
        lights[PEAK].setBrightness(0.5f);
        lights[RESPONSE].setBrightness(0.5f);
        lights[DISTORTION].setBrightness(0.5f);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        active = 0;
    }

    void dataFromJson(json_t* data) override {
        // Factory presets start in alignment even after a long Orbit sweep.
        if (json_is_true(json_object_get(data, "restart"))) active = 0;
    }

    void onRandomize(const RandomizeEvent&) override {
        // Keep Rate, Ratio, polarity and the running master phase intact.
        auto draw = [](float lo, float hi) { return lo + random::uniform() * (hi - lo); };
        using R = Basis::DSP::Radian;
        const int family = random::u32() % 3;
        const bool rhythmic = random::get<bool>();
        const bool relay = family == Window && rhythmic;
        const int slow[] = {R::Quadrature, R::Subharmonic, R::Pendulum};
        const int fast[] = {R::Harmonic, R::Octaves, R::Polyrhythm};
        const float spreads[] = {0.125f, 0.25f, 1.f / 3, 0.75f};
        params[FAMILY].setValue(family);
        params[SEED].setValue(random::u32() % 16);
        params[MODE].setValue(relay ? int(R::Quadrature) : (rhythmic ? fast : slow)[random::u32() % 3]);
        params[SPREAD].setValue(relay ? 0.75f : spreads[random::u32() % 4]);
        params[SHAPE].setValue(rhythmic ? (family == Classic ? draw(0.35f, 1.f) : 1.f)
                                          : draw(-1.f, 0.f));
        params[SKEW].setValue(relay ? draw(0.1f, 0.25f) : draw(0.25f, 0.75f));
        params[CURVE].setValue(draw(-0.65f, 0.65f));
        params[WARP].setValue(rhythmic ? 0.f : draw(-0.5f, 0.5f));
        params[ORBIT].setValue(rhythmic ? 0.f : draw(-0.55f, 0.55f));
        if (rhythmic)
            for (auto& voice : voices) voice.orbit = 0.;
    }

    int choice(int id) {
        return clamp(int(params[id].getValue() + 0.5f), 0, int(paramQuantities[id]->maxValue));
    }

    void process(const ProcessArgs& args) override {
        int count = 1;
        for (auto& input : inputs) count = std::max(count, input.getChannels());
        for (auto& output : outputs) output.setChannels(count);
        for (int c = active; c < count; ++c) voices[c] = {};
        active = count;

        const bool addressed = inputs[ADDRESS].isConnected();
        const bool clocked = inputs[CLOCK].isConnected();
        const int ratio = ratios[clamp(int(params[RATIO].getValue() + 0.5f), 0, 12)];
        const float bias = params[UNI].getValue() > 0.5f ? 0.f : -5.f;
        Basis::MotionHistory<4>::Sample positions;
        const bool refresh = display.process();
        const int mode = choice(MODE);
        const int family = choice(FAMILY);
        const int seed = family == Random ? choice(SEED) + 1 : 0;
        for (int c = 0; c < count; ++c) {
            auto cv = [&](int id) { return inputs[id].getPolyVoltage(c); };
            const double hz = addressed || clocked ? 0. : std::exp2(clamp(
                params[RATE].getValue() + cv(PITCH), -10.f, 6.f));
            const float orbit = clamp(params[ORBIT].getValue() + 0.2f * cv(ORBIT_CV), -1.f, 1.f);
            const float warp = clamp(params[WARP].getValue() + 0.2f * cv(WARP_CV), -1.f, 1.f);
            const double phase = voices[c].process(1. / args.sampleRate, hz, ratio,
                clocked, cv(CLOCK), addressed, cv(ADDRESS), cv(RESET), cv(FREEZE), orbit);
            const float spread = clamp(params[SPREAD].getValue() + 0.1f * cv(WIDTH), 0.f, 1.f);
            const float shape = clamp(params[SHAPE].getValue() + 0.2f * cv(MORPH), -1.f, 1.f);
            const float skew = clamp(params[SKEW].getValue() + 0.1f * cv(SYMMETRY), 0.01f, 0.99f);
            const float curve = clamp(params[CURVE].getValue() + 0.2f * cv(BEND), -1.f, 1.f);
            const Basis::DSP::Radian::Shape wave{shape, skew, curve, warp, seed, family == Window};
            for (int i = 0; i < 4; ++i) {
                const double p = voices[c].position(mode, i, spread);
                outputs[A + i].setVoltage(bias + 10 * wave.sample(p), c);
                if (!c) positions[i] = p;
                if (refresh && c == 0) lights[POSITION + i].setBrightness(p);
            }
            if (!c) phases.push(args.sampleTime, positions);
            outputs[PHASE].setVoltage(10 * phase, c);
            if (refresh && c == 0) {
                lights[DISTORTION].setBrightness(0.5f + warp * 0.5f);
                lights[WAVE].setBrightness(0.5f + shape * 0.5f);
                lights[PEAK].setBrightness(skew);
                lights[RESPONSE].setBrightness(0.5f + curve * 0.5f);
            }
        }
    }
};

void options(Menu* menu, Radian* m, int id) {
    auto* q = static_cast<engine::SwitchQuantity*>(m->paramQuantities[id]);
    for (int i = 0; i < int(q->labels.size()); ++i) {
        menu->addChild(createCheckMenuItem(q->labels[i], "",
            [=] { return m->choice(id) == i; },
            [=] {
                if (m->choice(id) == i) return;
                auto* change = new history::ParamChange;
                change->moduleId = m->id;
                change->name = "set " + q->name;
                change->paramId = id;
                change->oldValue = q->getValue();
                change->newValue = i;
                q->setImmediateValue(i);
                APP->history->push(change);
            }));
    }
}

struct Scope : widget::Widget {
    Radian* module = nullptr;
    Basis::FrameSweep sweep;

    void onButton(const ButtonEvent& e) override {
        if (!module || e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT || e.pos.y < 66)
            return;
        options(createMenu(), module, e.pos.x < 78 ? Radian::MODE : e.pos.x < 133 ? Radian::FAMILY : Radian::SEED);
        e.consume(this);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        auto read = [&](int id, float example) {
            return module ? module->lights[id].getBrightness() : example;
        };
        const int mode = module ? module->choice(Radian::MODE) : 0;
        const int seed = module ? module->choice(Radian::SEED) + 1 : 1;
        const int family = module ? module->choice(Radian::FAMILY) : Radian::Classic;
        const Basis::DSP::Radian::Shape wave{
            2 * read(Radian::WAVE, 0) - 1,
            clamp(read(Radian::PEAK, 0.5f), 0.01f, 0.99f),
            2 * read(Radian::RESPONSE, 0.5f) - 1,
            2 * read(Radian::DISTORTION, 0.5f) - 1, family == Radian::Random ? seed : 0, family == Radian::Window};
        auto y = [&](float p) { return 59 - 30 * wave.sample(p); };
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 10, y(0));
        for (int i = 1; i <= 320; ++i) nvgLineTo(vg, 10 + i * 0.5f, y(i / 320.f));
        nvgStrokeWidth(vg, 1.4f);
        nvgStrokeColor(vg, Basis::cyan());
        nvgStroke(vg);
        const auto positions = module ? module->phases.read(sweep, APP->window->getFrameTime())
                                      : Basis::MotionHistory<4>::Sample{{0.125f, 0.375f, 0.625f, 0.875f}};
        // At unison and in opposite pairs, share a marker instead of
        // covering the other outputs with the first channel's color.
        bool drawn[4] = {};
        for (int i = 0; i < 4; ++i) {
            if (drawn[i]) continue;
            const float x = 10 + 160 * positions[i], v = y(positions[i]);
            int group[4] = {i}, count = 1;
            for (int j = i + 1; j < 4; ++j) {
                if (drawn[j] || std::abs(positions[i] - positions[j]) > 0.00625f
                    || std::abs(v - y(positions[j])) > 1.f) continue;
                group[count++] = j;
                drawn[j] = true;
            }
            const float radius = count == 1 ? 3.5f : 4.5f;
            nvgBeginPath(vg);
            nvgCircle(vg, x, v, radius + 0.6f);
            nvgFillColor(vg, Basis::screenBackground());
            nvgFill(vg);
            for (int k = 0; k < count; ++k) {
                nvgBeginPath(vg);
                if (count == 1) nvgCircle(vg, x, v, radius);
                else {
                    const float arc = 2 * M_PI / count;
                    nvgMoveTo(vg, x, v);
                    nvgArc(vg, x, v, radius, k * arc, (k + 1) * arc, NVG_CW);
                    nvgClosePath(vg);
                }
                nvgFillColor(vg, Basis::stripColor(group[k]));
                nvgFill(vg);
            }
        }
        auto font = APP->window->loadFont(asset::plugin(pluginInstance, "res/LiberationSans-Bold.ttf"));
        nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
        nvgFontSize(vg, 10);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, Basis::cyan());
        nvgText(vg, 40, 74, patterns[mode], nullptr);
        nvgText(vg, 105, 74, families[family], nullptr);
        nvgFillColor(vg, family == Radian::Random ? Basis::pink() : nvgRGB(171, 189, 205));
        nvgText(vg, 155, 74, string::f("Seed %d", seed).c_str(), nullptr);
        nvgRestore(vg);
    }
};

struct PanelDesign {
    static Vec knob(int i) { return {25.5f + 43 * (i % 4), i < 4 ? 109.f : 166.f}; }
    static Vec jack(int i, float y) { return {17.5f + 29 * i, y}; }
    static Vec out(int i) { return {22.f + 34 * i, 338}; }

    struct Artwork : widget::Widget {
        bool dark = settings::preferDarkPanels;
        void draw(const DrawArgs& args) override {
            Basis::Face f(args.vg, dark, 180, "RADIAN");
            f.rect(3, 21, 174, 61, 5, Basis::screenBackground());
            for (int i = 1; i < 4; ++i)
                f.rect(10 + 40 * i, 25, 1, 38, 0, Basis::screenGrid());
            f.rect(8, 44, 164, 1, 0, Basis::screenGrid());
            for (int x : {4, 79, 134})
                f.rect(x, 66, x == 4 ? 73 : x == 79 ? 53 : 42, 15, 3, Basis::screenField());
            f.group(3, 85, 174, 112);
            const char* controls[] = {"Rate", "Ratio", "Spread", "Orbit", "Shape", "Skew", "Curve", "Warp"};
            for (int i = 0; i < 8; ++i)
                f.label(knob(i).x, knob(i).y + 22, controls[i], 10.5f, i % 4 == 3 ? f.accent : f.ink);
            f.rect(9, 140, 162, 1, 0, f.line);
            f.group(3, 200, 174, 110);
            const char* sources[] = {"CLK", "RST", "FRZ", "PH IN", "ORBIT", "WARP"};
            for (int i = 0; i < 6; ++i)
                f.label(jack(i, 0).x, 211, sources[i], 8.5f, i < 4 ? f.ink : f.mod);
            f.rect(10, 251, 69, 1, 0, f.mod);
            f.rect(101, 251, 69, 1, 0, f.mod);
            f.label(90, 251, "CV", 8.5f, f.mod);
            f.label(162.5f, 265, "UNI", 9, f.ink);
            f.label(162.5f, 302, "BI", 9, f.ink);
            f.rect(3, 314, 174, 49, 5, f.ink);
            const char* cv[] = {"V/OCT", "SPRD", "SHAPE", "SKEW", "CURVE"};
            const char* outs[] = {"A", "B", "C", "D", "PH"};
            for (int i = 0; i < 5; ++i) {
                f.label(jack(i, 0).x, 265, cv[i], 8.f, f.mod);
                f.label(out(i).x, 355, outs[i], 10, f.paper);
                f.rect(out(i).x - 10, 317, 20, 4, 2, Basis::stripColor(i));
            }
        }
    };
};

struct RadianWidget : ModuleWidget {
    explicit RadianWidget(Radian* m) {
        using P = PanelDesign;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>(180));
        for (float x : {7.5f, 172.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        auto* scope = new Scope;
        scope->box.size = {180, 82};
        scope->module = m;
        addChild(scope);
        const int knobs[] = {Radian::RATE, Radian::RATIO, Radian::SPREAD, Radian::ORBIT,
                             Radian::SHAPE, Radian::SKEW, Radian::CURVE, Radian::WARP};
        for (int i = 0; i < 8; ++i) {
            auto* dial = createParamCentered<Basis::Dial<34>>(P::knob(i), m, knobs[i]);
            dial->snap = knobs[i] == Radian::RATIO;
            if (i % 4 == 3) dial->color = Basis::pink();
            addParam(dial);
        }
        addParam(createParamCentered<CKSS>(P::jack(5, 284), m, Radian::UNI));
        const int top[] = {Radian::CLOCK, Radian::RESET, Radian::FREEZE, Radian::ADDRESS,
                           Radian::ORBIT_CV, Radian::WARP_CV};
        for (int i = 0; i < 6; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(P::jack(i, 230), m, top[i]));
        for (int i = 0; i < 5; ++i) {
            addInput(createInputCentered<ThemedPJ301MPort>(P::jack(i, 284), m, Radian::PITCH + i));
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::out(i), m, i));
        }
    }

    void appendContextMenu(Menu* menu) override {
        auto* m = getModule<Radian>();
        if (!m) return;
        menu->addChild(new MenuSeparator);
        for (int id : {Radian::MODE, Radian::FAMILY, Radian::SEED})
            menu->addChild(createSubmenuItem(m->paramQuantities[id]->name, "",
                [m,id](Menu* sub) { options(sub, m, id); }));
    }
};

} // namespace

Model* modelRadian = createModel<Radian, RadianWidget>("Radian");
