// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/ampere.hpp"
#include "rack_extensions/ampere.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>

using namespace rack;

namespace {

using Core = Basis::DSP::Ampere;

struct Ampere : Module {
    enum Params {
        MODE, LINK, ENUMS(RISE, 2), ENUMS(FALL, 2), ENUMS(SHAPE, 2), ENUMS(TIME, 2),
        ENUMS(FIRE, 2), ENUMS(CYCLE, 2), ENUMS(FREEZE, 2), ENUMS(DEPTH, 2),
        ENUMS(TARGET, 2), ENUMS(RESPONSE, 2), ENUMS(MASS, 2), VIEW, PARAMS
    };
    enum Inputs { ENUMS(IN, 2), ENUMS(TRIG, 2), ENUMS(CV, 2), ENUMS(HOLD, 2), LINK_CV, INPUTS };
    enum Outputs { ENUMS(OUT, 2), ENUMS(EOC, 2), MEAN, DIFF, MINIMUM, MAXIMUM, MULT, CROSS, OUTPUTS };
    enum Lights { ENUMS(BUTTON, 6), LIGHTS };
    Basis::AmpereHistory history;
    std::atomic<float> state[7]{};
    Core voices[PORT_MAX_CHANNELS];
    int active = 0;
    dsp::ClockDivider display;

    Ampere() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        configSwitch(MODE, 0, Core::Modes - 1, 0, "Interaction",
                     {"Free", "Relay", "Lock", "Gravity", "Couple"});
        configParam(LINK, 0, 1, 0.5f, "Link", "%", 0, 100);
        configSwitch(VIEW, 0, 2, 0, "Scope", {"XY", "Time", "Phase"});
        configInput(LINK_CV, "Link CV (10%/V)");
        configOutput(MEAN, "Mean of A and B");
        configOutput(DIFF, "A minus B");
        configOutput(MINIMUM, "Minimum");
        configOutput(MAXIMUM, "Maximum");
        configOutput(MULT, "A times B divided by 10 V");
        configOutput(CROSS, "Crossing trigger");
        for (int i = 0; i < 2; ++i) {
            const std::string ch = i ? "B " : "A ";
            configParam(RISE + i, -10, 6, -3, ch + "rise", " s", 2);
            configParam(FALL + i, -10, 6, -1, ch + "fall", " s", 2);
            configParam(SHAPE + i, -1, 1, 0, ch + "shape", "%", 0, 100);
            configParam(TIME + i, -1, 1, 1, ch + "time CV depth", "%", 0, 100);
            configParam(DEPTH + i, -1, 1, 0.5f, ch + "coupling from " + (i ? "A" : "B"), "%", 0, 100);
            configSwitch(TARGET + i, 0, 2, 0, ch + "coupling target", {"Both", "Rise", "Fall"});
            configSwitch(RESPONSE + i, 0, 4, 0, ch + "response", {"Curve", "S-curve", "Steps", "Elastic", "Inertia"});
            configParam(MASS + i, 0, 1, 0.4f, ch + "spring mass", "%", 0, 100);
            configButton(FIRE + i, ch + "trigger");
            configSwitch(CYCLE + i, 0, 1, 1, ch + "cycle", {"Off", "On"});
            configSwitch(FREEZE + i, 0, 1, 0, ch + "freeze", {"Off", "On"});
            configInput(IN + i, ch + "slew");
            configInput(TRIG + i, ch + "trigger");
            configInput(CV + i, ch + "time CV (+1 V doubles duration at full positive depth)");
            configInput(HOLD + i, ch + "freeze");
            configOutput(OUT + i, ch + "function");
            configOutput(EOC + i, ch + "end of cycle");
            configBypass(IN + i, OUT + i);
        }
        display.setDivision(32);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        active = 0;
        history.head.store(0);
        history.elapsed = 0;
        history.events = 0;
    }

    void process(const ProcessArgs& args) override {
        const auto mode = static_cast<Core::Mode>(int(params[MODE].getValue() + 0.5f));
        int count = 1;
        for (auto& input : inputs) count = std::max(count, input.getChannels());
        for (auto& output : outputs) output.setChannels(count);
        for (int c = active; c < count; ++c) voices[c] = {};
        active = count;
        Core::Input in[2];
        for (int i = 0; i < 2; ++i) {
            in[i].rise = std::exp2(params[RISE + i].getValue());
            in[i].fall = std::exp2(params[FALL + i].getValue());
            in[i].shape = params[SHAPE + i].getValue();
            in[i].depth = params[DEPTH + i].getValue();
            in[i].mass = params[MASS + i].getValue();
            in[i].response = static_cast<Core::Response>(int(params[RESPONSE + i].getValue() + 0.5f));
            in[i].target = static_cast<Core::Target>(int(params[TARGET + i].getValue() + 0.5f));
            in[i].fire = params[FIRE + i].getValue() > 0.5f;
            in[i].cycle = params[CYCLE + i].getValue() > 0.5f;
        }
        auto link = [&](int c) {
            return clamp(params[LINK].getValue() + 0.1f * inputs[LINK_CV].getPolyVoltage(c), 0.f, 1.f);
        };
        for (int c = 0; c < count; ++c) {
            for (int i = 0; i < 2; ++i) {
                in[i].signal = inputs[IN + i].getPolyVoltage(c);
                in[i].trigger = inputs[TRIG + i].getPolyVoltage(c);
                in[i].freeze = std::max(inputs[HOLD + i].getPolyVoltage(c), 10 * params[FREEZE + i].getValue());
                in[i].octaves = params[TIME + i].getValue() * clamp(inputs[CV + i].getPolyVoltage(c), -10.f, 10.f);
            }
            voices[c].process(args.sampleTime, in, mode, link(c));
            const double a = voices[c].channel[0].volts, b = voices[c].channel[1].volts;
            outputs[MEAN].setVoltage(0.5 * (a + b), c);
            outputs[DIFF].setVoltage(a - b, c);
            outputs[MINIMUM].setVoltage(std::min(a,b), c);
            outputs[MAXIMUM].setVoltage(std::max(a,b), c);
            outputs[MULT].setVoltage(0.1 * a * b, c);
            outputs[CROSS].setVoltage(voices[c].cross > 0 ? 10 : 0, c);
            for (int i = 0; i < 2; ++i) {
                const auto& ch = voices[c].channel[i];
                outputs[OUT + i].setVoltage(ch.volts, c);
                outputs[EOC + i].setVoltage(ch.pulse > 0 ? 10 : 0, c);
            }
        }
        history.push(voices[0], args.sampleTime);
        if (!display.process()) return;
        state[0].store(mode, std::memory_order_relaxed);
        state[1].store(std::round(params[VIEW].getValue()), std::memory_order_relaxed);
        state[2].store(link(0), std::memory_order_relaxed);
        for (int i = 0; i < 2; ++i) {
            const auto& ch = voices[0].channel[i];
            lights[BUTTON + i].setBrightness(ch.stage != Core::Channel::Track);
            lights[BUTTON + 2 + i].setBrightness(in[i].cycle);
            lights[BUTTON + 4 + i].setBrightness(ch.frozen);
            state[3 + i].store(in[i].response, std::memory_order_relaxed);
            state[5 + i].store(in[i].target, std::memory_order_relaxed);
        }
    }
};

struct AmpereWidget : ModuleWidget {
    explicit AmpereWidget(Ampere* m) {
        using P = Basis::AmperePanel;
        using A = Ampere;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>(300));
        for (float x : {7.5f, 292.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        addChild(new Basis::AmpereScope(m ? &m->history : nullptr, m ? m->state : nullptr));
        const int middle[] = {A::MODE, A::LINK, A::VIEW};
        for (int j = 0; j < 3; ++j) {
            auto* knob = createParamCentered<Basis::Dial<28>>(P::middle(j), m, middle[j]);
            knob->snap = j != 1;
            if (j == 1) knob->color = Basis::pink();
            addParam(knob);
        }
        for (int i = 0; i < 2; ++i) {
            const int knobs[] = {A::RISE,A::FALL,A::SHAPE,A::TIME,A::DEPTH,A::TARGET,A::RESPONSE,A::MASS};
            for (int j = 0; j < 8; ++j) {
                auto* knob = createParamCentered<Basis::Dial<28>>(P::knob(i,j), m, knobs[j]+i);
                knob->snap = j == 5 || j == 6;
                if (i) knob->color = Basis::pink();
                addParam(knob);
            }
            addParam(createLightParamCentered<VCVLightButton<GreenLight>>(P::button(i, 0), m, A::FIRE + i, A::BUTTON + i));
            addParam(createLightParamCentered<VCVLightLatch<YellowLight>>(P::button(i, 1), m, A::CYCLE + i, A::BUTTON + 2 + i));
            addParam(createLightParamCentered<VCVLightLatch<BlueLight>>(P::button(i, 2), m, A::FREEZE + i, A::BUTTON + 4 + i));
            for (int j = 0; j < 4; ++j)
                addInput(createInputCentered<ThemedPJ301MPort>(P::input(i ? 8-j : j), m, A::IN + 2*j + i));
        }
        addInput(createInputCentered<ThemedPJ301MPort>(P::input(4), m, A::LINK_CV));
        const int outs[] = {A::OUT,A::EOC,A::MEAN,A::DIFF,A::MINIMUM,A::MAXIMUM,A::MULT,A::CROSS,A::EOC+1,A::OUT+1};
        for (int j = 0; j < 10; ++j)
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::output(j), m, outs[j]));
    }
};

} // namespace

Model* modelAmpere = createModel<Ampere, AmpereWidget>("Ampere");
