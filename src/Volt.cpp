// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "rack_extensions/frame_sweep.hpp"
#include "dsp/volt.hpp"
#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace rack;

namespace {
namespace V = Basis::DSP::Volt;

const char* const names[] = {"Sum", "Mean", "Min", "Multiply", "Max", "|A−B|", "A−B", "Power"};

const char* const shortScales[] = {"Off", "Chrom", "Maj", "Min", "Dor", "Mixo", "Maj pent", "Min pent", "Whole"};
static_assert(sizeof(shortScales) / sizeof(shortScales[0]) == V::scaleCount, "Missing scale label");
const char* const roots[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

struct Volt : Module {
    enum Params { ENUMS(SCALE, 2), ENUMS(BIAS, 2), ENUMS(CURVE, 2), ENUMS(STEPS, 2),
                  ENUMS(FOLD, 2), ENUMS(RANGE, 2), ENUMS(LEARN, 2), OP, DEPTH, PARAMS };
    enum Inputs { A, B, CV, INPUTS };
    enum Outputs { OUT_A, OUT_B, MATH, DIFF, OUTPUTS };

    struct Lane {
        V::Range saved;
        V::Capture capture;
        V::Meter meter;
        V::Quantizer voices[PORT_MAX_CHANNELS];
        std::atomic<float> output{0};
        int previousChannels = 0;
        std::atomic<bool> clear{false}, numeric{false};
        std::atomic<float> readings[4]{};
        std::atomic<float> input{0}, low{0}, high{0};
        std::atomic<float> pendingLow{0}, pendingHigh{0};
        std::atomic<bool> learning{false};
        float warning = 0;
        std::atomic<bool> rejected{false};
    } lanes[2];
    Basis::MotionHistory<5> markers;
    std::atomic<int> scale{0}, rootNote{0}, shift{0};
    std::atomic<bool> copyA{false};
    dsp::ClockDivider refresh;

    Volt() {
        config(PARAMS, INPUTS, OUTPUTS, 2);
        for (int i = 0; i < 2; ++i) {
            const std::string label = i ? "B" : "A";
            configInput(i, label);
            configOutput(i, label + " processed");
            configBypass(i, i);
            configParam(SCALE+i, -2, 2, 1, label + " scale");
            configParam(BIAS+i, -10, 10, 0, label + " bias", " V");
            configParam(CURVE+i, -1, 1, 0, label + " curvature", "%", 0, 100);
            auto* steps = configParam(STEPS+i, 0, 120, 0, label + " steps per 10 V (0 = off, 120 = semitone spacing at 1 V/oct)");
            steps->snapEnabled = true;
            configParam(FOLD+i, 0, 1, 0, label + " fold", "%", 0, 100);
            configSwitch(RANGE+i, 0, 1, 0, label + " target", {"±5 V", "0–10 V"});
            configButton(LEARN+i, label + " learn range (hold to capture)");
        }
        configParam(OP, 0, V::Count-1, 0, "Operation");
        configParam(DEPTH, -1, 1, 1, "Operation CV depth", "%", 0, 100);
        configInput(CV, "Operation CV (1 V per position at full depth)");
        configOutput(MATH, "Blend of adjacent operations");
        configOutput(DIFF, "Difference (A − B)");
        refresh.setDivision(32);
    }

    json_t* dataToJson() override {
        json_t* channels = json_array();
        for (auto& lane : lanes)
            json_array_append_new(channels, json_pack("[ffb]", double(lane.saved.low),
                                  double(lane.saved.high), int(lane.numeric.load())));
        return json_pack("{s:o,s:i,s:i,s:i,s:b}", "lanes", channels, "scale", scale.load(),
                         "root", rootNote.load(), "shift", shift.load(), "copyA", int(copyA.load()));
    }

    void dataFromJson(json_t* root) override {
        auto setting = [root](const char* key, int min, int max) {
            const auto value = json_integer_value(json_object_get(root, key));
            return value >= min && value <= max ? int(value) : 0;
        };
        markers.head.store(0);
        markers.elapsed = 0;
        scale = setting("scale", 0, V::scaleCount-1);
        rootNote = setting("root", 0, 11);
        shift = setting("shift", -7, 7);
        copyA = json_is_true(json_object_get(root, "copyA"));
        for (int i = 0; i < 2; ++i) {
            auto* data = json_array_get(json_object_get(root, "lanes"), i);
            auto& lane = lanes[i];
            lane.saved.low = json_number_value(json_array_get(data, 0));
            lane.saved.high = json_number_value(json_array_get(data, 1));
            if (!lane.saved.valid()) lane.saved = {};
            lane.numeric = json_is_true(json_array_get(data, 2));
            lane.capture = {};
            lane.clear = false;
            lane.warning = 0;
            lane.meter = {};
            lane.learning = lane.rejected = false;
            lane.low = lane.saved.low;
            lane.high = lane.saved.high;
            lane.input = lane.output = 0;
            for (auto& value : lane.readings) value = 0;
            lights[i].setBrightness(lane.saved.valid() ? 0.25f : 0.f);
            lane.previousChannels = 0;
            for (auto& voice : lane.voices) voice = {};
        }
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        dataFromJson(nullptr);
    }

    void onRandomize(const RandomizeEvent&) override {
        auto set = [&](int id, float value) {
            if (paramQuantities[id]->randomizeEnabled) params[id].setValue(value);
        };
        if (scale.load()) {
            // Keep both pitch maps and the key. Change only the harmony.
            const int intervals[] = {1, 2, 3, 4, 5, 7};
            const int distance = intervals[random::u32() % 6];
            const int next = random::get<bool>() ? distance : -distance;
            shift = next == shift.load() ? -next : next;
            return;
        }
        // One shared gesture, with contrasting responses on the two sides.
        const int shape = random::u32() % 3;
        const int grids[] = {4, 6, 8, 10, 12, 16, 20};
        const int leading = random::u32() % 2;
        for (int i = 0; i < 2; ++i) {
            const bool unipolar = params[RANGE+i].getValue() > 0.5f;
            const bool lead = i == leading;
            // Keep envelope endpoints and inversions, including bipolar-to-unipolar offsets.
            if (!unipolar) {
                const float gain = 0.6f + 0.4f * random::uniform();
                set(SCALE+i, std::copysign(gain, params[SCALE+i].getValue()));
                set(BIAS+i, 0.f);
            }
            set(CURVE+i, (lead ? -1.f : 1.f) * (0.15f + 0.55f * random::uniform()));
            set(STEPS+i, shape == 1 && lead ? grids[random::u32() % 7] : 0);
            // Near 50% the reflected peak can cancel the dry signal.
            set(FOLD+i, shape == 2 && lead && !unipolar ? 0.1f + 0.22f * random::uniform() : 0.f);
        }
        // Keep the response of a patched operation CV intact.
        if (!inputs[CV].isConnected()) {
            const bool a = inputs[A].isConnected();
            const bool b = inputs[B].isConnected() || (a && copyA.load());
            // With one live lane, avoid multiplying or gating against silence.
            const float solo[] = {V::Sum, 0.5f, V::Average, V::Distance, V::Subtract};
            set(OP, a != b ? solo[random::u32() % 5]
                           : 0.5f * (random::u32() % (2 * V::Count - 1)));
            set(DEPTH, random::get<bool>() ? 0.2f : 0.5f);
        }
    }

    V::Transfer controls(int i) {
        V::Transfer t;
        t.scale = params[SCALE+i].getValue();
        t.bias = params[BIAS+i].getValue();
        t.curve = params[CURVE+i].getValue();
        t.steps = int(params[STEPS+i].getValue() + 0.5f);
        t.fold = params[FOLD+i].getValue();
        t.unipolar = params[RANGE+i].getValue() > 0.5f;
        return t;
    }

    void process(const ProcessArgs& args) override {
        float signal[2];
        const bool publish = refresh.process();
        V::Transfer maps[2];
        V::Pitch pitch;
        pitch.scale = scale.load();
        pitch.root = rootNote.load();
        const int interval = shift.load();
        const int source[] = {A, copyA.load() && !inputs[B].isConnected() ? A : B};
        int channels = std::max(1, inputs[CV].getChannels());
        for (int i = 0; i < 2; ++i) {
            auto& lane = lanes[i];
            auto& input = inputs[source[i]];
            const int n = input.getChannels();
            signal[i] = n ? input.getVoltage() : 0.f;
            channels = std::max(channels, n);
            const bool held = params[LEARN+i].getValue() > 0.5f;
            if (lane.clear.load(std::memory_order_relaxed) && lane.clear.exchange(false)) {
                lane.saved = {};
                lane.capture = {};
                lane.warning = 0;
            }
            if (held && n) {
                for (int c = 0; c < n; ++c) lane.capture.add(input.getVoltage(c));
                lane.warning = 0;
            } else if (lane.capture.active) {
                if (!n || !lane.capture.finish(lane.saved)) lane.warning = 1.f;
                lane.capture.active = false;
            }
            maps[i] = controls(i);
            maps[i].learned = lane.saved;
            if (lane.warning > 0) lane.warning -= args.sampleTime;
            if (publish) {
                lane.low = lane.saved.low;
                lane.high = lane.saved.high;
                lane.pendingLow = lane.capture.pending.low;
                lane.pendingHigh = lane.capture.pending.high;
                lane.input = signal[i];
                lane.learning = lane.capture.active;
                lane.rejected = lane.warning > 0 || (held && !n);
                lights[i].setBrightness(lane.capture.active ? 1.f : lane.saved.valid() ? 0.25f : 0.f);
            }
        }
        for (auto& lane : lanes) {
            for (int c = channels; c < lane.previousChannels; ++c) lane.voices[c] = {};
            lane.previousChannels = channels;
        }
        for (auto& output : outputs) output.setChannels(channels);
        for (int c = 0; c < channels; ++c) {
            float y[2];
            for (int i = 0; i < 2; ++i) {
                auto& lane = lanes[i];
                const float v = inputs[source[i]].getNormalPolyVoltage(0.f, c);
                pitch.shift = i ? interval : 0;
                y[i] = lane.voices[c].process(maps[i].process(v), pitch);
                outputs[i].setVoltage(y[i], c);
                if (c != 0) continue;
                if (publish) lane.output = y[i];
                auto& m = lane.meter;
                m.add(y[i]);
                if (m.count >= args.sampleRate * 0.1f) {
                    lane.readings[0] = m.low;
                    lane.readings[1] = m.high;
                    lane.readings[2] = m.mean();
                    lane.readings[3] = m.rms();
                    m = {};
                }
            }
            const float op = clamp(params[OP].getValue() + params[DEPTH].getValue()
                                   * inputs[CV].getNormalPolyVoltage(0.f, c), 0.f, float(V::Count-1));
            if (!c) markers.push(args.sampleTime, {{signal[0], signal[1], y[0], y[1], op}});
            outputs[MATH].setVoltage(V::morph(op, y[0], y[1]), c);
            outputs[DIFF].setVoltage(y[0] - y[1], c);
        }
    }
};

struct VoltPanel {
    static NVGcolor color(int i) { return i ? Basis::pink() : Basis::cyan(); }
    static Vec knob(int i, int k) {
        return {120.f*i + (k < 2 ? 33.f + 54*k : 23.f + 37*(k-2)), k < 2 ? 166.f : 217.f};
    }
    static Vec output(int i) {
        const float x[] = {30, 210, 90, 150};
        return {x[i], 333};
    }

    struct Artwork : widget::Widget {
        bool dark = settings::preferDarkPanels;
        void draw(const DrawArgs& args) override {
            Basis::Face f(args.vg, dark, box.size.x, "VOLT");
            const auto screen = Basis::screenBackground();
            for (int i = 0; i < 2; ++i) {
                const float x = 120*i;
                f.group(x+3, 21, 114, 220);
                f.label(x+20, 30, i ? "B IN" : "A IN", 10, i ? f.mod : f.accent);
                f.label(x+54, 30, "Learn", 9, f.ink);
                f.label(x+101, 37, "0–10", 9, f.ink);
                f.label(x+101, 52, "±5", 9, f.ink);
                f.rect(x+6, 64, 108, 78, 4, screen);
                const char* labels[] = {"Scale", "Bias", "Curve", "Steps", "Fold"};
                for (int j = 0; j < 5; ++j)
                    f.label(knob(i,j).x, j < 2 ? 190 : 234, labels[j], j < 2 ? 11 : 9.5f, f.ink);
            }
            f.group(3, 244, 234, 65);
            f.rect(59, 251, 106, 50, 4, screen);
            f.label(31, 299, "Operation", 10, f.ink);
            f.label(186, 297, "Depth", 10, f.ink);
            f.label(220, 297, "CV", 10, f.mod);
            f.rect(3, 312, 234, 50, 5, f.ink);
            const char* ports[] = {"A OUT", "B OUT", "MATH", "DIFF"};
            for (int i = 0; i < 4; ++i) {
                auto p = output(i);
                f.label(p.x, 354, ports[i], 10.5f, i < 2 && !dark ? color(i) : f.paper);
                if (i < 2) f.rect(p.x-18, 316, 36, 2, 1, color(i));
            }
        }
    };
};

struct Scope : widget::Widget {
    Basis::FrameSweep sweep;
    Volt* module = nullptr;
    int index = 0;

    void onButton(const ButtonEvent& e) override {
        if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
            auto& numeric = module->lanes[index].numeric;
            numeric = !numeric.load();
            e.consume(this);
        }
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        auto* lane = module ? &module->lanes[index] : nullptr;
        const auto color = VoltPanel::color(index);
        const auto white = nvgRGB(226, 236, 246);
        const auto muted = nvgRGB(159, 181, 202);
        nvgSave(vg);
        nvgIntersectScissor(vg, 0, 0, 108, 78);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        auto label = [&](float x, float y, const char* text, NVGcolor ink, float size = 10) {
            nvgFontSize(vg, size);
            nvgFillColor(vg, ink);
            nvgText(vg, x, y, text, nullptr);
        };
        char text[64];
        const bool capture = lane && lane->learning.load();
        if (lane && lane->numeric.load() && !capture && !lane->rejected.load()) {
            label(54, 9, index ? "B OUT   /   V" : "A OUT   /   V", color);
            const char* labels[] = {"Min", "Max", "DC", "RMS"};
            for (int j = 0; j < 4; ++j) {
                label(23, 24 + 14*j, labels[j], muted);
                const float v = lane->readings[j].load();
                std::snprintf(text, sizeof(text), "%.3f", std::abs(v) < 0.0005f ? 0.f : v);
                label(72, 24 + 14*j, text, white, 11);
            }
            nvgRestore(vg);
            return;
        }
        V::Transfer t;
        float input = index ? 2.f : -1.5f;
        if (lane) {
            t = module->controls(index);
            t.learned.low = lane->low.load();
            t.learned.high = lane->high.load();
            input = lane->input.load();
        } else {
            t.curve = index ? 0.55f : -0.6f;
            t.steps = index ? 12 : 0;
        }
        const float left = t.learned.valid() ? t.learned.low : -10.f;
        const float right = t.learned.valid() ? t.learned.high : 10.f;
        if (lane && lane->rejected.load())
            label(54, 8, "No range", nvgRGB(255, 173, 85));
        else {
            std::snprintf(text, sizeof(text), "%s %.2f … %.2f V", capture ? "REC" :
                          t.learned.valid() ? "Set" : "In", capture ? lane->pendingLow.load() : left,
                          capture ? lane->pendingHigh.load() : right);
            label(54, 8, text, capture ? nvgRGB(255, 173, 85) : muted, 9);
        }
        V::Pitch pitch;
        if (module) {
            pitch.scale = module->scale.load();
            pitch.root = module->rootNote.load();
            pitch.shift = index ? module->shift.load() : 0;
        }
        // Plot the nominal thresholds. The dot follows the actual held pitch.
        auto plot = [&](float v) { return V::Quantizer{}.process(t.process(v), pitch); };
        float peak = 10;
        for (int k = 0; k <= 32; ++k)
            peak = std::max(peak, std::abs(plot(left + (right-left)*k/32.f)));
        const auto x = [&](float v) { return 6 + 96*clamp((v-left)/(right-left), 0.f, 1.f); };
        const auto y = [&](float v) { return 39 - 22*clamp(v/peak, -1.f, 1.f); };
        nvgBeginPath(vg);
        for (int k = 0; k <= 4; ++k) {
            nvgMoveTo(vg, 6 + 24*k, 17);
            nvgLineTo(vg, 6 + 24*k, 61);
            nvgMoveTo(vg, 6, 17 + 11*k);
            nvgLineTo(vg, 102, 17 + 11*k);
        }
        nvgStrokeColor(vg, nvgRGB(36, 50, 65));
        nvgStrokeWidth(vg, 0.7f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 6, 39);
        nvgLineTo(vg, 102, 39);
        if (left < 0 && right > 0) {
            nvgMoveTo(vg, x(0), 17);
            nvgLineTo(vg, x(0), 61);
        }
        nvgStrokeColor(vg, nvgRGB(75, 93, 112));
        nvgStroke(vg);
        nvgBeginPath(vg);
        for (int k = 0; k <= 192; ++k) {
            float v = left + (right-left)*k/192.f;
            if (k) nvgLineTo(vg, x(v), y(plot(v)));
            else nvgMoveTo(vg, x(v), y(plot(v)));
        }
        nvgStrokeWidth(vg, 1.4f);
        nvgStrokeColor(vg, color);
        nvgStroke(vg);
        const float output = lane ? lane->output.load() : plot(input);
        nvgBeginPath(vg);
        if (module) {
            const auto marker = module->markers.read(sweep, APP->window->getFrameTime());
            nvgCircle(vg, x(marker[index]), y(marker[index + 2]), 2.8f);
        } else {
            nvgCircle(vg, x(input), y(output), 2.8f);
        }
        nvgFillColor(vg, white);
        nvgFill(vg);
        if (pitch.scale)
            std::snprintf(text, sizeof(text), "%s %s  %+.3f V", roots[pitch.root],
                          shortScales[pitch.scale], output);
        else
            std::snprintf(text, sizeof(text), "%.2f → %.2f V", input, output);
        label(54, 70, text, color, pitch.scale ? 9.f : 10.f);
        nvgRestore(vg);
    }
};

struct MathDisplay : widget::Widget {
    Basis::FrameSweep sweep;
    Volt* module = nullptr;

    void onButton(const ButtonEvent& e) override {
        if (!module || e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT) return;
        auto* menu = createMenu();
        auto* q = module->paramQuantities[Volt::OP];
        for (int i = 0; i < V::Count; ++i) {
            menu->addChild(createCheckMenuItem(names[i], std::to_string(i),
                [q,i] { return q->getValue() == i; },
                [q,i] {
                    if (q->getValue() == i) return;
                    auto* change = new history::ParamChange;
                    change->name = "set Volt operation";
                    change->moduleId = q->module->id;
                    change->paramId = Volt::OP;
                    change->oldValue = q->getValue();
                    change->newValue = i;
                    q->setImmediateValue(i);
                    APP->history->push(change);
                }));
        }
        e.consume(this);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        const float op = module ? module->markers.read(sweep, APP->window->getFrameTime())[4] : 2.4f;
        const int first = int(op);
        const float blend = op - first;
        nvgSave(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, nvgRGB(234, 241, 250));
        nvgFontSize(vg, 11);
        char text[64];
        if (blend > 0)
            std::snprintf(text, sizeof(text), "%s ↔ %s", names[first], names[first+1]);
        else
            std::snprintf(text, sizeof(text), "%s", names[first]);
        nvgText(vg, 53, 11, text, nullptr);
        for (int i = 0; i < V::Count; ++i) {
            nvgBeginPath(vg);
            nvgCircle(vg, 11 + 12*i, 26, 3);
            nvgFillColor(vg, nvgLerpRGBA(nvgRGB(47, 61, 77), Basis::cyan(),
                                         std::max(0.f, 1.f - std::abs(op-i))));
            nvgFill(vg);
        }
        nvgFillColor(vg, nvgRGB(180, 202, 224));
        nvgFontSize(vg, 10);
        const char* formulas[] = {"A + B", "(A + B) / 2", "min(A, B)", "A × B / 10",
                                  "max(A, B)", "abs(A − B)", "A − B", "B shapes A"};
        if (blend > 0) {
            const int percent = int(std::round(100 * blend));
            std::snprintf(text, sizeof(text), "%d%%   /   %d%%", 100-percent, percent);
        } else {
            std::snprintf(text, sizeof(text), "%s", formulas[first]);
        }
        nvgText(vg, 53, 40, text, nullptr);
        nvgRestore(vg);
    }
};

struct VoltWidget : ModuleWidget {
    explicit VoltWidget(Volt* m) {
        setModule(m);
        setPanel(new Basis::ThemedPanel<VoltPanel>(240));
        for (float x : {7.5f, 232.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        for (int i = 0; i < 2; ++i) {
            const float x = 120*i;
            addInput(createInputCentered<ThemedPJ301MPort>({x+20,48}, m, i));
            addParam(createLightParamCentered<VCVLightButton<GreenLight>>({x+54,48}, m, Volt::LEARN+i, i));
            addParam(createParamCentered<CKSS>({x+80,44}, m, Volt::RANGE+i));
            auto* scope = createWidget<Scope>({x+6,64});
            scope->box.size = {108,78};
            scope->module = m;
            scope->index = i;
            addChild(scope);
            for (int j = 0; j < 5; ++j) {
                const auto p = VoltPanel::knob(i,j);
                const int id = Volt::SCALE + 2*j + i;
                if (j < 2) {
                    auto* knob = createParamCentered<Basis::Dial<34>>(p, m, id);
                    knob->color = VoltPanel::color(i);
                    addParam(knob);
                } else {
                    auto* knob = createParamCentered<Basis::Dial<26>>(p, m, id);
                    knob->color = VoltPanel::color(i);
                    knob->snap = j == 3;
                    addParam(knob);
                }
            }
        }
        addParam(createParamCentered<Basis::Dial<40>>({31,271}, m, Volt::OP));
        addParam(createParamCentered<Basis::Dial<30>>({186,272}, m, Volt::DEPTH));
        addInput(createInputCentered<ThemedPJ301MPort>({220,272}, m, Volt::CV));
        auto* math = createWidget<MathDisplay>({59,251});
        math->box.size = {106,50};
        math->module = m;
        addChild(math);
        for (int i = 0; i < Volt::OUTPUTS; ++i)
            addOutput(createOutputCentered<ThemedPJ301MPort>(VoltPanel::output(i), m, i));
    }

    void appendContextMenu(Menu* menu) override {
        auto* m = static_cast<Volt*>(module);
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createCheckMenuItem("Use A when B is unpatched", "",
            [m] { return m->copyA.load(); }, [m] { m->copyA = !m->copyA.load(); }));
        menu->addChild(createMenuLabel("Pitch after Steps (1 V/oct)"));
        std::vector<std::string> scales;
        for (const auto& scale : V::scales) scales.emplace_back(scale.name);
        menu->addChild(createIndexSubmenuItem("Scale", scales,
            [m] { return m->scale.load(); }, [m](int i) { m->scale = i; }));
        menu->addChild(createIndexSubmenuItem("Root", {roots, roots + 12},
            [m] { return m->rootNote.load(); }, [m](int i) { m->rootNote = i; }));
        std::vector<std::string> shifts;
        for (int i = -7; i <= 7; ++i)
            shifts.push_back((i > 0 ? "+" : "") + std::to_string(i));
        menu->addChild(createIndexSubmenuItem("B shift (scale degrees)", shifts,
            [m] { return m->shift.load() + 7; }, [m](int i) { m->shift = i - 7; }));
        menu->addChild(new MenuSeparator);
        for (int i = 0; i < 2; ++i)
            menu->addChild(createMenuItem(i ? "Clear B calibration" : "Clear A calibration", "",
                                          [m,i] { m->lanes[i].clear = true; }));
    }
};

} // namespace

Model* modelVolt = createModel<Volt, VoltWidget>("Volt");
