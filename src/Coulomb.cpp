// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/coulomb.hpp"
#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

using namespace rack;

namespace {

using Engine = Basis::DSP::Coulomb;

struct Coulomb : Module {
    enum Params { BPM, LENGTH, RATE_A, COUPLE, MEMORY, TAIL_A, CAPTURE, BURST, LEAK,
                  THRESH_A, DRAIN_A, RATE_B, THRESH_B, DRAIN_B, TAIL_B, SPLIT, PARAMS };
    enum Inputs { CLOCK, RESET, LOCK, TAKE, RATE_CV, LINK, MEM, DECAY, VELOCITY,
                  BURSTS, EXCITE_A, EXCITE_B, DECAY_B, INPUTS };
    enum Outputs { HIT, REPLY, VEL, ENV, LOOP, GATE_A, GATE_B, ENV_B, ENERGY_A, ENERGY_B, OUTPUTS };
    enum Lights { ENUMS(BARS, 64), ENUMS(PLAY, 32), ENUMS(REPEATS, 64), WIDTH, METER_A, METER_B, BUTTON, LIGHTS };

    static constexpr uint32_t initialSeed = 137;
    Engine rhythm{initialSeed};
    dsp::SchmittTrigger clock, reset, take, lock;
    dsp::BooleanTrigger button;
    dsp::ClockDivider display;
    double phase = 0, elapsed = 0, interval = 0;
    bool measured = false, temporary = false;

    Coulomb() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        configParam(BPM, 30, 300, 120, "Internal tempo", " BPM");
        configParam(LENGTH, 1, 32, 16, "Phrase length", " steps")->snapEnabled = true;
        configParam(COUPLE, -1, 1, -0.45f, "Couple (left to inhibit, right to synchronize)", "%", 0, 100);
        paramQuantities[COUPLE]->description = "In Split mode, turn left for A or right for B.";
        configSwitch(SPLIT, 0, 1, 0, "Live rhythm", {"Coupled", "Split"});
        configParam(MEMORY, -1, 1, 0, "Memory (live / replay / shuffle)", "%", 0, 100);
        configButton(CAPTURE, "Capture recent steps / return to live");
        configParam(BURST, 0, 1, 0.35f, "Burst", "%", 0, 100);
        configParam(LEAK, 0, 1, 0.2f, "Leak", "%", 0, 100);
        for (int i = 0; i < 2; ++i) {
            const std::string name = i ? "B " : "A ";
            configParam(i ? RATE_B : RATE_A, 0, 1, i ? 0.42f : 0.64f, name + "charge rate", "%", 0, 100);
            configParam(i ? THRESH_B : THRESH_A, 0, 1, i ? 0.39f : 0.5f, name + "threshold", "%", 0, 100);
            configParam(i ? DRAIN_B : DRAIN_A, 0, 1, i ? 0.65f : 0.88f, name + "drain per hit", "%", 0, 100);
            configParam(i ? TAIL_B : TAIL_A, 0, 1, i ? 0.22f : 0.48f, name + "tail", "%", 0, 100);
            configInput(EXCITE_A + i, name + "excitation (audio or CV)");
            configInput(i ? DECAY_B : DECAY, name + "tail CV (10%/V)");
            configOutput(HIT + i, name + "velocity-sensitive strike");
            configOutput(GATE_A + i, name + "gate");
            configOutput(i ? ENV_B : ENV, name + "envelope");
            configOutput(ENERGY_A + i, name + "charge");
        }
        configInput(CLOCK, "Clock (one pulse per step)");
        configInput(RESET, "Restart on next clock");
        configInput(LOCK, "Hold recent phrase");
        configInput(TAKE, "Toggle capture");
        configInput(RATE_CV, "Rate CV for both voices (10%/V)");
        configInput(LINK, "Couple CV (20%/V)");
        configInput(MEM, "Memory CV (20%/V)");
        configInput(BURSTS, "Burst CV (10%/V)");
        configInput(VELOCITY, "Live velocity, both voices (0–10 V)");
        configOutput(VEL, "Last strike velocity of A (0–10 V)");
        configOutput(LOOP, "Start of phrase");
        display.setDivision(64);
        clearClock();
    }

    void clearClock() {
        phase = elapsed = interval = 0;
        measured = temporary = false;
        clock.s = reset.s = take.s = lock.s = dsp::SchmittTrigger::LOW;
        button.s = dsp::BooleanTrigger::LOW;
        rhythm.reset();
        lights[WIDTH].setBrightness((rhythm.size ? std::min(rhythm.size, length()) : length()) / 32.f);
        lights[BUTTON].setBrightness(rhythm.size > 0);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        rhythm = Engine(initialSeed);
        clearClock();
    }

    void paramsFromJson(json_t* root) override {
        // Old presets omit the routing switch. Loading one after Split
        // should always restore the original coupled behavior.
        params[SPLIT].setValue(0);
        Module::paramsFromJson(root);
    }

    void onRandomize(const RandomizeEvent&) override {
        // Keep the running clock, routing and take. A captured phrase gets
        // variations that can be undone by returning Memory to center.
        auto draw = [](float lo, float hi) { return lo + random::uniform() * (hi - lo); };
        const bool busy = random::get<bool>();
        const bool linked = random::get<bool>();
        params[MEMORY].setValue(!rhythm.size ? 0.f :
            (random::get<bool>() ? draw(-0.55f, -0.2f) : draw(0.3f, 0.8f)));
        params[COUPLE].setValue(params[SPLIT].getValue() >= 0.5f ? draw(-0.45f, 0.45f)
            : linked ? draw(0.15f, 0.65f) : draw(-0.95f, -0.3f));
        params[LEAK].setValue(draw(0.08f, 0.32f));
        params[BURST].setValue(busy ? draw(0.45f, 0.94f) : draw(0.f, 0.28f));
        // Pair a longer anchor with a shorter, more syncopated reply.
        const int anchor = random::u32() % 2;
        for (int i = 0; i < 2; ++i) {
            const bool lead = i == anchor;
            params[i ? RATE_B : RATE_A].setValue((lead ? draw(0.5f, 0.61f) : draw(0.39f, 0.49f))
                + (busy ? 0.09f : 0.f));
            params[i ? THRESH_B : THRESH_A].setValue(lead ? draw(0.42f, 0.58f) : draw(0.32f, 0.48f));
            params[i ? DRAIN_B : DRAIN_A].setValue(draw(0.65f, 0.95f));
            params[i ? TAIL_B : TAIL_A].setValue(lead ? draw(0.46f, 0.78f) : draw(0.1f, 0.35f));
        }
    }

    json_t* dataToJson() override {
        auto* data = json_object();
        auto* rows = json_array();
        for (int i = 0; !temporary && i < rhythm.size; ++i) {
            auto* row = json_array();
            for (auto& n : rhythm.capture[i])
                json_array_append_new(row, json_pack("[ifff]", n.count, n.level, n.tail, n.drain));
            json_array_append_new(rows, row);
        }
        json_object_set_new(data, "capture", rows);
        json_object_set_new(data, "seed", json_integer(rhythm.seed));
        return data;
    }

    int length() { return clamp(int(std::round(params[LENGTH].getValue())), 1, 32); }

    // Convert the prototype's priorities to a fixed performance at the saved
    // density and shift. Old HIT and REPLY cables now drive the two strikes.
    bool migrate(Engine& restored, json_t* words) {
        if (json_array_size(words) != 16) return false;
        restored.size = std::min(16, length());
        const float density = params[RATE_A].getValue();
        const float shift = params[COUPLE].getValue();
        for (int i = 0; i < restored.size; ++i) {
            const auto word = json_integer_value(json_array_get(words, i));
            if (word <= 0 || word > UINT32_MAX) return false;
            const float rank = ((word & 65535) + 0.5f) / 65536.f;
            const float weight = i % 4 == 0 ? 1.f : (i % 2 == 0 ? 0.4f : -0.7f);
            const bool a = rank + (2 * shift - 1) * weight * rank * (1 - rank) < density;
            auto& n = restored.capture[i][a ? 0 : 1];
            n.count = 1;
            n.level = a ? 0.3f + 0.45f * (word >> 16) / 65535.f : 1;
            n.tail = a ? params[TAIL_A].getValue() : 0.25f;
            n.drain = 0.5f;
        }
        params[MEMORY].setValue(0);
        params[COUPLE].setValue(-1);
        return true;
    }

    void dataFromJson(json_t* data) override {
        const auto seed = json_integer_value(json_object_get(data, "seed"));
        if (seed <= 0 || seed > UINT32_MAX) return;
        Engine restored(seed);
        auto* rows = json_object_get(data, "capture");
        if (!rows) {
            if (!migrate(restored, json_object_get(data, "phrase"))) return;
        } else {
            if (!json_is_array(rows) || json_array_size(rows) > Engine::steps) return;
            restored.size = json_array_size(rows);
            for (int i = 0; i < restored.size; ++i) {
                auto* row = json_array_get(rows, i);
                if (json_array_size(row) != 2) return;
                for (int j = 0; j < 2; ++j) {
                    auto& n = restored.capture[i][j];
                    double level, tail, drain;
                    if (json_unpack(json_array_get(row, j), "[iFFF!]", &n.count, &level, &tail, &drain)
                        || n.count < 0 || n.count > 4 || level < 0 || level > 1
                        || tail < 0 || tail > 1 || drain < 0 || drain > 1) return;
                    n.level = level;
                    n.tail = tail;
                    n.drain = drain;
                }
            }
        }
        rhythm = restored;
        clearClock();
    }

    void process(const ProcessArgs& args) override {
        const double dt = args.sampleTime;
        const double internal = 15. / params[BPM].getValue();
        if (reset.process(inputs[RESET].getVoltage(), 0.1f, 1.f)) {
            rhythm.reset();
            phase = elapsed = 0;
            measured = false;
            interval = 0;
        }
        const bool manual = button.process(params[CAPTURE].getValue() > 0.5f);
        if (take.process(inputs[TAKE].getVoltage(), 0.1f, 1.f) || manual) {
            rhythm.toggle(length());
            temporary = false;
        }
        lock.process(inputs[LOCK].getVoltage(), 0.1f, 1.f);
        if (lock.isHigh() && !rhythm.size && rhythm.available) {
            rhythm.toggle(length());
            temporary = true;
        }
        if (temporary && !lock.isHigh()) {
            rhythm.toggle(length());
            temporary = false;
        }
        bool tick = clock.process(inputs[CLOCK].getVoltage(), 0.1f, 1.f);
        if (inputs[CLOCK].isConnected()) {
            elapsed += dt;
            if (tick) {
                if (measured) interval = std::min(60., std::max(2 * dt, elapsed));
                elapsed = 0;
                measured = true;
            }
            phase = 0;
        } else {
            measured = false;
            elapsed = 0;
            phase += dt / internal;
            tick = phase >= 1;
            if (tick) phase -= 1;
        }
        const double period = measured && interval > 0 ? interval : internal;
        auto cv = [&](int p, int input) {
            return Engine::unit(params[p].getValue() + 0.1f * inputs[input].getVoltage());
        };
        Engine::Controls c;
        c.voice[0].charge = cv(RATE_A, RATE_CV);
        c.voice[1].charge = cv(RATE_B, RATE_CV);
        c.leak = params[LEAK].getValue();
        rhythm.loop = std::max(0., rhythm.loop - dt);
        for (int i = 0; i < 2; ++i) {
            auto& t = rhythm.tank[i];
            t.advance(dt, tick);
            t.integrate(dt, period, c.voice[i], c.leak, inputs[EXCITE_A + i].getVoltage());
        }
        if (tick) {
            c.length = length();
            c.split = params[SPLIT].getValue() >= 0.5f;
            c.coupling = clamp(params[COUPLE].getValue() + 0.2f * inputs[LINK].getVoltage(), -1.f, 1.f);
            c.memory = lock.isHigh() ? 0 : clamp(params[MEMORY].getValue() + 0.2f * inputs[MEM].getVoltage(), -1.f, 1.f);
            if (std::abs(c.memory) < 0.02f) c.memory = 0;
            c.burst = cv(BURST, BURSTS);
            c.velocity = Engine::unit(inputs[VELOCITY].getNormalVoltage(10) * 0.1f);
            for (int i = 0; i < 2; ++i) {
                c.voice[i].threshold = params[i ? THRESH_B : THRESH_A].getValue();
                c.voice[i].discharge = params[i ? DRAIN_B : DRAIN_A].getValue();
                c.voice[i].tail = cv(i ? TAIL_B : TAIL_A, i ? DECAY_B : DECAY);
            }
            rhythm.tick(c, period);
        }
        const bool refresh = display.process();
        for (int i = 0; i < 2; ++i) {
            auto& t = rhythm.tank[i];
            // Leave one low sample if an early external edge retriggers a gate.
            auto pulse = [&](int port, double time, float volts) {
                auto& out = outputs[port];
                out.setVoltage(time > 0 && !(t.fired && out.getVoltage() > 0) ? volts : 0);
            };
            pulse(HIT + i, t.strike, 10 * t.level);
            pulse(GATE_A + i, t.gate, 10);
            outputs[i ? ENV_B : ENV].setVoltage(10 * t.envelope);
            outputs[ENERGY_A + i].setVoltage(10 * t.energy);
            if (refresh) lights[METER_A + i].setBrightness(t.energy);
        }
        outputs[VEL].setVoltage(10 * rhythm.tank[0].level);
        outputs[LOOP].setVoltage(rhythm.loop > 0 ? 10 : 0);
        if (refresh) {
            const int count = rhythm.size ? std::min(rhythm.size, length()) : length();
            lights[WIDTH].setBrightness(count / 32.f);
            for (int i = 0; i < Engine::steps; ++i) {
                for (int j = 0; j < 2; ++j) {
                    const auto& n = rhythm.display[i][j];
                    lights[REPEATS + j * 32 + i].setBrightness(n.count * 0.25f);
                    lights[BARS + j * 32 + i].setBrightness(i < count ? std::max(0.06f, n.level) : 0);
                }
                lights[PLAY + i].setBrightness(i == rhythm.position);
            }
            lights[BUTTON].setBrightness(rhythm.size > 0);
        }
    }
};

struct Pattern : widget::TransparentWidget {
    Coulomb* module = nullptr;

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        auto rect = [&](float x, float y, float w, float h, NVGcolor color) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, w, h, 0.8f);
            nvgFillColor(vg, color);
            nvgFill(vg);
        };
        auto read = [&](int id, float fallback) {
            return module ? module->lights[id].getBrightness() : fallback;
        };
        const int width = clamp(int(std::round(32 * read(Coulomb::WIDTH, 0.5f))), 1, 32);
        const bool captured = read(Coulomb::BUTTON, 0) > 0;
        const bool split = module && module->params[Coulomb::SPLIT].getValue() >= 0.5f;
        nvgSave(vg);
        auto font = APP->window->loadFont(asset::plugin(pluginInstance, "res/LiberationSans-Bold.ttf"));
        nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFontSize(vg, 8.5f);
        const auto dim = nvgRGB(184, 201, 216);
        auto badge = [&](float x, const char* label, NVGcolor color) {
            rect(x - 25, 4, 50, 14, Basis::screenField());
            nvgFillColor(vg, color);
            nvgText(vg, x, 11, label, nullptr);
        };
        badge(43, string::f("%s %d", captured ? "LOOP" : "LIVE", width).c_str(),
              captured ? nvgRGB(130, 236, 157) : Basis::cyan());
        badge(197, split ? "SPLIT" : "COUPLED", split ? Basis::pink() : dim);
        nvgRestore(vg);

        const float pitch = 196.f / width;
        const float bar = std::min(27.f, pitch - 2);
        // Keep a visible cursor even on rests and at the full 32 steps.
        for (int i = 0; i < width; ++i) {
            const float x = 8 + pitch * i;
            if (i && !(i % 4)) rect(x - 0.5f, 25, 1, 44, nvgRGB(38, 56, 72));
            if (read(Coulomb::PLAY + i, i == 10) > 0)
                rect(x, 24, pitch, 46, nvgRGBA(255, 222, 136, 44));
        }
        for (int j = 0; j < 2; ++j) {
            const auto color = j ? Basis::pink() : Basis::cyan();
            const float baseline = 43 + 24 * j;
            const float charge = read(Coulomb::METER_A + j, j ? 0.4f : 0.8f);
            for (int k = 0; k < 10; ++k)
                rect(209 + 2.5f * k, baseline - 16, 1.8f, 16,
                     k < charge * 10 ? color : nvgRGB(38, 56, 72));
            for (int i = 0; i < width; ++i) {
                const float x = 8 + pitch * (i + 0.5f) - bar / 2;
                const float h = read(Coulomb::BARS + 32 * j + i,
                    (i + j * 2) % 4 == 0 ? 0.91f : ((i + j) % 3 ? 0.06f : 0.48f));
                const int hits = int(std::round(4 * read(Coulomb::REPEATS + 32 * j + i,
                    h <= 0.06f ? 0.f : (i == 6 ? 0.75f : 0.25f))));
                if (!hits) rect(x, baseline - 1, bar, 1, nvgRGB(77, 99, 119));
                const float stride = (bar + 0.6f) / std::max(1, hits);
                float height = 17 * h;
                for (int k = 0; k < hits; ++k) {
                    rect(x + k * stride, baseline - height, stride - 0.6f, height, color);
                    height *= 0.78f;
                }
                if (!j && read(Coulomb::PLAY + i, i == 10) > 0)
                    rect(x, 45, bar, 3, nvgRGB(255, 222, 136));
            }
        }
    }
};

struct PanelDesign {
    static Vec point(int column, float y) { return {18.5f + 29 * column, y}; }
    static Vec main(int i) { return {22.5f + 39 * i, 97}; }
    struct Artwork : widget::Widget {
        bool dark = settings::preferDarkPanels;
        void draw(const DrawArgs& args) override {
            Basis::Face f(args.vg, dark, 240, "COULOMB");
            f.rect(3, 21, 234, 52, 5, Basis::screenBackground());
            f.group(3, 76, 234, 51);
            const char* master[] = {"Tempo", "Length", "Memory", "Couple", "Burst", "Leak"};
            for (int i = 0; i < 6; ++i) f.label(main(i).x, 118, master[i], 10, f.ink);
            const char* voice[] = {"Rate", "Thresh", "Drain", "Tail", "RATE", "TAIL", "EXC A", "VEL"};
            const char* control[] = {"CLK", "RST", "LOCK", "CAP", "MEM", "LINK", "BST", "TAKE"};
            const char* out[] = {"STR", "GATE", "ENV", "CHG"};
            for (int j = 0; j < 2; ++j) {
                const auto color = j ? Basis::pink() : Basis::cyan();
                const float y = 130 + 58 * j;
                f.group(3, y, 234, 55);
                f.rect(6, y + 2, 114, 2, 1, color);
                f.rect(120, y + 6, 1, 43, 0, f.line);
                f.rect(206, y + 1, 30, 53, 4, f.ink);
                f.rect(3 + 118 * j, 316, 116, 47, 5, f.ink);
                f.rect(8 + 118 * j, 317, 106, 2, 1, color);
                for (int i = 0; i < 8; ++i) {
                    const char* name = voice[i];
                    if (j && i == 4) name = "VEL";
                    if (j && i == 6) name = "EXC B";
                    if (j && i == 7) name = "LOOP";
                    f.label(point(i, 0).x, y + 45, name, i < 4 ? 9.f : 8.5f,
                            i == 7 ? f.paper : (i == 4 || i == 5 ? f.mod : f.ink));
                }
            }
            f.group(3, 246, 234, 67);
            f.label(61, 257, "TRANSPORT", 8.5f, f.accent);
            f.label(163, 257, "MODULATION", 8.5f, f.mod);
            f.label(221, 257, "REC", 8.5f, f.ink);
            for (int i = 0; i < 8; ++i) {
                f.label(point(i, 0).x, 302, control[i], 9, i >= 4 && i < 7 ? f.mod : f.ink);
                f.label(point(i, 0).x, 355, out[i % 4], 9, f.paper);
            }
        }
    };
};

struct CoulombWidget : ModuleWidget {
    explicit CoulombWidget(Coulomb* m) {
        using P = PanelDesign;
        using C = Coulomb;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>(240));
        for (float x : {7.5f, 232.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        auto* pattern = new Pattern;
        pattern->module = m;
        pattern->box.size = {240, 74};
        addChild(pattern);
        const int master[] = {C::BPM, C::LENGTH, C::MEMORY, C::COUPLE, C::BURST, C::LEAK};
        for (int i = 0; i < 6; ++i) {
            auto* dial = createParamCentered<Basis::Dial<30>>(P::main(i), m, master[i]);
            dial->snap = master[i] == C::LENGTH;
            addParam(dial);
        }
        const int knobs[] = {C::RATE_A, C::THRESH_A, C::DRAIN_A, C::TAIL_A,
                             C::RATE_B, C::THRESH_B, C::DRAIN_B, C::TAIL_B};
        const int cv[] = {C::RATE_CV, C::DECAY, C::EXCITE_A, C::VELOCITY, C::DECAY_B, C::EXCITE_B};
        const int ports[] = {C::CLOCK, C::RESET, C::LOCK, C::TAKE, C::MEM, C::LINK, C::BURSTS};
        const int out[] = {C::HIT, C::GATE_A, C::ENV, C::ENERGY_A, C::REPLY, C::GATE_B, C::ENV_B, C::ENERGY_B};
        for (int j = 0; j < 2; ++j) {
            const float y = 153 + 58 * j;
            for (int i = 0; i < 4; ++i) {
                auto* dial = createParamCentered<Basis::Dial<26>>(P::point(i, y), m, knobs[4 * j + i]);
                if (j) dial->color = Basis::pink();
                addParam(dial);
            }
            for (int i = 0; i < 3; ++i)
                addInput(createInputCentered<ThemedPJ301MPort>(P::point(i + 4, y), m, cv[3 * j + i]));
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::point(7, y), m, j ? C::LOOP : C::VEL));
        }
        for (int i = 0; i < 7; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(P::point(i, 281), m, ports[i]));
        addParam(createLightParamCentered<VCVLightButton<MediumLight<GreenLight>>>(P::point(7, 281), m, C::CAPTURE, C::BUTTON));
        for (int i = 0; i < 8; ++i)
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::point(i, 337), m, out[i]));
    }

    void appendContextMenu(Menu* menu) override {
        auto* m = getModule<Coulomb>();
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createCheckMenuItem("Split clock between A and B", "",
            [m] { return m->params[Coulomb::SPLIT].getValue() >= 0.5f; },
            [m] {
                auto* q = m->paramQuantities[Coulomb::SPLIT];
                auto* change = new history::ParamChange;
                change->moduleId = m->id;
                change->paramId = Coulomb::SPLIT;
                change->name = "toggle split clock";
                change->oldValue = q->getValue();
                change->newValue = change->oldValue >= 0.5f ? 0.f : 1.f;
                q->setImmediateValue(change->newValue);
                APP->history->push(change);
            }));
    }
};

} // namespace

Model* modelCoulomb = createModel<Coulomb, CoulombWidget>("Coulomb");
