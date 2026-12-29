// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/radian.hpp"
#include "rack_context.hpp"
#include "near.hpp"
#include <memory>

namespace {
void checkTiming(int rate) {
    std::unique_ptr<rack::Module> m(modelRadian->createModule());
    REQUIRE((m->params.size() == 12 && m->inputs.size() == 11 && m->outputs.size() == 5));
    for (auto& out : m->outputs) out.channels = 1;
    int frame = 0;
    auto step = [&](int samples) {
        while (samples-- > 0) m->process({float(rate), 1.f / rate, frame++});
    };
    auto phase = [&] { return m->outputs[4].getVoltage(); };
    step(rate / 4);
    REQUIRE_THAT(phase(), Near(2.5f));
    for (int i = 0; i < 4; ++i)
        REQUIRE_THAT(m->outputs[i].getVoltage(), Near(i == 1 ? 5 : i == 3 ? -5 : 0));

    auto& pitch = m->inputs[4];
    pitch.channels = 2;
    pitch.setVoltage(1, 1);
    m->inputs[1].channels = 1;
    m->inputs[1].setVoltage(10);
    step(1);
    REQUIRE_THAT(phase(), Near(0));
    step(rate / 4);
    REQUIRE_THAT(phase(), Near(2.5f));
    REQUIRE_THAT(m->outputs[4].getVoltage(1), Near(5));

    auto& clock = m->inputs[0];
    clock.channels = 1;
    m->params[1].setValue(5); // /2
    auto tick = [&] {
        clock.setVoltage(10);
        step(1);
        clock.setVoltage(0);
    };
    tick();
    REQUIRE_THAT(phase(), Near(0));
    step(rate / 2 - 1);
    tick();
    REQUIRE_THAT(phase(), Near(5));
    step(rate / 4);
    REQUIRE_THAT(phase(), Near(7.5f));
    step(rate / 4 - 1);
    tick();
    REQUIRE_THAT(phase(), Near(0));
    m->params[1].setValue(7); // x2, keep the measured period
    step(rate / 20);
    REQUIRE_THAT(phase(), Near(2));

    auto& address = m->inputs[3];
    address.channels = 2;
    address.setVoltage(7.5f);
    address.setVoltage(-5, 1);
    tick();
    REQUIRE_THAT(phase(), Near(7.5f));
    REQUIRE_THAT(m->outputs[4].getVoltage(1), Near(5));
    auto& freeze = m->inputs[2];
    freeze.channels = 1;
    freeze.setVoltage(10);
    address.setVoltage(1);
    address.setVoltage(10, 1);
    step(300);
    REQUIRE_THAT(phase(), Near(7.5f));
    REQUIRE_THAT(m->outputs[4].getVoltage(1), Near(5));
    freeze.setVoltage(0);
    m->params[6].setValue(1);
    step(1);
    REQUIRE_THAT(phase(), Near(1));
    REQUIRE_THAT(m->outputs[4].getVoltage(1), Near(0));
    REQUIRE_THAT(m->outputs[0].getVoltage(1), Near(0));
    REQUIRE_THAT(m->outputs[2].getVoltage(1), Near(10));
    m->inputs[5].channels = 1;
    m->inputs[5].setVoltage(-2.5f);
    step(1);
    for (int i = 1; i < 4; ++i)
        REQUIRE_THAT(m->outputs[i].getVoltage(), Near(m->outputs[0].getVoltage()));
    address.channels = pitch.channels = 1;
    step(1);
    REQUIRE(m->outputs[0].getChannels() == 1);
}

TEST_CASE_METHOD(TestRackContext, "Radian relationships", "[radian]") {
    using R = Basis::DSP::Radian;
    R r;
    r.phase = 0.125;
    const float expected[][4] = {
        {1, 1, 1, 1}, {1, 2, 3, 4}, {1, 0.5f, 1.f/3, 0.25f},
        {1, 2, 4, 8}, {2, 3, 5, 7}, {1, -1, 2, -2}
    };
    for (int mode = 0; mode < R::Modes; ++mode)
        for (int i = 0; i < 4; ++i)
            REQUIRE_THAT(r.position(mode, i, 0.25f), Near(R::wrap(0.125 * expected[mode][i] + i * 0.25)));

    // A divided output continues through master wraps, including in reverse.
    r = {};
    auto scan = [&](float volts, float orbit, float freeze = 0, float reset = 0) {
        return r.process(1./48000, 0, 1, false, 0, true, volts, reset, freeze, orbit);
    };
    scan(0, 1);
    for (int i = 1; i <= 48; ++i) {
        scan((i % 4) * 2.5f, 1);
        REQUIRE_THAT(r.position(R::Subharmonic, 1, 0), Near(R::wrap(i / 8. + i / 16.)));
        REQUIRE_THAT(r.position(R::Subharmonic, 2, 0), Near(R::wrap(i / 12. + i / 8.)));
    }
    scan(7.5f, 1);
    REQUIRE_THAT(r.phase, Near(11.75f));
    REQUIRE_THAT(r.orbit, Near(0.9375f));
    scan(5, 1, 10);
    REQUIRE_THAT(r.orbit, Near(0.9375f));
    scan(5, 1, 0, 10);
    REQUIRE_THAT(r.phase, Near(0.5f));
    REQUIRE_THAT(r.orbit, Near(0));
    scan(7.5f, -1);
    REQUIRE_THAT(r.orbit, Near(0.9375f));

    // Verify clock multipliers and divisions over the 12-turn boundary.
    for (int ratio : {-4, 1, 3, 8, 16}) {
        r = {};
        for (int i = 0; i <= 64 * 100; ++i) {
            r.process(0.001, 0, ratio, true, i % 100 ? 0 : 10, false, 0, 0, 0, 0.5f);
            if (i % 100) continue;
            const double turns = (i / 100) * (ratio < 0 ? -1. / ratio : ratio);
            REQUIRE_THAT(r.phase, Near(std::fmod(turns, 12.)));
            REQUIRE_THAT(R::wrap(r.orbit - turns / 16. + 0.5), Near(0.5f));
        }
    }
}

TEST_CASE_METHOD(TestRackContext, "Radian patterns", "[radian]") {
    using R = Basis::DSP::Radian;
    R::Shape wave{0, 0.5f, 0, 1, 0};
    REQUIRE(wave.sample(0.2) > wave.sample(0.3)); // Warp locally reverses a rising ramp.
    REQUIRE_THAT(wave.sample(0), Near(wave.sample(1)));
    wave.warp = -1;
    REQUIRE_THAT(wave.sample(0.125), Near(R::wave(0.905f, 0, 0.5f, 0)));
    for (int seed = 1; seed <= 16; ++seed) {
        wave = {1, 0.5f, 0, 0, seed};
        for (int k = 0; k < 8; ++k) {
            REQUIRE_THAT(wave.sample(k / 8.), Near(wave.sample((k + 0.99) / 8.)));
            REQUIRE_THAT(wave.sample(k / 8.), Near(R::knot(seed, k)));
        }
        wave.morph = 0;
        REQUIRE_THAT(wave.sample(0.9375), Near((R::knot(seed, 7) + R::knot(seed, 0)) / 2));
        wave.morph = -1;
        REQUIRE_THAT(wave.sample(0.03125), Near(0.84375f * R::knot(seed, 0) + 0.15625f * R::knot(seed, 1)));
        REQUIRE(R::knot(seed, 0) != R::knot(seed + 1, 0));
    }
}

TEST_CASE_METHOD(TestRackContext, "Radian scrub", "[radian]") {
    std::unique_ptr<rack::Module> m(modelRadian->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    m->params[9].setValue(Basis::DSP::Radian::Subharmonic);
    m->params[10].setValue(1);
    m->params[11].setValue(5);
    m->inputs[3].channels = m->inputs[9].channels = 1;
    m->inputs[9].setVoltage(-3);
    m->inputs[10].channels = 16;
    m->inputs[10].setVoltage(5, 15);
    float samples[257][4];
    for (int step = 0; step <= 512; ++step) {
        const int i = step <= 256 ? step : 512 - step;
        m->inputs[3].setVoltage(10.f * (i % 64) / 64);
        m->process({48000, 1.f / 48000, step});
        REQUIRE_THAT(m->outputs[4].getVoltage(15), Near(m->inputs[3].getVoltage()));
        for (int j = 0; j < 4; ++j) {
            const float x = m->outputs[j].getVoltage(15);
            if (step <= 256) samples[i][j] = x;
            else REQUIRE_THAT(x, Near(samples[i][j]));
        }
        if (step == 16) {
            REQUIRE(m->outputs[0].getChannels() == 16);
            REQUIRE(std::abs(m->outputs[1].getVoltage() - samples[i][1]) > 0.01f);
        }
    }
    m->inputs[3].setVoltage(1.25f);
    m->process({48000, 1.f / 48000, 513});
    Basis::DSP::Radian::Shape expected{-1, 0.5f, 0, -0.6f, 6};
    REQUIRE_THAT(m->outputs[0].getVoltage(), Near(10 * expected.sample(0.125) - 5));
}

TEST_CASE_METHOD(TestRackContext, "Radian randomize", "[radian]") {
    std::unique_ptr<rack::Module> m(modelRadian->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    m->params[0].setValue(-2);
    m->params[1].setValue(4);
    m->params[6].setValue(1);
    int families = 0, modes = 0;
    for (int i = 0; i < 128; ++i) {
        m->onRandomize({});
        REQUIRE((m->params[0].getValue() == -2 && m->params[1].getValue() == 4));
        REQUIRE(m->params[6].getValue() == 1);
        families |= 1 << int(m->params[10].getValue());
        modes |= 1 << int(m->params[9].getValue());
        for (int j = 0; j < 256; ++j) {
            m->process({48000, 1.f / 48000, i * 256 + j});
            for (auto& out : m->outputs) REQUIRE((out.getVoltage() >= 0 && out.getVoltage() <= 10));
        }
        REQUIRE_THAT(m->outputs[4].getVoltage(), Near((i + 1) * 256 * 2.5f / 48000));
    }
    REQUIRE((families == 7 && modes == 63));
    m->onReset({});
    for (auto* q : m->paramQuantities) REQUIRE_THAT(q->getValue(), Near(q->getDefaultValue()));
    for (int i = 0; i < 12000; ++i) m->process({48000, 1.f / 48000, i});
    REQUIRE_THAT(m->outputs[4].getVoltage(), Near(2.5f));
    REQUIRE_THAT(m->outputs[1].getVoltage(), Near(5));
    REQUIRE_THAT(m->outputs[3].getVoltage(), Near(-5));
}

TEST_CASE_METHOD(TestRackContext, "Radian presets", "[radian]") {
    for (const auto* name : {"01 Slow Exchange", "02 Folded Pendulum", "03 Cross Rhythms",
                             "04 Tape Garden", "05 Stepped Harmonics", "06 Four Way Fade", "07 Gate Relay",
                             "08 Breathing Pair", "09 Glass Staircase"}) {
        std::unique_ptr<rack::Module> m(modelRadian->createModule());
        const auto path = std::string("presets/Radian/") + name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && json_is_string(json_object_get(root, "model"))));
        REQUIRE(modelRadian->slug == json_string_value(json_object_get(root, "model")));
        auto* params = json_object_get(root, "params");
        REQUIRE(json_array_size(params) == m->params.size());
        for (size_t i = 0; i < m->params.size(); ++i) {
            auto* entry = json_array_get(params, i);
            REQUIRE(size_t(json_integer_value(json_object_get(entry, "id"))) == i);
            auto* value = json_object_get(entry, "value");
            REQUIRE(json_is_number(value));
            const float v = json_number_value(value);
            auto* q = m->paramQuantities[i];
            REQUIRE((v >= q->minValue && v <= q->maxValue));
        }
        // Drift the outputs before loading. A factory preset must realign them.
        m->params[8].setValue(1);
        for (int j = 0; j < 12000; ++j) m->process({48000, 1.f / 48000, j});
        m->paramsFromJson(params);
        m->dataFromJson(json_object_get(root, "data"));
        json_decref(root);
        for (auto& out : m->outputs) out.channels = 1;
        m->process({48000, 1.f / 48000, 0});
        REQUIRE_THAT(m->outputs[4].getVoltage(), Near(10 * std::exp2(m->params[0].getValue()) / 48000));
        if (std::string(name) == "03 Cross Rhythms") {
            // Count audible attacks across a full eight-second cycle. Keep
            // neighboring triggers distinct even when mixed down to mono.
            int hits[4] = {}, last = -48000;
            bool high[4] = {};
            for (int frame = 1; frame <= 8 * 48000; ++frame) {
                m->process({48000, 1.f / 48000, frame});
                for (int j = 0; j < 4; ++j) {
                    const bool gate = m->outputs[j].getVoltage() >= 1;
                    if (gate && !high[j]) {
                        REQUIRE(frame - last >= 2400); // 50 ms at the preset rate
                        ++hits[j];
                        last = frame;
                    }
                    high[j] = gate;
                }
            }
            REQUIRE((hits[0] == 2 && hits[1] == 3 && hits[2] == 5 && hits[3] == 7));
        }
        m->inputs[3].channels = 1;
        const float low = m->params[6].getValue() ? 0 : -5;
        float lo[4] = {10, 10, 10, 10}, hi[4] = {-5, -5, -5, -5};
        for (int i = 0; i < 2048; ++i) {
            m->inputs[3].setVoltage((i % 512) * 10.f / 512);
            m->process({48000, 1.f / 48000, i});
            if (std::string(name) == "08 Breathing Pair") {
                REQUIRE_THAT(m->outputs[0].getVoltage() + m->outputs[1].getVoltage(), Near(10));
                REQUIRE_THAT(m->outputs[0].getVoltage(), Near(m->outputs[2].getVoltage()));
            }
            if (m->params[10].getValue() == 2) {
                float sum = 0;
                for (int j = 0; j < 4; ++j) {
                    const float v = m->outputs[j].getVoltage();
                    sum += v;
                    if (m->params[3].getValue() == 1)
                        REQUIRE_THAT(v, Near(j == (i % 512) / 128 ? 10 : 0));
                }
                REQUIRE_THAT(sum, Near(10));
                REQUIRE_THAT(m->outputs[4].getVoltage(), Near(m->inputs[3].getVoltage()));
            }
            for (int j = 0; j < 4; ++j) {
                const float v = m->outputs[j].getVoltage();
                REQUIRE((v >= low && v <= low + 10));
                lo[j] = std::min(lo[j], v);
                hi[j] = std::max(hi[j], v);
            }
        }
        for (int j = 0; j < 4; ++j) REQUIRE(hi[j] - lo[j] > 1);
    }
}

} // namespace

TEST_CASE_METHOD(TestRackContext, "Radian timing and waveform bounds", "[radian]") {
    REQUIRE(modelRadian->slug == "Radian");
    for (int rate : {44100, 48000, 96000, 192000}) checkTiming(rate);
    for (float shape : {-1.f, -0.5f, 0.f, 0.5f, 1.f})
        for (float skew : {0.01f, 0.5f, 0.99f})
            for (float curve : {-1.f, 0.f, 1.f}) {
                REQUIRE_THAT(Basis::DSP::Radian::wave(skew, shape, skew, curve), Near(1));
                for (int i = 0; i <= 1000; ++i) {
                    float v = Basis::DSP::Radian::wave(i / 1000.f, shape, skew, curve);
                    REQUIRE((v >= 0 && v <= 1));
                }
            }
}
