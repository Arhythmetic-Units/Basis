// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/henry.hpp"
#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>

using namespace rack;

namespace {

struct Ratio { int a, b; const char* name; };
constexpr Ratio ratios[] = {
    {4,1,"4:1"}, {3,1,"3:1"}, {2,1,"2:1"}, {3,2,"3:2"}, {4,3,"4:3"},
    {1,1,"1:1"}, {3,4,"3:4"}, {2,3,"2:3"}, {1,2,"1:2"}, {1,3,"1:3"}, {1,4,"1:4"}
};
// Integer positions keep the original fixed intervals in either mode.
float multiplier(int i) {
    return float(ratios[i].b) / ratios[i].a;
}

float freeRatio(float position) {
    int i = std::min(9, int(position));
    return multiplier(i) * std::pow(multiplier(i + 1) / multiplier(i), position - i);
}

const char* const controls[] = {"Pitch", "Fine", "Ratio", "Couple", "Bias",
                                "Drive", "Edge", "Memory", "Damp", "Ring"};
const char* const ports[] = {"V/OCT", "FM", "SYNC A", "SYNC B", "RATIO", "COUPLE",
                             "BIAS", "DRIVE", "EDGE", "MEM", "DAMP", "RING IN"};
const char* const outs[] = {"A", "B", "MAIN", "DIFF", "FIELD"};

struct Henry : Module {
    enum Params { PITCH, FINE, RATIO, COUPLE, BIAS, DRIVE, EDGE, MEMORY, DAMP, RING, FREE, PULL, PARAMS };
    static constexpr int knobs = RING + 1;
    enum Inputs { VOCT, FM, SYNC_A, SYNC_B, RATIO_CV, COUPLE_CV, BIAS_CV, DRIVE_CV,
                  EDGE_CV, MEM_CV, DAMP_CV, CARRIER, INPUTS };
    enum Outputs { A, B, MAIN, DIFF, FIELD, OUTPUTS };
    Basis::DSP::Henry voices[PORT_MAX_CHANNELS];
    int active = 0;
    float tone[knobs]{};

    struct Trace {
        Vec points[256];
        float main[256];
        int count, ratio;
        float coupling, multiple;
        bool free, pulling;
    } trace{};
    dsp::RingBuffer<Trace, 4> traces;
    int point = 0;
    float elapsed = 0, next = 0;

    struct RatioQuantity : engine::ParamQuantity {
        std::string getDisplayValueString() override {
            if (module->params[FREE].getValue() > .5f)
                return string::f("%.5f", freeRatio(getValue()));
            return ratios[int(getValue() + .5f)].name;
        }

        void setDisplayValueString(std::string text) override {
            for (int i = 0; i <= 10; ++i) {
                if (text == ratios[i].name) {
                    setImmediateValue(i);
                    return;
                }
            }
            if (module->params[FREE].getValue() <= .5f) return;
            // Free mode accepts B/A directly for precise detuning near unison.
            char* end = nullptr;
            float value = std::strtof(text.c_str(), &end);
            if (end == text.c_str() || *end || !std::isfinite(value)) return;
            value = clamp(value, .25f, 4.f);
            int i = 0;
            while (i < 9 && value > multiplier(i + 1)) ++i;
            setImmediateValue(i + std::log(value / multiplier(i)) /
                                  std::log(multiplier(i + 1) / multiplier(i)));
        }
    };

    Henry() {
        config(PARAMS, INPUTS, OUTPUTS);
        configParam(PITCH, -5, 5, -1, "Pitch A", " Hz", 2, dsp::FREQ_C4);
        configParam(FINE, -1, 1, 0, "Fine tune", " cents", 0, 100);
        auto* ratio = configParam<RatioQuantity>(RATIO, 0, 10, 8, "Frequency ratio A to B");
        ratio->description = "In Free mode enter B/A as a decimal, or use an A:B interval.";
        configSwitch(FREE, 0, 1, 0, "Ratio mode", {"Fixed", "Free"})->randomizeEnabled = false;
        configSwitch(PULL, 0, 1, 0, "Frequency pulling", {"Off", "On"})->randomizeEnabled = false;
        configParam(COUPLE, -1, 1, .23f, "Mutual coupling", "%", 0, 100)->description =
            "Each core bends the other oscillator. Turn left to reverse the feedback.";
        configParam(BIAS, -1, 1, .18f, "Core bias", "%", 0, 100)->description =
            "Widen opposite halves of A and B for even harmonics.";
        configParam(DRIVE, 0, 1, .36f, "Drive", "%", 0, 100)->description =
            "Push the windings from round to square.";
        configParam(EDGE, 0, 1, .61f, "Edge (induction)", "%", 0, 100)->description =
            "Fade from magnetization to narrow pulses at each field reversal.";
        configParam(MEMORY, 0, 1, .24f, "Memory", "%", 0, 100)->description =
            "Hold each reversal longer for sharper corners and a delayed attack.";
        configParam(DAMP, 0, 1, .21f, "Damping", "%", 0, 100)->description =
            "Soften high harmonics and slow the magnetic feedback.";
        configParam(RING, 0, 1, .18f, "Ring modulation on MAIN", "%", 0, 100)->description =
            "Blend in A multiplied by B. RING IN replaces B in the multiplier.";
        const char* inputs[] = {"Pitch (1 V/oct)", "Linear FM (5 V doubles frequency)",
            "Reset A", "Reset B", "Ratio (1 step/V)", "Coupling", "Bias", "Drive",
            "Edge (induction)", "Memory", "Damping", "Ring carrier (defaults to B, ±5 V)"};
        const char* outputs[] = {"Winding A", "Winding B", "Main voice with ring modulation",
                                 "Half difference of A and B", "Mean magnetic field"};
        for (int i = 0; i < INPUTS; ++i) configInput(i, inputs[i]);
        for (int i = 0; i < OUTPUTS; ++i) configOutput(i, outputs[i]);
    }

    void paramsFromJson(json_t* root) override {
        // Presets made before these switches existed always used fixed intervals.
        params[FREE].setValue(0);
        params[PULL].setValue(0);
        Module::paramsFromJson(root);
    }

    void onRandomize(const RandomizeEvent&) override {
        // Start from a family of complementary ranges, then vary every tone control.
        // Leave keyboard tuning, mode switches and patched interval sequences alone.
        struct Range {
            float lo, hi;
            float sample() const { return lo + (hi - lo) * random::uniform(); }
        };
        struct Voice {
            int intervals[4];
            Range couple, bias, drive, edge, memory, damp, ring;
        };
        // Each row pairs a set of B intervals with a useful part of the core's range.
        //                    Couple      Bias       Drive      Edge       Memory     Damp       Ring
        static const Voice families[] = {
            // Round fundamentals with a soft upper partial
            {{5,7,8,9},  {.02,.14}, {.03,.28}, {.01,.19}, {.03,.27}, {.04,.19}, {.37,.72}, {.02,.22}},
            // Saturated bass with a strong root
            {{5,7,8,8},  {.12,.34}, {.08,.50}, {.51,.93}, {.08,.38}, {.08,.36}, {.3,.59},  {.04,.23}},
            // Short induction pulses following a long hold
            {{3,6,7,9},  {.06,.32}, {.20,.78}, {.14,.48}, {.68,.98}, {.48,.86}, {.08,.36}, {.05,.32}},
            // Sparse sidebands above a higher carrier
            {{2,7,9,10}, {.03,.19}, {.05,.51}, {.02,.28}, {.15,.70}, {.03,.32}, {.1,.38},  {.67,.95}},
            // Cross-modulation with enough damping to retain pitch
            {{4,6,7,8},  {.42,.76}, {.12,.65}, {.22,.60}, {.12,.52}, {.13,.56}, {.39,.66}, {.12,.48}}
        };
        const auto& voice = families[random::u32() % (sizeof(families) / sizeof(Voice))];
        auto sign = [] { return random::get<bool>() ? 1.f : -1.f; };
        if (!inputs[RATIO_CV].isConnected()) {
            float interval = voice.intervals[random::u32() % 4];
            if (params[FREE].getValue() > .5f) {
                if (params[PULL].getValue() > .5f) interval = 5;
                interval += (interval == 10 ? -1.f : sign()) * Range{.012f, .16f}.sample();
            }
            params[RATIO].setValue(interval);
        }
        params[COUPLE].setValue(sign() * voice.couple.sample());
        params[BIAS].setValue(sign() * voice.bias.sample());
        params[DRIVE].setValue(voice.drive.sample());
        params[EDGE].setValue(voice.edge.sample());
        params[MEMORY].setValue(voice.memory.sample());
        params[DAMP].setValue(voice.damp.sample());
        params[RING].setValue(voice.ring.sample());
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        active = point = 0;
        elapsed = next = 0;
    }

    void process(const ProcessArgs& args) override {
        int count = 1;
        for (auto& input : inputs) count = std::max(count, input.getChannels());
        for (auto& output : outputs) output.setChannels(count);
        // Smooth changes from Randomize without filtering audio-rate modulation.
        const float slew = args.sampleTime / (.003f + args.sampleTime);
        for (int i = COUPLE; i <= RING; ++i) {
            float target = params[i].getValue();
            float delta = target - tone[i];
            tone[i] = !active || std::abs(delta) < .00005f ? target : tone[i] + slew * delta;
        }
        for (int c = active; c < count; ++c) voices[c].reset();
        active = count;
        const bool free = params[FREE].getValue() > .5f;
        const bool pulling = params[PULL].getValue() > .5f;
        const float base = params[RATIO].getValue();
        const float pitch = params[PITCH].getValue() + params[FINE].getValue() / 12.f;
        for (int c = 0; c < count; ++c) {
            auto cv = [&](int id) { return inputs[id].getPolyVoltage(c); };
            auto mod = [&](int id) {
                return clamp(tone[id] + .2f * cv(COUPLE_CV + id - COUPLE),
                             id <= BIAS ? -1.f : 0.f, 1.f);
            };
            const float position = clamp((free ? base : std::round(base)) + cv(RATIO_CV), 0.f, 10.f);
            const int index = int(position + .5f);
            const float limit = .4f * args.sampleRate;
            const float hz = dsp::FREQ_C4 * std::exp2(clamp(pitch + cv(VOCT), -12.f, 10.f));
            const float fa = clamp(hz * (1.f + .2f * cv(FM)), 0.f, limit);
            auto& v = voices[c];
            const float target = free ? freeRatio(position) : multiplier(index);
            const float fb = std::min(limit, fa * v.tune(args.sampleTime, target, pulling));
            v.a.sync(cv(SYNC_A));
            v.b.sync(cv(SYNC_B));
            const float coupling = mod(COUPLE);
            const auto signal = v.process(args.sampleTime, fa, fb, coupling, mod(BIAS),
                mod(DRIVE), mod(EDGE), mod(MEMORY), mod(DAMP),
                tone[RING], inputs[CARRIER].isConnected(), clamp(.2f * cv(CARRIER), -1.f, 1.f));
            outputs[A].setVoltage(signal[0], c);
            outputs[B].setVoltage(signal[1], c);
            outputs[MAIN].setVoltage(signal[3], c);
            outputs[DIFF].setVoltage(.5f * (signal[0] - signal[1]), c);
            outputs[FIELD].setVoltage(signal[2], c);

            if (c == 0) {
                // Fixed captures one common period. Free keeps a stable two-cycle window.
                if (elapsed >= next) {
                    trace.main[point] = signal[3];
                    trace.points[point++] = Vec(signal[0], signal[1]);
                    next += 1.f / 256;
                }
                elapsed += std::min(1.f / 32, std::max(20.f, fa / (free ? 2 : ratios[index].a)) * args.sampleTime);
                if (elapsed >= 1.f || point == 256) {
                    trace.count = point;
                    trace.ratio = index;
                    trace.free = free;
                    trace.multiple = target;
                    trace.pulling = pulling;
                    trace.coupling = coupling;
                    if (!traces.full()) traces.push(trace);
                    point = 0;
                    elapsed = next = 0;
                }
            }
        }
    }
};

void intervals(Menu* menu, Henry* m);

// Only snap user gestures. Presets and undo must retain fractional positions
// even when Rack restores the ratio before the mode parameter.
struct RatioDial : Basis::Dial<38> {
    RatioDial() { smooth = false; }

    void appendContextMenu(Menu* menu) override {
        if (module) intervals(menu, static_cast<Henry*>(module));
    }

    void onDragMove(const DragMoveEvent& e) override {
        auto* q = getParamQuantity();
        if (!q) return;
        q->snapEnabled = q->module->params[Henry::FREE].getValue() <= .5f;
        Knob::onDragMove(e);
        q->snapEnabled = false;
    }
    void onHoverScroll(const HoverScrollEvent& e) override {
        auto* q = getParamQuantity();
        if (!q) return;
        q->snapEnabled = q->module->params[Henry::FREE].getValue() <= .5f;
        Knob::onHoverScroll(e);
        q->snapEnabled = false;
    }
};

void choose(Henry* m, int id, int value) {
    auto* q = m->paramQuantities[id];
    if (q->getValue() == value) return;
    auto* change = new history::ParamChange;
    change->moduleId = m->id;
    change->name = "set " + q->name;
    change->paramId = id;
    change->oldValue = q->getValue();
    change->newValue = value;
    q->setImmediateValue(value);
    APP->history->push(change);
}

void intervals(Menu* menu, Henry* m) {
    menu->addChild(new MenuSeparator);
    menu->addChild(createMenuLabel("A:B before CV"));
    for (int i = 0; i <= 10; ++i)
        menu->addChild(createCheckMenuItem(ratios[i].name, "",
            [=] {
                float value = m->params[Henry::RATIO].getValue();
                return m->params[Henry::FREE].getValue() > .5f ? value == i : std::round(value) == i;
            },
            [=] { choose(m, Henry::RATIO, i); }));
}

void modes(Menu* menu, Henry* m) {
    for (int id : {Henry::FREE, Henry::PULL}) {
        menu->addChild(createCheckMenuItem(id == Henry::FREE ? "Free ratio" : "Frequency pulling", "",
            [=] { return m->params[id].getValue() > .5f; },
            [=] { choose(m, id, m->params[id].getValue() <= .5f); }));
    }
}

struct Scope : widget::Widget {
    Henry* module = nullptr;
    Henry::Trace trace{};
    bool showWave = true;

    struct Trail {
        Henry::Trace trace{};
    bool showWave = true;
        double time = -1;
    } history[8];
    int head = 0;
    double nextTrail = -1;

    void onButton(const ButtonEvent& e) override {
        if (!module || e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT ||
            e.pos.y < 73 || e.pos.y > 88 || e.pos.x < 5 || e.pos.x > 295) return;
        auto* menu = createMenu();
        auto* m = module;
        modes(menu, m);
        if (e.pos.x < 150) intervals(menu, m);
        e.consume(this);
    }

    Scope() {
        trace.count = 256;
        trace.ratio = 8;
        trace.coupling = .23f;
        for (int i = 0; i < trace.count; ++i) {
            float t = 6.2831853f * i / 255;
            trace.points[i] = {5 * std::sin(t), 5 * std::sin(2*t)};
            trace.main[i] = 4 * std::sin(t + .6f * std::sin(2*t));
        }
    }

    void step() override {
        if (!module) return;
        size_t available = module->traces.size();
        if (!available) return;
        double now = APP->window->getFrameTime();
        // Carry fractional frame time so a slightly early redraw doesn't
        // halve the trail density. Skip missed slots after a long pause.
        constexpr double interval = 1. / 60;
        if (nextTrail < 0 || now - nextTrail > .1) nextTrail = now + interval;
        if (now >= nextTrail) {
            history[head].trace = trace;
            history[head].time = now;
            head = (head + 1) % 8;
            do nextTrail += interval; while (nextTrail <= now);
        }
        for (size_t i = 0; i < available; ++i) trace = module->traces.shift();
    }

    void drawTrace(NVGcontext* vg, const Henry::Trace& trace, float opacity) {
        for (int half = 0; half < 2; ++half) {
            auto color = half ? Basis::pink() : Basis::cyan();
            color.a = opacity;
            const int start = half * (trace.count / 2);
            const int stop = half ? trace.count - 1 : trace.count / 2;
            nvgBeginPath(vg);
            for (int i = start; i <= stop; ++i) {
                auto p = trace.points[i];
                float x = 150 + 23 * p.x, y = 47 - 3.7f * p.y;
                if (i == start) nvgMoveTo(vg, x, y);
                else nvgLineTo(vg, x, y);
            }
            nvgStrokeWidth(vg, 1.3f);
            nvgStrokeColor(vg, color);
            nvgStroke(vg);
            if (opacity < 1) continue;
            auto p = trace.points[(start + stop) / 2];
            nvgBeginPath(vg);
            nvgCircle(vg, 150 + 23 * p.x, 47 - 3.7f * p.y, 3);
            nvgFillColor(vg, color);
            nvgFill(vg);
        }
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        nvgSave(vg);
        nvgLineJoin(vg, NVG_ROUND);
        double now = APP->window->getFrameTime();
        for (int i = 0; i < 8; ++i) {
            const auto& past = history[(head + i) % 8];
            double age = now - past.time;
            if (past.time >= 0 && age < .18)
                drawTrace(vg, past.trace, .26f * std::exp(-age / .055));
        }
        drawTrace(vg, trace, 1);
        if (showWave) {
            nvgBeginPath(vg);
            for (int i = 0; i < trace.count; ++i) {
                const float x = 116 + 112.f * i / (trace.count - 1);
                const float y = 338 - 2.6f * trace.main[i];
                if (!i) nvgMoveTo(vg, x, y);
                else nvgLineTo(vg, x, y);
            }
            nvgStrokeWidth(vg, 1.3f);
            nvgStrokeColor(vg, Basis::cyan());
            nvgStroke(vg);
        }
        auto font = APP->window->loadFont(asset::plugin(pluginInstance, "res/LiberationSans-Bold.ttf"));
        nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
        nvgFontSize(vg, 10);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, Basis::cyan());
        const std::string ratio = trace.free ? string::f("Free  %.4fx", trace.multiple)
                                             : ratios[trace.ratio].name;
        nvgText(vg, 76, 81, ratio.c_str(), nullptr);
        nvgText(vg, 224, 81, trace.pulling && trace.coupling != 0 ?
                (trace.coupling < 0 ? "Inverted pull" : "Pulling") :
                trace.coupling < 0 ? "Inverted" :
                trace.coupling > 0 ? "Coupled" : "Independent", nullptr);
        nvgRestore(vg);
    }
};

struct Panel {
    static Vec knob(int i) { return {34.f + 58 * (i % 5), i < 5 ? 117.f : 174.f}; }
    static Vec input(int id) {
        // Keep patch IDs stable. Upper row is performance and audio, lower row is tone CV.
        int i = id == Henry::CARRIER ? 5 : id >= Henry::COUPLE_CV ? id + 1 : id;
        return {27.5f + 49 * (i % 6), i < 6 ? 244.f : 292.f};
    }
    static Vec output(int i) {
        const float x[] = {30, 79, 266, 143, 201};
        return {x[i], 338};
    }

    struct Artwork : widget::Widget {
        bool dark = settings::preferDarkPanels;
        bool auxiliary = false;
        void draw(const DrawArgs& args) override {
            Basis::Face f(args.vg, dark, 300, "HENRY");
            f.rect(3, 21, 294, 69, 5, Basis::screenBackground());
            for (int i = 1; i < 6; ++i)
                f.rect(6 + 48*i, 25, 1, 45, 0, Basis::screenGrid());
            f.rect(9, 47, 282, 1, 0, Basis::screenGrid());
            for (int x : {5, 152}) f.rect(x, 73, 143, 15, 3, Basis::screenField());
            f.group(3, 93, 176, 57);
            f.group(181, 93, 116, 57);
            f.group(3, 152, 294, 58);
            for (int i = 0; i < Henry::knobs; ++i)
                f.label(knob(i).x, knob(i).y + 24, controls[i], 11, f.ink);
            f.group(3, 213, 294, 47);
            f.group(3, 262, 294, 48);
            for (int i = 0; i < Henry::INPUTS; ++i)
                f.label(input(i).x, input(i).y - 20, ports[i], 9, input(i).y > 260 ? f.mod : f.ink);
            f.rect(3, 314, 294, 49, 5, f.ink);
            if (!auxiliary) {
                f.rect(108, 318, 128, 41, 4, Basis::screenBackground());
                f.rect(114, 338, 116, 1, 0, Basis::screenGrid());
            }
            f.rect(239, 315, 56, 47, 4, Basis::cyan());
            f.label(267, 355, "MAIN", 10.5f, Basis::screenBackground());
            for (int i : {Henry::A, Henry::B, Henry::DIFF, Henry::FIELD}) {
                if (!auxiliary && i >= Henry::DIFF) continue;
                f.label(output(i).x, 355, outs[i], 10, f.paper);
                f.rect(output(i).x - 15, 317, 30, 4, 2, Basis::stripColor(i));
            }
        }
    };
};

struct HenryWidget : ModuleWidget {
    Basis::ThemedPanel<Panel>* face;
    Scope* scope;
    PortWidget* diff;
    PortWidget* field;
    bool showAux = false;

    explicit HenryWidget(Henry* m) {
        setModule(m);
        face = new Basis::ThemedPanel<Panel>(300);
        setPanel(face);
        for (float x : {7.5f, 292.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        scope = new Scope;
        scope->box.size = {300, 363};
        scope->module = m;
        addChild(scope);
        for (int i = 0; i < Henry::knobs; ++i) {
            if (i == Henry::RATIO) {
                addParam(createParamCentered<RatioDial>(Panel::knob(i), m, i));
                continue;
            }
            auto* dial = createParamCentered<Basis::Dial<38>>(Panel::knob(i), m, i);
            if (i == Henry::BIAS || i == Henry::RING) dial->color = Basis::pink();
            addParam(dial);
        }
        for (int i = 0; i < Henry::INPUTS; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(Panel::input(i), m, i));
        for (int i = 0; i < Henry::OUTPUTS; ++i)
            addOutput(createOutputCentered<ThemedPJ301MPort>(Panel::output(i), m, i));
        diff = getOutput(Henry::DIFF);
        field = getOutput(Henry::FIELD);
        diff->hide();
        field->hide();
    }

    void step() override {
        // Previously patched ports stay accessible even with the option off.
        auto* m = getModule<Henry>();
        bool aux = showAux || (m && (m->outputs[Henry::DIFF].isConnected() ||
                                     m->outputs[Henry::FIELD].isConnected()));
        if (aux != face->artwork->auxiliary) {
            face->artwork->auxiliary = aux;
            scope->showWave = !aux;
            diff->setVisible(aux);
            field->setVisible(aux);
            face->setDirty();
        }
        ModuleWidget::step();
    }

    void appendContextMenu(Menu* menu) override {
        if (auto* m = getModule<Henry>()) {
            menu->addChild(new MenuSeparator);
            modes(menu, m);
            menu->addChild(createBoolPtrMenuItem("Show DIFF and FIELD in place of waveform", "", &showAux));
        }
    }
};

} // namespace

Model* modelHenry = createModel<Henry, HenryWidget>("Henry");
