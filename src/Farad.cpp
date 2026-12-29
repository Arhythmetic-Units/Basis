// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/farad.hpp"
#include "rack_extensions/farad.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

using namespace rack;

namespace {

struct Farad : Module {
    enum Params { A, D, S, R, RISE, TIME, FALL, MODE, FIRE, CHARGE, VELOCITY_DEPTH, PARAMS };
    enum Inputs { ATTACK_CV, DECAY_CV, SUSTAIN_CV, RELEASE_CV, TIME_CV, GATE, TRIG, VELOCITY, CHARGE_CV, INPUTS };
    enum Outputs { ENV, BIPOLAR, EOC, LAG, DIFF, OUTPUTS };
    enum Lights { ENUMS(STAGE, 4), ENUMS(SELECTED, 4), MANUAL, LIGHTS };

    Basis::DSP::Farad voices[PORT_MAX_CHANNELS];
    Basis::DSP::Farad reference;
    Basis::FaradHistory history;
    int active = 0;
    dsp::ClockDivider display;

    Farad() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        configParam(A, -1, 14, 4, "Attack", " ms", 2);
        configParam(D, -1, 14, 8, "Decay", " ms", 2);
        configParam(S, 0, 1, 0.65f, "Sustain", "%", 0, 100);
        configParam(R, -1, 14, 9, "Release", " ms", 2);
        configParam(RISE, -1, 1, 0, "Attack curvature", "%", 0, 100);
        configParam(TIME, -4, 4, 0, "Time multiplier", "×", 2);
        configParam(FALL, -1, 1, 0, "Decay and release curvature", "%", 0, 100);
        configSwitch(MODE, 0, 3, Basis::DSP::Farad::Loop, "Mode", {"ADSR", "AD", "Loop", "Gated loop"});
        configButton(FIRE, "Fire (manual gate)");
        configParam(CHARGE, 0, 1, 0, "Charge", "%", 0, 100);
        configParam(VELOCITY_DEPTH, -1, 1, 0, "Velocity response", "%", 0, 100);
        configInput(VELOCITY, "Velocity (0–10 V)");
        configInput(CHARGE_CV, "Charge (10%/V)");
        configInput(ATTACK_CV, "Attack time (+1 V doubles duration)");
        configInput(DECAY_CV, "Decay time (+1 V doubles duration)");
        configInput(SUSTAIN_CV, "Sustain (10%/V)");
        configInput(RELEASE_CV, "Release time (+1 V doubles duration)");
        configInput(TIME_CV, "All times (+1 V doubles duration)");
        configInput(GATE, "Gate");
        configInput(TRIG, "Retrigger");
        configOutput(ENV, "Envelope (0–10 V)");
        configOutput(BIPOLAR, "Bipolar envelope (±5 V)");
        configOutput(EOC, "End of cycle");
        configOutput(LAG, "Optical lag (0–10 V)");
        configOutput(DIFF, "Envelope minus lag (±10 V)");
        display.setDivision(16);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        active = 0;
        reference = {};
        history.elapsed = 0;
        for (auto& column : history.columns) column.store(0, std::memory_order_relaxed);
        display.reset();
    }

    void process(const ProcessArgs& args) override {
        int count = 1;
        for (auto& input : inputs) count = std::max(count, input.getChannels());
        for (auto& output : outputs) output.setChannels(count);
        for (int i = active; i < count; ++i) voices[i] = {};
        active = count;
        const auto mode = static_cast<Basis::DSP::Farad::Mode>(std::lround(params[MODE].getValue()));
        const float rise = std::exp2(4 * params[RISE].getValue());
        const float fall = std::exp2(-4 * params[FALL].getValue());
        const bool fire = params[FIRE].getValue() > 0.5f;
        for (int i = 0; i < count; ++i) {
            const float time = params[TIME].getValue() + inputs[TIME_CV].getPolyVoltage(i);
            auto seconds = [&](int knob, int cv) {
                return 0.001 * std::exp2(clamp(params[knob].getValue() + time
                    + inputs[cv].getPolyVoltage(i), -2.f, 18.f));
            };
            const float sustain = clamp(params[S].getValue() + inputs[SUSTAIN_CV].getPolyVoltage(i) * 0.1f, 0.f, 1.f);
            auto& voice = voices[i];
            const Basis::DSP::Farad::Controls controls{mode, seconds(A, ATTACK_CV), seconds(D, DECAY_CV),
                sustain, seconds(R, RELEASE_CV), rise, fall};
            const float gate = fire ? 10.f : inputs[GATE].getPolyVoltage(i);
            const float trig = inputs[TRIG].getPolyVoltage(i);
            const float charge = clamp(params[CHARGE].getValue() + inputs[CHARGE_CV].getPolyVoltage(i) * 0.1f, 0.f, 1.f);
            const float velocity = clamp(inputs[VELOCITY].getNormalPolyVoltage(10.f, i) * 0.1f, 0.f, 1.f);
            voice.process(args.sampleTime, controls, gate, trig, charge, params[VELOCITY_DEPTH].getValue(), velocity);
            if (i == 0) {
                // The scope compares voice one with the same timing and gates
                // before charge and velocity shape the contour.
                reference.process(args.sampleTime, controls, gate, trig);
                history.push(args.sampleTime, reference.value, voice.value, voice.lag, voice.charge);
            }
            outputs[LAG].setVoltage(10 * voice.lag, i);
            outputs[DIFF].setVoltage(10 * (voice.value - voice.lag), i);
            outputs[ENV].setVoltage(10 * voice.value, i);
            outputs[BIPOLAR].setVoltage(10 * voice.value - 5, i);
            outputs[EOC].setVoltage(voice.pulse > 0 ? 10.f : 0.f, i);
        }
        if (display.process()) {
            for (int i = 0; i < 4; ++i)
                lights[STAGE + i].setBrightnessSmooth(voices[0].stage == i + 1, 16 * args.sampleTime);
            for (int i = 0; i < 4; ++i)
                lights[SELECTED + i].setBrightness(mode == i);
            lights[MANUAL].setBrightness(fire);
        }
    }
};

struct FaradWidget : ModuleWidget {
    explicit FaradWidget(Farad* m) {
        using P = Basis::FaradPanel;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>(210));
        addChild(new Basis::FaradScope(m ? &m->history : nullptr));
        for (float x : {7.5f, 202.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        const int trims[] = {Farad::RISE, Farad::TIME, Farad::FALL, Farad::VELOCITY_DEPTH};
        for (int i = 0; i < 4; ++i) {
            auto p = P::main(i);
            addParam(createParamCentered<Basis::Dial<38>>(p, m, Farad::A + i));
            addChild(createLightCentered<Basis::SignalLight>(p.plus({18, -18}), m, Farad::STAGE + i));
            addParam(createParamCentered<Basis::Dial<30>>(P::trim(i), m, trims[i]));
            addChild(createLightCentered<Basis::SignalLight>(P::select(i), m, Farad::SELECTED + i));
        }
        auto* charge = createParamCentered<Basis::Dial<40>>(P::charge(), m, Farad::CHARGE);
        charge->color = Basis::stripColor(3);
        addParam(charge);
        auto* mode = createParamCentered<Basis::Dial<26>>(P::mode(), m, Farad::MODE);
        mode->snap = true;
        addParam(mode);
        addParam(createLightParamCentered<VCVLightButton<GreenLight>>(P::button(), m, Farad::FIRE, Farad::MANUAL));
        const int cv[] = {Farad::ATTACK_CV, Farad::DECAY_CV, Farad::SUSTAIN_CV, Farad::RELEASE_CV,
                          Farad::TIME_CV, Farad::VELOCITY, Farad::CHARGE_CV};
        for (int i = 0; i < 7; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(P::port(i, true), m, cv[i]));
        for (int i = 0; i < 2; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(P::port(i, false), m, Farad::GATE + i));
        const int ports[] = {Farad::ENV, Farad::LAG, Farad::DIFF, Farad::BIPOLAR, Farad::EOC};
        for (int i = 0; i < 5; ++i)
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::port(i + 2, false), m, ports[i]));
    }
};

} // namespace

Model* modelFarad = createModel<Farad, FaradWidget>("Farad");
