// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/farad.hpp"
#include "../src/rack_extensions/frame_sweep.hpp"
#include "near.hpp"
#include <cmath>
#include <memory>

TEST_CASE("Farad display history and envelope stages", "[farad]") {
    // A 60 Hz display should scroll evenly even when the audio thread
    // publishes history in 8-sample bursts (16 or 24 samples per frame).
    Basis::FrameSweep sweep;
    double previous = sweep.advance(1200, 0);
    for (int frame = 1; frame <= 240; ++frame) {
        const int head = 1200 + (frame * 20 / 8) * 8;
        const double cursor = sweep.advance(head, frame / 60.);
        REQUIRE(std::abs(cursor - previous - 20) < 0.3);
        REQUIRE(cursor <= head);
        previous = cursor;
    }
    // A pause drains the reserve without scrolling backwards.
    REQUIRE(sweep.advance(6000, 4.05) == 6000);
    REQUIRE(sweep.advance(6000, 5) == 6000);
    REQUIRE(sweep.advance(0, 5.01) == 0);

    // Marker coordinates must come from the same sample across ring wraps.
    Basis::MotionHistory<2> markers;
    Basis::FrameSweep clock;
    for (int i = 1; i <= 600; ++i) {
        markers.push(1. / Basis::FrameSweep::Rate, {{float(i), float(-i)}});
        if (i % 20 == 0 && i > 24) {
            const auto sample = markers.read(clock, i / 1200.);
            REQUIRE(std::abs(sample[0] - (i - 24)) <= 1);
            REQUIRE(sample[1] == -sample[0]);
        }
    }

    using F = Basis::DSP::Farad;
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
        const double dt = 1. / rate;
        F voice;
        F::Controls c{F::ADSR, 0.01, 0.02, 0.4, 0.04, 1, 1};
        auto run = [&](float gate, int ms) {
            for (int n = 0; n < std::lround(rate * ms / 1000); ++n)
                voice.process(dt, c, gate, 0);
        };
        run(10, 10);
        REQUIRE_THAT(voice.value, Near(1, 1e-5));
        run(0.5f, 10);
        REQUIRE_THAT(voice.value, Near(0.7, 1e-5));
        run(10, 20);
        REQUIRE(voice.stage == F::Sustain);
        REQUIRE_THAT(voice.value, Near(0.4, 1e-5));
        run(0, 20);
        REQUIRE_THAT(voice.value, Near(0.2, 1e-5));
        voice.process(dt, c, 0, 10);
        REQUIRE((voice.value > 0.2 && voice.value < 0.203));
        run(0, 10);
        REQUIRE(voice.stage == F::Release);
        run(0, 40);
        REQUIRE((voice.stage == F::Idle && voice.pulse > 0));
        run(0, 2);
        REQUIRE(voice.pulse == 0);
        run(10, 5);
        run(0, 20);
        REQUIRE_THAT(voice.value, Near(0.25, 0.002));

        voice = {};
        run(10, 20);
        c.mode = F::AD;
        voice.process(dt, c, 10, 0);
        REQUIRE_THAT(voice.value, Near(0.7, 0.002));
        run(10, 22);
        REQUIRE(voice.stage == F::Idle);
        voice = {};
        run(10, 50);
        REQUIRE((voice.stage == F::Idle && voice.value == 0));
        // The gate sustains oscillation above the floor, then immediately
        // releases from the current point, including during a rising leg.
        voice = {};
        c.mode = F::GatedLoop;
        run(0, 10);
        REQUIRE(voice.stage == F::Idle);
        run(10, 30);
        REQUIRE_THAT(voice.value, Near(0.4, 1e-5));
        run(10, 5);
        REQUIRE_THAT(voice.value, Near(0.7, 0.002));
        run(0, 20);
        REQUIRE_THAT(voice.value, Near(0.35, 0.002));
        run(0, 21);
        REQUIRE((voice.stage == F::Idle && voice.lag > 0));

        // Rapid notes charge the reservoir, slowing the next attack and
        // extending decay. Silence returns it to its isolated-note response.
        c.mode = F::AD;
        voice = {};
        auto note = [&](int ms) {
            for (int i = 0; i < std::lround(rate * ms / 1000); ++i)
                voice.process(dt, c, 0, i == 0 ? 10 : 0, 1);
        };
        note(40);
        const double first = voice.charge;
        REQUIRE((first > 0.4 && voice.stage == F::Idle));
        note(10);
        REQUIRE((voice.charge > first && voice.value < 0.55 && voice.lag > 0));
        REQUIRE(voice.decayScale > 1.8);
        for (int i = 0; i < rate * 5; ++i) voice.process(dt, c, 0, 0, 1);
        REQUIRE((voice.charge < 0.001 && voice.lag < 1e-6));
        note(10);
        REQUIRE(voice.value > 0.99);

        F soft, loud, reversed;
        c.mode = F::ADSR;
        for (int i = 0; i < rate / 10; ++i) {
            soft.process(dt, c, 10, 0, 0, 1, i == 0 ? 0 : 1);
            loud.process(dt, c, 10, 0, 0, 1, 1);
            reversed.process(dt, c, 10, 0, 0, -1, 1);
            REQUIRE_THAT(soft.value, Near(reversed.value, 1e-6));
        }
        REQUIRE((soft.peak < loud.peak && soft.attackScale > loud.attackScale));
        REQUIRE((soft.decayScale < loud.decayScale && soft.value < loud.value));
        REQUIRE_THAT(loud.value, Near(0.4, 1e-5));

        // Off-grid periods must not accumulate rounding error across cycles.
        c = {F::Loop, 0.00317, 0.00712, 0.8, 1, 16, 0.0625};
        voice = {};
        int cycles = 0;
        for (int i = 1; i <= rate; ++i) {
            const bool high = voice.pulse > 0;
            voice.process(dt, c, 0, 0);
            REQUIRE((voice.value >= 0 && voice.value <= 1));
            if (!high && voice.pulse > 0) {
                ++cycles;
                REQUIRE(std::abs(i * dt - cycles * (c.attack + c.decay)) <= dt);
            }
        }
        REQUIRE(cycles == 97);

        // Even at maximum speed each EOC must return low before the next.
        voice = {};
        c.attack = c.decay = 0.00025;
        cycles = 0;
        for (int i = 0; i < rate / 100; ++i) {
            const bool high = voice.pulse > 0;
            voice.process(dt, c, 0, 0);
            if (!high && voice.pulse > 0) ++cycles;
        }
        REQUIRE((cycles >= 19 && cycles <= 20));
    }

}

TEST_CASE("Farad module routing and state", "[farad]") {
    using F = Basis::DSP::Farad;
    REQUIRE(modelFarad->slug == "Farad");
    std::unique_ptr<rack::Module> m(modelFarad->createModule());
    REQUIRE((m->params.size() == 11 && m->inputs.size() == 9 && m->outputs.size() == 5));
    for (auto& output : m->outputs) output.channels = 1;
    m->params[7].setValue(F::ADSR);
    auto& gate = m->inputs[5];
    auto& attack = m->inputs[0];
    gate.channels = 1;
    gate.setVoltage(10);
    attack.channels = 16;
    attack.setVoltage(1, 15);
    m->inputs[4].channels = 1;
    m->inputs[4].setVoltage(-1);
    auto run = [&](int samples) {
        for (int i = 0; i < samples; ++i) m->process({48000, 1.f / 48000, i});
    };
    run(192);
    for (auto& output : m->outputs) REQUIRE(output.channels == 16);
    REQUIRE_THAT(m->outputs[0].getVoltage(), Near(5, 1e-4));
    REQUIRE_THAT(m->outputs[1].getVoltage(15), Near(-2.5, 1e-4));
    attack.channels = 1;
    gate.setVoltage(0);
    run(1);
    attack.channels = 16;
    run(1);
    REQUIRE_THAT(m->outputs[0].getVoltage(15), Near(0, 1e-5));
    for (auto* param : m->paramQuantities) param->resetEnabled = false;
    m->onReset({});
    run(1);
    REQUIRE_THAT(m->outputs[0].getVoltage(), Near(0, 1e-5));
    m->params[8].setValue(1);
    run(192);
    REQUIRE_THAT(m->outputs[0].getVoltage(), Near(5, 1e-4));

    // Polyphonic velocity, mono gate, and independent charge CV.
    m->params[8].setValue(0);
    m->onReset({});
    m->params[10].setValue(1);
    attack.channels = 1;
    m->inputs[7].channels = m->inputs[8].channels = 2;
    m->inputs[7].setVoltage(10, 1);
    m->inputs[8].setVoltage(10, 1);
    gate.setVoltage(10);
    run(130);
    auto& out = m->outputs;
    REQUIRE((out[0].getVoltage(1) > 9 && out[0].getVoltage(0) < 1));
    REQUIRE(out[4].getVoltage(1) > 0);
    gate.setVoltage(0);
    m->params[3].setValue(0);
    run(100);
    REQUIRE(out[4].getVoltage(1) < 0);
    for (int i = 0; i < 2; ++i)
        REQUIRE_THAT(out[4].getVoltage(i), Near(out[0].getVoltage(i) - out[3].getVoltage(i), 1e-5));
    m->params[10].setValue(0);
    gate.setVoltage(10);
    run(192);
    REQUIRE(out[0].getVoltage(1) < out[0].getVoltage(0));
    m->onReset({});
    gate.setVoltage(0);
    run(1);
    REQUIRE_THAT(out[3].getVoltage(1), Near(0, 1e-6));

    // Load the shipped Rack parameter IDs into a fresh voice for each patch.
    auto preset = [&](std::string name) {
        m.reset(modelFarad->createModule());
        const auto path = "presets/Farad/" + name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && json_is_string(json_object_get(root, "plugin")) && json_is_string(json_object_get(root, "model"))));
        REQUIRE(std::string(json_string_value(json_object_get(root, "plugin"))) == "ArhythmeticUnits-Basis");
        REQUIRE(std::string(json_string_value(json_object_get(root, "model"))) == "Farad");
        auto* params = json_object_get(root, "params");
        REQUIRE(json_array_size(params) == m->params.size());
        for (size_t i = 0; i < m->params.size(); ++i) {
            auto* entry = json_array_get(params, i);
            auto* id = json_object_get(entry, "id");
            auto* value = json_object_get(entry, "value");
            REQUIRE((json_is_integer(id) && size_t(json_integer_value(id)) == i && json_is_number(value)));
            const float v = json_number_value(value);
            REQUIRE((v >= m->paramQuantities[i]->minValue && v <= m->paramQuantities[i]->maxValue));
            m->params[i].setValue(v);
        }
        json_decref(root);
        for (auto& output : m->outputs) output.channels = 1;
    };
    auto env = [&]() { return m->outputs[0].getVoltage(); };
    auto cycle = [&]() {
        for (int n = 1; n <= 48000; ++n) {
            run(1);
            if (m->outputs[2].getVoltage() > 0) {
                run(60);
                return n + 60;
            }
        }
        return 0;
    };
    for (bool gated : {false, true}) {
        preset(gated ? "06 Winding Down" : "01 Slow Motion");
        if (gated) m->params[8].setValue(1);
        const int first = cycle();
        const int second = cycle();
        REQUIRE((first > 0 && second > first * 1.4));
    }
    preset("02 Afterglow");
    m->params[8].setValue(1);
    run(1);
    m->params[8].setValue(0);
    run(4800);
    REQUIRE_THAT(env(), Near(0, 1e-5));
    m->params[8].setValue(1);
    run(4800);
    REQUIRE(env() > 0.5f);

    for (bool inverted : {false, true}) {
        preset(inverted ? "04 Ghost Notes" : "03 Hammer");
        m->inputs[7].channels = 2;
        m->inputs[7].setVoltage(10, 1);
        m->params[8].setValue(1);
        run(24000);
        REQUIRE_THAT(m->outputs[0].getVoltage(inverted ? 0 : 1), Near(6, 1e-4));
        REQUIRE_THAT(m->outputs[0].getVoltage(inverted ? 1 : 0), Near(0.3, 1e-4));
    }
    preset("05 Tremolo Tail");
    run(4800);
    REQUIRE_THAT(env(), Near(0, 1e-5));
    m->params[8].setValue(1);
    run(9216);
    REQUIRE_THAT(env(), Near(3.2, 1e-4));
    run(3072);
    REQUIRE_THAT(env(), Near(10, 1e-4));
    m->params[8].setValue(0);
    run(12288);
    REQUIRE_THAT(env(), Near(5, 1e-4));
    run(12289);
    REQUIRE_THAT(env(), Near(0, 1e-5));
}
