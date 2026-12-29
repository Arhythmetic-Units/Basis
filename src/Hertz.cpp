// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/hertz.hpp"
#include "rack_extensions/halo.hpp"
#include "rack_extensions/hertz.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

using namespace rack;

namespace {

struct Hertz : Module {
    enum Params { CUTOFF, FM, RES, GAIN, MELT, DEPTH, DRIVE, ACCENT, DAMP, PARAMS };
    enum Inputs { A, B, PITCH, FM_CV, RES_CV, VCA, MELT_CV, STRIKE, INPUTS };
    enum Outputs { LP, BP, HP, OUTPUTS };
    enum Lights { ENUMS(PATH, 25), ENUMS(FREQ, 15), ENUMS(Q, 15), LIGHTS };
    struct Voice {
        Basis::DSP::Hertz filter;
        float position = -1;
        float note = 0;
    } voices[PORT_MAX_CHANNELS];
    std::atomic<int> rotation{0};
    int previousChannels = 0, pool = 1, current = -1;
    bool held = false;
    dsp::ClockDivider display;

    Hertz() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        configParam(CUTOFF, std::log2(0.001f), 0, std::log2(0.05f), "Cutoff", " Hz", 2, 20000);
        configParam(FM, -1, 1, 0, "FM amount", "%", 0, 100);
        configParam(RES, 0, 1, 0.72f, "Resonance", "%", 0, 100);
        configParam(GAIN, 0, 2, 1, "Input A gain", " dB", -10, 20);
        configParam(MELT, 0, 1, 0.25f, "Melt", "%", 0, 100);
        configParam(DEPTH, -1, 1, 1, "Melt CV depth", "%", 0, 100);
        configParam(DRIVE, 0, 1, 0, "Drive", "%", 0, 100);
        configParam(ACCENT, 0, 1, 0.2f, "Accent", "%", 0, 100);
        configParam(DAMP, 0, 1, 0, "Dynamic resonance damping", "%", 0, 100);
        configInput(STRIKE, "Strike (1–10 V)");
        configInput(A, "Audio A");
        configInput(B, "Audio B");
        configInput(PITCH, "Cutoff (1 V/oct)");
        configInput(FM_CV, "Exponential FM (1 V/oct at full depth)");
        configInput(RES_CV, "Resonance CV (10%/V)");
        configInput(VCA, "VCA (0–10 V)");
        configInput(MELT_CV, "Melt CV (10%/V at full depth)");
        configOutput(LP, "Low-pass");
        configOutput(BP, "Band-pass");
        configOutput(HP, "High-pass");
        for (int i = 0; i < OUTPUTS; ++i) configBypass(A, i);
        display.setDivision(32);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        rotation = 0;
        // Keep an already-high gate from sounding again after Initialize.
        previousChannels = channelCount();
        for (int i = 0; i < previousChannels; ++i) {
            voices[i] = {};
            voices[i].filter.gate = inputs[STRIKE].getPolyVoltage(i) >= 1.f;
        }
        display.reset();
        show(params[MELT].getValue(), params[CUTOFF].getValue(), params[RES].getValue());
        pool = 1;
        current = -1;
        held = false;
    }

    void onRandomize(const RandomizeEvent&) override {
        auto set = [&](int id, float value) {
            if (paramQuantities[id]->randomizeEnabled) params[id].setValue(value);
        };
        auto range = [](float low, float high) {
            return low + random::uniform() * (high - low);
        };
        // Preserve the mix, both CV depths and the tuning of played notes.
        const bool strike = inputs[STRIKE].isConnected() ||
            (rotation.load() && !inputs[A].isConnected() && !inputs[B].isConnected());
        const bool pitched = strike || inputs[PITCH].isConnected();
        if (!pitched) set(CUTOFF, range(std::log2(180.f / 20000), std::log2(4800.f / 20000)));

        // Let long rings breathe. Shorter hits can take more drive and damping.
        const float ring = random::uniform();
        set(RES, strike ? 0.85f + 0.14f * ring : 0.32f + 0.61f * ring);
        set(DAMP, (1 - ring) * range(0.15f, 0.8f));
        set(MELT, range(0.05f, strike ? 0.55f : 0.85f));
        set(DRIVE, range(0, 0.45f - 0.25f * ring));
        if (!pitched || params[ACCENT].getValue() > 0)
            set(ACCENT, range(0.03f, pitched ? 0.4f : 0.75f));
    }

    json_t* dataToJson() override {
        return json_pack("{s:i}", "strikeRotation", rotation.load());
    }

    void dataFromJson(json_t* data) override {
        const auto value = json_integer_value(json_object_get(data, "strikeRotation"));
        rotation = value == 1 || value == 2 ? int(value) : 0;
    }

    void show(float position, float pitch, float resonance) {
        for (int i = 0; i < 25; ++i)
            lights[PATH + i].setBrightness(std::max(0.f, 1 - std::abs(24 * position - i)));
        for (int i = 0; i < 15; ++i) {
            lights[FREQ + i].setBrightness(clamp(1 + 14 * (1 + pitch / std::log2(1000.f)) - i, 0.f, 1.f));
            lights[Q + i].setBrightness(clamp(1 + 14 * resonance - i, 0.f, 1.f));
        }
    }

    int channelCount() {
        int channels = 1;
        for (auto& input : inputs) channels = std::max(channels, input.getChannels());
        return channels;
    }

    void process(const ProcessArgs& args) override {
        const int channels = channelCount();
        for (auto& output : outputs) output.setChannels(channels);

        // A mono percussion patch can share one output across several tails.
        // With audio or poly cables each lane always has its own ladder.
        const int size = channels == 1 && !inputs[A].isConnected() && !inputs[B].isConnected()
            ? 1 << rotation.load() : 1;
        if (pool != size) {
            pool = size;
            previousChannels = 0;
            current = -1;
            held = false;
        }
        const int count = std::max(pool, channels);
        for (int i = previousChannels; i < count; ++i) voices[i] = {};
        previousChannels = count;

        const float strike = inputs[STRIKE].getVoltage();
        if (pool > 1) {
            if (!held && strike >= 1) {
                held = true;
                current = (current + 1) % pool;
                voices[current].note = inputs[PITCH].getVoltage();
            }
            if (strike <= 0.1f) held = false;
        }

        const bool refresh = display.process();
        double mix[OUTPUTS] = {};
        for (int i = 0; i < count; ++i) {
            auto& voice = voices[i];
            const int c = pool > 1 ? 0 : i;
            auto read = [&](int id) { return inputs[id].getPolyVoltage(c); };
            const float target = clamp(params[MELT].getValue()
                + params[DEPTH].getValue() * read(MELT_CV) * 0.1f, 0.f, 1.f);
            float& position = voice.position;
            if (position < 0) position = target;
            position += clamp(target - position, -500 * args.sampleTime, 500 * args.sampleTime);
            const float note = pool > 1 && current >= 0 ? voice.note : read(PITCH);
            const float pitch = clamp(params[CUTOFF].getValue() + note
                + params[FM].getValue() * read(FM_CV), std::log2(0.001f), 0.f);
            const float resonance = clamp(params[RES].getValue() + read(RES_CV) * 0.1f, 0.f, 1.f);
            const float x = (params[GAIN].getValue() * read(A) + read(B))
                * clamp(inputs[VCA].getNormalPolyVoltage(10.f, c), 0.f, 10.f) * 0.02f;
            const float gate = pool == 1 || i == current ? read(STRIKE) : 0.f;
            const auto y = voice.filter.process(x, 20000 * std::exp2(pitch), resonance, position,
                args.sampleTime, params[DRIVE].getValue(), params[ACCENT].getValue(),
                gate, params[DAMP].getValue());
            if (refresh && i == std::max(0, current)) show(position, pitch, resonance);

            mix[LP] += y.low;
            mix[BP] += y.band;
            mix[HP] += y.high;
            if (pool > 1 && i + 1 < count) continue;
            for (int band = 0; band < OUTPUTS; ++band) {
                outputs[band].setVoltage(10 * std::tanh(0.5 * mix[band]), c);
                mix[band] = 0;
            }
        }
    }
};

struct HertzWidget : ModuleWidget {
    void appendContextMenu(Menu* menu) override {
        auto* m = getModule<Hertz>();
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem("Strike rotation (mono, no audio)",
            {"Off", "2 voices", "4 voices"}, [m] { return m->rotation.load(); },
            [m](int i) { m->rotation = i; }));
    }

    explicit HertzWidget(Hertz* m) {
        using P = Basis::HertzPanel;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>);
        for (float x : {7.5f, 142.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        addParam(createParamCentered<Basis::Dial<28>>(P::drive(), m, Hertz::DRIVE));
        addParam(createParamCentered<Basis::Dial<28>>(P::accent(), m, Hertz::ACCENT));
        addParam(createParamCentered<Basis::Dial<28>>(P::damp(), m, Hertz::DAMP));
        addInput(createInputCentered<ThemedPJ301MPort>(P::strike(), m, Hertz::STRIKE));
        addParam(createParamCentered<Basis::Dial<50>>(P::melt(), m, Hertz::MELT));
        for (int i = 0; i < 25; ++i)
            addChild(createLightCentered<Basis::SignalLight>(P::radial(i, 30), m, Hertz::PATH + i));
        for (int i = 0; i < 2; ++i) {
            auto c = P::main(i);
            addParam(createParamCentered<Basis::Dial<40>>(c, m, i ? Hertz::RES : Hertz::CUTOFF));
            for (int j = 0; j < 15; ++j) {
                auto point = halo_point_rogan_p2(c.x - 28, c.y - 28, j);
                addChild(createLightCentered<Basis::SignalLight>(point, m, (i ? Hertz::Q : Hertz::FREQ) + j));
            }
            addInput(createInputCentered<ThemedPJ301MPort>(P::port(i, false), m, Hertz::A + i));
        }
        const int trims[] = {Hertz::GAIN, Hertz::FM, Hertz::DEPTH};
        for (int i = 0; i < 3; ++i) {
            addParam(createParamCentered<Basis::Dial<32>>(P::small(i), m, trims[i]));
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::port(i + 2, false), m, Hertz::LP + i));
        }
        for (int i = 0; i < 5; ++i)
            addInput(createInputCentered<ThemedPJ301MPort>(P::port(i, true), m, Hertz::PITCH + i));
    }
};

}  // namespace

Model* modelHertz = createModel<Hertz, HertzWidget>("Hertz");
