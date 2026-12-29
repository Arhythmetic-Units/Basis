// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/ampere.hpp"
#include "near.hpp"
#include <memory>

TEST_CASE("Ampere coupled contours and response curves", "[ampere]") {
    using A = Basis::DSP::Ampere;
    for (int rate : {44100, 48000, 96000, 192000}) {
        for (float shape : {-1.f, 0.f, 1.f}) {
            A engine;
            A::Input in[2];
            in[0].shape = shape;
            in[0].trigger = 10;
            auto& ch = engine.channel[0];
            int end = 0, width = 0;
            for (int n = 1; n <= rate; ++n) {
                engine.process(1. / rate, in, A::Independent, 0.5f);
                REQUIRE((ch.volts >= 0 && ch.volts <= 10));
                if (n == rate / 20) {
                    if (shape > 0) REQUIRE(ch.volts < 5);
                    if (shape < 0) REQUIRE(ch.volts > 5);
                }
                if (ch.pulse > 0) {
                    if (!end) end = n;
                    ++width;
                }
            }
            REQUIRE(std::abs(end - rate / 2) <= 2);
            REQUIRE(std::abs(width - rate * 0.001) <= 1.01);
            REQUIRE(ch.volts == 0);
        }
    }

    A engine;
    A::Input in[2];
    auto& a = engine.channel[0];
    auto& b = engine.channel[1];
    auto run = [&](int n, A::Mode mode, float link = 0.5f) {
        while (n--) engine.process(0.001, in, mode, link);
    };
    in[0].signal = -5;
    run(100, A::Independent);
    REQUIRE_THAT(a.volts, Near(-2.5));
    in[0].freeze = 10;
    in[0].trigger = 10;
    run(100, A::Independent);
    REQUIRE_THAT(a.volts, Near(-2.5));
    in[0].freeze = 0;
    run(100, A::Independent);
    REQUIRE_THAT(a.volts, Near(-5));
    REQUIRE(a.pulse == 0);

    engine = {};
    in[0].signal = 0;
    run(201, A::Independent);
    double before = a.volts;
    in[0].trigger = 0;
    run(1, A::Independent);
    in[0].trigger = 10;
    run(1, A::Independent);
    REQUIRE((a.volts > before && a.volts < before + 0.11));

    engine = {};
    run(250, A::Independent);
    before = a.volts;
    in[0].fire = true;
    run(1, A::Independent);
    REQUIRE(a.volts > before);
    in[0].fire = false;

    engine = {};
    run(250, A::Relay, 1);
    REQUIRE((a.volts > 0 && b.volts == 0));
    run(500, A::Relay, 1);
    REQUIRE((a.volts == 0 && b.volts > 0));
    run(500, A::Relay, 1);
    REQUIRE((a.volts == 0 && b.volts == 0));
    in[0].cycle = true;
    run(1100, A::Relay, 1);
    REQUIRE((a.volts > 0 && b.volts == 0));
    in[0].cycle = false;

    engine = {};
    run(1, A::Relay, 0);
    REQUIRE((a.started && b.started && a.handed));
    for (int i = 1; i <= 4; ++i) {
        engine = {};
        const int expected[] = {0, 50, 100, 300, 500};
        int n = 0;
        do {
            run(1, A::Relay, i * 0.25f);
            ++n;
        } while (!b.started && n < 600);
        REQUIRE(std::abs(n - expected[i]) <= 3);
    }

    engine = {};
    in[0].rise = in[0].fall = in[1].rise = in[1].fall = 0.125f;
    run(126, A::Lock, 0.25f);
    REQUIRE_THAT(a.volts, Near(10));
    REQUIRE_THAT(b.volts, Near(5));
    run(200, A::Lock, 0.25f);
    REQUIRE((a.stage == A::Channel::Track && b.stage == A::Channel::Track));
    engine = {};
    in[0].cycle = true;
    run(10126, A::Lock, 0.25f);
    REQUIRE_THAT(a.volts, Near(10));
    REQUIRE_THAT(b.volts, Near(5));

    // Positive depth speeds up, negative slows down, with stage selection.
    in[1].cycle = true;
    for (auto target : {A::Both, A::Rising, A::Falling}) {
        for (int sign : {-1, 1}) {
            engine = {};
            in[0].depth = sign;
            in[0].target = target;
            in[1].depth = 0;
            run(40, A::Coupled, 1);
            if (target == A::Falling) REQUIRE_THAT(a.volts, Near(b.volts));
            else REQUIRE(sign * (a.volts - b.volts) > 0);
        }
    }

    // Equal and opposite steps isolate the differential spring mode.
    for (int rate : {44100, 96000, 192000}) {
        for (auto response : {A::Inertia, A::Elastic, A::Curve}) {
            for (float link : {0.f, 0.5f, 1.f}) {
                engine = {};
                for (auto& p : in) {
                    p = {};
                    p.response = response;
                    p.mass = 0.55f;
                    p.rise = p.fall = 0.001f;
                }
                in[0].signal = 1;
                in[1].signal = -1;
                double peak = 0;
                for (int n = 0; n < 2*rate; ++n) {
                    engine.process(1./rate, in, A::Gravity, link);
                    peak = std::max(peak, a.volts);
                    REQUIRE(std::abs(a.volts + b.volts) < 1.e-6);
                }
                REQUIRE_THAT(a.volts, Near(link == 0 ? 5 : link == 1 ? 1.f/7 : 1, 0.003));
                if (link == 0.5f && response == A::Elastic) REQUIRE((peak > 1.55 && peak < 1.65));
                if (link == 0.5f && response == A::Inertia) REQUIRE((peak > 1.04 && peak < 1.07));
            }
        }
    }
    engine = {};
    in[0].signal = 0.01f;
    in[1].signal = 0;
    run(4, A::Independent);
    REQUIRE(engine.sign == 0);
    in[0].signal = 1;
    run(4, A::Independent);
    REQUIRE((engine.sign == 1 && engine.cross == 0));
    in[0].signal = -0.01f;
    run(4, A::Independent);
    REQUIRE((engine.sign == 1 && engine.cross == 0));
    in[0].signal = -1;
    run(1, A::Independent);
    REQUIRE((engine.sign == -1 && engine.cross > 0));

    engine = {};
    in[0] = {};
    in[0].trigger = 10;
    in[0].response = A::Smooth;
    run(25, A::Independent);
    REQUIRE_THAT(a.volts, Near(1.5625));
    in[0].response = A::Terrace;
    in[0].shape = 1;
    run(20, A::Independent);
    REQUIRE_THAT(a.volts, Near(5 * std::round(a.volts / 5)));

}

TEST_CASE("Ampere module routing and state", "[ampere]") {
    REQUIRE(modelAmpere->slug == "Ampere");
    std::unique_ptr<rack::Module> module(modelAmpere->createModule());
    auto& m = *module;
    for (auto& out : m.outputs) out.channels = 1;
    // Test triggered contours and slew with both Cycle switches off.
    m.params[12].setValue(0);
    m.params[13].setValue(0);
    m.inputs[2].channels = 1;
    m.inputs[2].setVoltage(10);
    m.inputs[4].channels = 16;
    m.inputs[4].setVoltage(1, 15);
    int frame = 0;
    auto step = [&](int n) {
        while (n--) m.process({48000, 1.f / 48000, frame++});
    };
    step(3000);
    REQUIRE(m.outputs[0].getChannels() == 16);
    REQUIRE_THAT(m.outputs[0].getVoltage(), Near(5));
    REQUIRE_THAT(m.outputs[0].getVoltage(15), Near(2.5));
    m.inputs[4].channels = 1;
    m.inputs[2].setVoltage(0);
    step(1);
    m.inputs[4].channels = 16;
    step(1);
    REQUIRE_THAT(m.outputs[0].getVoltage(15), Near(0));
    // The headless test has no Rack engine to reset parameter quantities.
    for (auto* param : m.paramQuantities) param->resetEnabled = false;
    m.onReset({});
    step(1);
    REQUIRE_THAT(m.outputs[0].getVoltage(), Near(0));
    m.inputs[0].channels = m.inputs[1].channels = m.inputs[8].channels = 1;
    m.inputs[0].setVoltage(6);
    m.inputs[1].setVoltage(-2);
    m.inputs[8].setVoltage(-5);
    step(1500);
    REQUIRE_THAT(m.outputs[0].getVoltage(), Near(6));
    REQUIRE_THAT(m.outputs[4].getVoltage(), Near(2));
    REQUIRE_THAT(m.outputs[5].getVoltage(), Near(8));
    REQUIRE_THAT(m.outputs[6].getVoltage(), Near(-2));
    REQUIRE_THAT(m.outputs[7].getVoltage(), Near(6));
    REQUIRE_THAT(m.outputs[8].getVoltage(), Near(-1.2));
    m.inputs[0].setVoltage(-6);
    step(4820);
    REQUIRE_THAT(m.outputs[9].getVoltage(), Near(10));
    step(60);
    REQUIRE_THAT(m.outputs[9].getVoltage(), Near(0));

    for (const char* name : {"Gravity - Tidal drift", "Gravity - Elastic collisions",
            "Lock - Quarter turn", "Couple - Push and pull", "Relay - Pass the peak",
            "Free - Staircase and spring"}) {
        std::unique_ptr<rack::Module> preset(modelAmpere->createModule());
        const auto path = std::string("presets/Ampere/") + name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && json_is_string(json_object_get(root, "model"))));
        REQUIRE(std::string(json_string_value(json_object_get(root, "model"))) == "Ampere");
        auto* params = json_object_get(root, "params");
        REQUIRE(json_array_size(params) == preset->params.size());
        for (size_t i = 0; i < preset->params.size(); ++i) {
            auto* entry = json_array_get(params, i);
            REQUIRE(size_t(json_integer_value(json_object_get(entry, "id"))) == i);
            auto* value = json_object_get(entry, "value");
            REQUIRE(json_is_number(value));
            const float v = json_number_value(value);
            auto* quantity = preset->paramQuantities[i];
            REQUIRE((v >= quantity->getMinValue() && v <= quantity->getMaxValue()));
            preset->params[i].setValue(v);
        }
        json_decref(root);
        for (auto& out : preset->outputs) out.channels = 1;
        bool crossing = false;
        for (int n = 0; n < 96000; ++n) {
            preset->process({48000, 1.f / 48000, n});
            for (int i = 0; i < 2; ++i) REQUIRE(std::abs(preset->outputs[i].getVoltage()) <= 10);
            crossing |= preset->outputs[9].getVoltage() > 0;
        }
        REQUIRE(crossing);
    }
}
