// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/henry.hpp"
#include <catch_amalgamated.hpp>
#include <memory>

namespace {

void checkPitch(float rate) {
    std::unique_ptr<rack::Module> m(modelHenry->createModule());
    REQUIRE((m->params.size() == 12 && m->inputs.size() == 12 && m->outputs.size() == 5));
    for (auto& out : m->outputs) out.channels = 1;
    m->params[3].setValue(0);
    m->params[6].setValue(0);
    m->params[2].setValue(7);
    m->inputs[0].channels = 2;
    m->inputs[0].setVoltage(1, 1);
    m->inputs[4].channels = 2;
    m->inputs[4].setVoltage(1, 1); // 2:3 becomes 1:2
    m->inputs[1].channels = 1;
    m->inputs[1].setVoltage(5); // mono FM doubles both channels
    int crossings[2][2] = {};
    float previous[2][2] = {};
    for (int i = 0; i < rate + 2048; ++i) {
        m->process({rate, 1.f / rate, i});
        for (int c = 0; c < 2; ++c) {
            for (int k = 0; k < 2; ++k) {
                float value = m->outputs[k].getVoltage(c);
                if (i >= 2048 && previous[c][k] <= 0 && value > 0) ++crossings[c][k];
                previous[c][k] = value;
            }
            float diff = m->outputs[3].getVoltage(c);
            REQUIRE(std::abs(2 * diff - previous[c][0] + previous[c][1]) < 1e-5f);
        }
    }
    for (auto& out : m->outputs) REQUIRE(out.getChannels() == 2);
    for (int c = 0; c < 2; ++c) {
        float a = rack::dsp::FREQ_C4 * (1 + c);
        REQUIRE(std::abs(crossings[c][0] - a) <= 1);
        REQUIRE((std::abs(crossings[c][1] - a * (c ? 2.f : 1.5f)) <= 1));
    }
}

// Changing only B's ratio should reach A through the magnetic path.
TEST_CASE("Henry feedback", "[henry]") {
    for (float depth : {0.f, .2f, -.2f}) {
        Basis::DSP::Henry left, right;
        float difference = 0;
        for (int i = 0; i < 2048; ++i) {
            auto run = [&](Basis::DSP::Henry& voice, float b) {
                return voice.process(1.f/48000, 110, b, depth, 0, .25f, 0, .1f, .3f, 0);
            };
            auto x = run(left, 165);
            auto y = run(right, 220);
            difference += std::abs(x[0] - y[0]);
        }
        if (depth == 0) REQUIRE(difference == 0);
        else REQUIRE(difference > 100);
    }

    // An external carrier replaces B in the multiplier only.
    Basis::DSP::Henry normal, external;
    float peak = 0;
    for (int i = 0; i < 2048; ++i) {
        auto x = normal.process(1.f/48000, 110, 165, .1f, 0, .2f, 0, 0, .35f, 1);
        auto y = external.process(1.f/48000, 110, 165, .1f, 0, .2f, 0, 0, .35f, 1, true, 0);
        REQUIRE((x[0] == y[0] && x[1] == y[1]));
        peak = std::max(peak, std::abs(x[3] - y[3]));
    }
    REQUIRE(peak > 2);
}

// Exercise the audio path, including CV changes and Rack's output decimator.
void checkTransition(float rate, bool useCV) {
    std::unique_ptr<rack::Module> m(modelHenry->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    m->params[2].setValue(0);
    m->params[3].setValue(0);
    m->params[6].setValue(0);
    m->inputs[4].channels = 1;
    float prev = 0, slope = 0, peak = 0;
    int crossings = 0;
    int change = int(rate / 2);
    for (int i = 0; i < rate; ++i) {
        if (i == change) {
            if (useCV) m->inputs[4].setVoltage(10);
            else m->params[2].setValue(10);
        }
        m->process({rate, 1.f / rate, i});
        float y = m->outputs[1].getVoltage();
        if (i >= change && i < change + 32)
            peak = std::max(peak, std::abs((y - prev) - slope));
        if (i >= change + int(.02f * rate) && prev <= 0 && y > 0) ++crossings;
        slope = y - prev;
        prev = y;
    }
    REQUIRE(peak < .01f);
    REQUIRE(std::abs(crossings - .48f * 2 * rack::dsp::FREQ_C4) <= 1);
}

TEST_CASE("Henry free ratio", "[henry]") {
    std::unique_ptr<rack::Module> m(modelHenry->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    m->params[2].setValue(5.5f);
    m->params[3].setValue(0);
    m->params[6].setValue(0);
    m->params[10].setValue(1);
    m->inputs[4].channels = 2;
    m->inputs[4].setVoltage(1.5f, 1);
    float prev[2] = {};
    int cycles[2] = {};
    for (int i = 0; i < 48000; ++i) {
        m->process({48000, 1.f/48000, i});
        for (int c = 0; c < 2; ++c) {
            float v = m->outputs[1].getVoltage(c);
            if (i > 32 && prev[c] <= 0 && v > 0) ++cycles[c];
            prev[c] = v;
        }
    }
    REQUIRE(std::abs(cycles[0] - .5f*rack::dsp::FREQ_C4*std::sqrt(4.f/3)) < 2);
    REQUIRE(std::abs(cycles[1] - .75f*rack::dsp::FREQ_C4) < 2);
}

void checkPull(float rate) {
    for (float depth : {-.2f, .2f}) {
        Basis::DSP::Henry v;
        float dt = 1.f/rate;
        auto run = [&](float ratio, bool enabled) {
            float b = 200 * v.tune(dt, ratio, enabled);
            v.process(dt, 200, b, depth, 0, .25f, .15f, .1f, .3f, 0);
        };
        for (int i = 0; i < rate / 2; ++i) run(1.02f, true);
        double offset = v.b.phase - v.a.phase;
        REQUIRE(std::cos(2*M_PI*offset) * depth > .15);
        int wrapsA = 0, wrapsB = 0;
        for (int i = 0; i < rate / 2; ++i) {
            double a = v.a.phase, b = v.b.phase;
            run(1.02f, true);
            wrapsA += v.a.phase < a;
            wrapsB += v.b.phase < b;
            REQUIRE(std::abs(std::remainder(v.b.phase - v.a.phase - offset, 1.)) < 1e-4);
        }
        REQUIRE((wrapsA == 101 && wrapsB == 101));
        for (int i = 0; i < rate / 2; ++i) {
            double a = v.a.phase, b = v.b.phase;
            run(1.2f, true);
            wrapsA += v.a.phase < a;
            wrapsB += v.b.phase < b;
        }
        REQUIRE(wrapsB - wrapsA > 15);
        for (int i = 0; i < rate / 10; ++i) run(1, false);
        REQUIRE(v.pull == 0);
        v.reset();
        REQUIRE(v.tune(dt, .25f, false) == .25f);
    }
}

// At 48 kHz, 160 samples contain exactly 13 cycles at 3900 Hz. Project
// onto the six in-band harmonics to catch folded sidebands at high drive.
TEST_CASE("Henry high feedback", "[henry]") {
    Basis::DSP::Henry v;
    double energy = 0, real[6] = {}, imag[6] = {};
    for (int i = -24000; i < 160; ++i) {
        auto out = v.process(1.f/48000, 3900, 7800, .95f, 0, .85f, .9f, .1f, .04f, 0);
        if (i < 0) continue;
        double sum = .5 * (out[0] + out[1]);
        energy += sum * sum;
        for (int h = 0; h < 6; ++h) {
            double angle = 2*M_PI*(h+1)*13*i/160;
            real[h] += sum * std::cos(angle);
            imag[h] += sum * std::sin(angle);
        }
    }
    double harmonic = 0;
    for (int h = 0; h < 6; ++h)
        harmonic += (real[h]*real[h] + imag[h]*imag[h]) / 80;
    REQUIRE((energy > 160 && harmonic > .99 * energy));
}

// Every front-panel control should affect the voice without another cable.
TEST_CASE("Henry knobs", "[henry]") {
    for (int id = 0; id < 10; ++id) {
        std::unique_ptr<rack::Module> low(modelHenry->createModule()), high(modelHenry->createModule());
        low->outputs[2].channels = high->outputs[2].channels = 1;
        low->params[id].setValue(low->paramQuantities[id]->minValue);
        high->params[id].setValue(high->paramQuantities[id]->maxValue);
        double delta = 0;
        for (int i = 0; i < 8192; ++i) {
            low->process({48000, 1.f/48000, i});
            high->process({48000, 1.f/48000, i});
            float d = low->outputs[2].getVoltage() - high->outputs[2].getVoltage();
            if (i >= 4096) delta += d*d;
        }
        REQUIRE(std::sqrt(delta / 4096) > .5);
    }
}

TEST_CASE("Henry randomize", "[henry]") {
    auto saved = rack::random::local();
    rack::random::local().seed(543, 721);
    std::unique_ptr<rack::Module> m(modelHenry->createModule());
    m->outputs[2].channels = 1;
    m->params[1].setValue(.125f);
    int intervals = 0;
    for (int i = 0; i < 128; ++i) {
        float pitch = i % 4 - 2;
        m->params[0].setValue(pitch);
        m->onRandomize({});
        REQUIRE((m->params[0].getValue() == pitch && m->params[1].getValue() == .125f));
        REQUIRE((m->params[10].getValue() == 0 && m->params[11].getValue() == 0));
        float ratio = m->params[2].getValue();
        REQUIRE((ratio == std::round(ratio) && ratio >= 0 && ratio <= 10));
        intervals |= 1 << int(ratio);
        double sum = 0, squares = 0;
        for (int n = 0; n < 4096; ++n) {
            m->process({48000, 1.f/48000, 4096*i+n});
            float y = m->outputs[2].getVoltage();
            REQUIRE((std::isfinite(y) && std::abs(y) <= 6.f));
            if (n >= 2048) {
                sum += y;
                squares += y*y;
            }
        }
        double power = squares/2048 - (sum/2048)*(sum/2048);
        REQUIRE((power > .25 && power < 24));
    }
    // Cover suboctave, unison, octave and above.
    REQUIRE(((intervals & 0x1c) && (intervals & 0x20) && (intervals & 0x100) && (intervals & 0x600)));
    m->params[10].setValue(1);
    m->params[11].setValue(1);
    m->onRandomize({});
    float free = m->params[2].getValue();
    REQUIRE((free != 5 && std::abs(free - 5) <= .161f));
    m->inputs[4].channels = 1;
    m->onRandomize({});
    REQUIRE(m->params[2].getValue() == free);
    REQUIRE((m->params[10].getValue() == 1 && m->params[11].getValue() == 1));
    rack::random::local() = saved;
}

TEST_CASE("Henry core", "[henry]") {
    Basis::DSP::Henry voice;
    auto tick = [&]() {
        return voice.process(1.f/48000, 110, 165, .3f, .1f, .5f, .7f, .25f, .4f, 0);
    };
    for (int i = 0; i < 100; ++i) tick();
    const double b = voice.b.phase;
    voice.a.sync(1);
    REQUIRE((voice.a.phase == 0 && voice.b.phase == b && b > 0));
    tick();
    voice.a.sync(5);
    REQUIRE(voice.a.phase > 0);
    voice.a.sync(0);
    voice.a.sync(5);
    REQUIRE(voice.a.phase == 0);
    voice.reset();
    REQUIRE((voice.a.field == 0 && voice.b.memory == 0 && !voice.a.high));
    Basis::DSP::Henry::Core core;
    Basis::DSP::Henry::Shape shape{0, 0, 1, 0, .2f, 1};
    core.tick(0, 1.57f, shape, 0);
    core.tick(0, 0, shape, 0);
    REQUIRE(std::abs(core.field - .25f) < 1e-5f);
}

} // namespace

TEST_CASE("Henry pitch, transitions and polyphony", "[henry]") {
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
        checkPitch(rate);
        checkPull(rate);
        checkTransition(rate, false);
        checkTransition(rate, true);
    }
    std::unique_ptr<rack::Module> m(modelHenry->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    for (auto& in : m->inputs) in.channels = 16;
    float peak = 0;
    for (int i = 0; i < 2048; ++i) {
        for (int c = 0; c < 16; ++c)
            for (int k = 0; k < 12; ++k)
                m->inputs[k].setVoltage(12.f * std::sin(.031f*i + k + c), c);
        m->process({44100, 1.f / 44100, i});
        for (auto& out : m->outputs) {
            REQUIRE(out.getChannels() == 16);
            for (int c = 0; c < 16; ++c) {
                float x = out.getVoltage(c);
                REQUIRE((std::isfinite(x) && std::abs(x) <= 6.001f));
                peak = std::max(peak, std::abs(x));
            }
        }
    }
    REQUIRE(peak > 2.f);
}
