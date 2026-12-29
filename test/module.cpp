// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/pascal.hpp"
#include "../src/dsp/hertz.hpp"
#include "rack_context.hpp"
#include "near.hpp"
#include <cmath>
#include <memory>
#include <random>

using rack::Module;

// Numeric IDs are part of the saved patch format.
enum { Attack, Release, Ratio, Threshold, Makeup, Mix, Gain, Auto, Knee, Direction, Mode,
       SideHP, Gap, Drive, Tone, Bands, Low, Mid, High };

TEST_CASE("Pascal two-way compression", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    Basis::DSP::Compressor c;
    c.thresholdDb = -12.f;
    c.gapDb = 3.f;
    REQUIRE_THAT(c.gainDb(-80.f), Near(6.f));
    c.gapDb = 6.f;
    REQUIRE_THAT(c.gainDb(-4.f), Near(-6.f));
    REQUIRE_THAT(c.gainDb(-15.f), Near(0.f));
    REQUIRE_THAT(c.gainDb(-26.f), Near(6.f));
    REQUIRE_THAT(c.gainDb(-80.f), Near(12.f));
    c.softKnee = true;
    REQUIRE_THAT(c.gainDb(-15.f), Near(0.f));
    REQUIRE_THAT(c.gainDb(-18.f), Near(0.5625f));
    c.softKnee = false;
    c.upward = true;
    REQUIRE_THAT(c.gainDb(-20.f), Near(6.f));
    REQUIRE_THAT(c.gainDb(-9.f), Near(0.f));
    REQUIRE_THAT(c.gainDb(-2.f), Near(-3.f));
    REQUIRE_THAT(c.autoMakeup(), Near(Basis::DSP::amplitude(4.5f)));
    c.expand = true;
    REQUIRE_THAT(c.gainDb(-20.f), Near(0.f));

    std::unique_ptr<Module> m(modelPascal->createModule());
    m->onSampleRateChange({rate, 1.f / rate});
    m->inputs[0].channels = m->inputs[1].channels = 1;
    m->outputs[0].channels = m->outputs[1].channels = 1;
    m->params[Threshold].setValue(Basis::DSP::amplitude(-12.f));
    m->inputs[0].setVoltage(-5.f);
    m->inputs[1].setVoltage(5.f * Basis::DSP::amplitude(-32.f));
    auto* state = json_pack("{s:f,s:f,s:i}", "compression_gap_db", 12., "wet_drive", 4., "env_mode", 0);
    m->dataFromJson(state);
    json_decref(state);
    REQUIRE_THAT(m->params[Gap].getValue(), Near(12.f));
    REQUIRE_THAT(m->params[Drive].getValue(), Near(4.f));
    auto run = [&] {
        for (int i = 0; i < rate * 0.1f; ++i) m->process({rate, 1.f / rate, i});
        return m->outputs[0].getVoltage();
    };
    const float wet = -2.5f * std::tanh(4.f * Basis::DSP::amplitude(6.f)) / std::tanh(2.f);
    REQUIRE_THAT(run(), Near(wet));
    REQUIRE_THAT(m->outputs[1].getVoltage(), Near(10.f * Basis::DSP::amplitude(6.f)));
    m->params[Mix].setValue(0.5f);
    REQUIRE_THAT(run(), Near((wet - 5.f) / 2));
    m->params[Mix].setValue(0.f);
    REQUIRE_THAT(run(), Near(-5.f));
    m->params[Mix].setValue(1.f);
    state = json_pack("{s:f,s:f}", "compression_gap_db", -1., "wet_drive", 99.);
    m->dataFromJson(state);
    json_decref(state);
    REQUIRE_THAT(run(), Near(-5.f));
}

TEST_CASE("Pascal multiband", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    Basis::DSP::Pascal p;
    p.reset(rate);
    float trims[3] = {};
    p.configure(rate, 0.001f, 0, 1, 0, 0, trims);
    // Complementary bands reconstruct the delayed dry signal even during a fade.
    std::mt19937 random(123);
    std::uniform_real_distribution<float> noise(-0.5f, 0.5f);
    for (int i = 0; i < rate / 10; ++i) {
        const float x = noise(random);
        const float y = p.process(x, 0.f, 1.f / rate);
        REQUIRE_THAT(y, Near(p.full.delayedInput(), 1e-6f));
    }
    // A steady low key should only duck the low band.
    p.full.thresholdDb = -12.f;
    p.configure(rate, 0.001f, 0, 1, 0, 0, trims);
    auto settle = [&] {
        float y = 0;
        for (int i = 0; i < rate / 5; ++i) y = p.process(0.5f, 1.f, 1.f / rate);
        return y;
    };
    REQUIRE_THAT(settle(), Near(0.5f * Basis::DSP::amplitude(-9.f)));
    REQUIRE_THAT(p.bands[1].envelope(), Near(1.f));
    REQUIRE_THAT(p.bands[2].envelope(), Near(1.f));
    REQUIRE_THAT(p.gainChange, Near(0.75f));
    REQUIRE_THAT(p.envelope, Near((2.f + Basis::DSP::amplitude(-9.f)) / 3.f));
    p.configure(rate, 0.001f, 150, 1, 0, 0, trims);
    REQUIRE_THAT(settle(), Near(0.5f));

    std::unique_ptr<Module> m(modelPascal->createModule());
    m->onSampleRateChange({rate, 1.f / rate});
    for (auto& input : m->inputs) input.channels = 1;
    for (auto& output : m->outputs) output.channels = 1;
    auto response = [&](float hz) {
        double energy = 0;
        const int n = int(rate / 10);
        for (int i = 0; i < 2 * n; ++i) {
            m->inputs[0].setVoltage(std::sin(2. * M_PI * hz * i / rate));
            m->process({rate, 1.f / rate, i});
            const float v = m->outputs[0].getVoltage();
            if (i >= n) energy += v * v;
        }
        return std::sqrt(2. * energy / n);
    };
    m->inputs[11].setVoltage(5.f);
    REQUIRE_THAT(response(30), Near(1.f));
    m->inputs[10].setVoltage(10.f);
    const float frequencies[] = {30, 700, 10000};
    for (int i = 0; i < 3; ++i) {
        m->inputs[11 + i].setVoltage(5.f);
        REQUIRE(response(frequencies[i]) > 3.5f);
        m->inputs[11 + i].setVoltage(0.f);
    }
    m->inputs[9].setVoltage(5.f);
    REQUIRE((response(30) < 0.55f && response(10000) > 1.9f));
    m->inputs[9].setVoltage(0.f);
    m->inputs[8].setVoltage(10.f);
    REQUIRE(response(700) > 1.5f);
    m->inputs[8].setVoltage(0.f);
    m->inputs[10].setVoltage(0.f);
    m->params[Threshold].setValue(Basis::DSP::amplitude(-12.f));
    m->inputs[1].setVoltage(5.f);
    REQUIRE_THAT(response(700), Near(Basis::DSP::amplitude(-9.f)));
    m->inputs[6].setVoltage(3.f);
    REQUIRE_THAT(response(700), Near(1.f));
    m->inputs[7].setVoltage(5.f);
    REQUIRE_THAT(response(700), Near(Basis::DSP::amplitude(12.f)));
}

void checkDelay(Module& m, float rate, float seconds) {
    m.onSampleRateChange({rate, 1.f / rate});
    json_t* state = json_pack("{s:f}", "look_ahead", seconds);
    m.dataFromJson(state);
    json_decref(state);
    m.params[Mix].setValue(0.5f);
    const int delay = int(seconds * rate);
    for (int i = 0; i <= delay + 1; ++i) {
        m.inputs[0].setVoltage(i == 0 ? 2.f : 0.f);
        m.process({rate, 1.f / rate, i});
        REQUIRE_THAT(m.outputs[0].getVoltage(), Near(i == delay ? 2.f : 0.f));
    }
}

// Independent input/output examples, in dB relative to a -18 dB threshold.
// Columns cover the inactive region, both sides of the knee and gain limits.
struct ModeCase {
    bool expand, upward;
    float output[5]; // input offsets of -24, -2, 0, +2, +6 dB
    float activeOffset; // input offset producing exactly 12 dB of gain change
};

const ModeCase modes[] = {
    {false, false, {-24, -2, 0, 0.5f, 1.5f}, 16}, // downward compression
    {false, true,  {-12, -0.5f, 0, 2, 6}, -16},   // upward compression
    {true, false,  {-84, -8, 0, 2, 6}, -4},       // downward expansion
    {true, true,   {-24, -2, 0, 8, 18}, 4},       // upward expansion
};

TEST_CASE("Pascal audio curves", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    const float offsets[] = {-24, -2, 0, 2, 6};
    for (const auto& mode : modes) {
        for (bool peak : {false, true}) {
            std::unique_ptr<Module> m(modelPascal->createModule());
            m->onSampleRateChange({rate, 1.f / rate});
            m->inputs[0].channels = 1;
            m->outputs[0].channels = m->outputs[1].channels = 1;
            m->params[Threshold].setValue(Basis::DSP::amplitude(-18));
            m->params[Ratio].setValue(4);
            m->params[Mode].setValue(mode.expand);
            m->params[Direction].setValue(mode.upward);
            m->params[Release].setValue(0.f); // 1 ms
            auto* state = json_pack("{s:b,s:i}", "is_peak_metering", int(peak), "env_mode", 0);
            m->dataFromJson(state);
            json_decref(state);
            int frame = 0;
            for (bool external : {false, true}) {
                m->inputs[1].channels = external;
                for (int k = 0; k < 5; ++k) {
                    const float level = 5.f * Basis::DSP::amplitude(-18 + offsets[k]);
                    const float input = external ? 0.5f : level;
                    const float db = mode.output[k] - offsets[k];
                    // Bipolar square waves have equal RMS and peak levels.
                    for (int i = 0; i < int(rate * 0.02f); ++i) {
                        const float sign = i % 2 ? -1.f : 1.f;
                        m->inputs[0].setVoltage(input * sign);
                        if (external) m->inputs[1].setVoltage(-level * sign);
                        m->process({rate, 1.f / rate, frame++});
                        if (i > rate * 0.018f) {
                            const float out = m->outputs[0].getVoltage();
                            REQUIRE(out * sign > 0.f);
                            REQUIRE_THAT(20.f * std::log10(std::abs(out / input)), Near(db, 0.001f));
                            REQUIRE_THAT(m->outputs[1].getVoltage(), Near(10.f * Basis::DSP::amplitude(db)));
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("Pascal detector", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    Basis::DSP::Meter meter;
    meter.reset(rate);
    const int window = int(std::round(rate * 0.001f));
    for (int i = 0; i < window; ++i) REQUIRE_THAT(meter.process(1.f), Near(1.f));
    REQUIRE_THAT(meter.process(0.f), Near(1.f - 1.f / window));
    for (int i = 1; i < window; ++i) meter.process(0.f);
    REQUIRE_THAT(meter.process(1.f), Near(1.f / window));

    for (const auto& mode : modes) {
        Basis::DSP::Compressor c;
        c.reset(rate);
        c.expand = mode.expand;
        c.upward = mode.upward;
        c.thresholdDb = -6.f;
        // A fresh detector at threshold should never engage either side.
        const float threshold = Basis::DSP::amplitude(-6.f);
        for (int i = 0; i < 2 * window; ++i)
            REQUIRE_THAT(c.process(1.f, threshold, 1.f / rate), Near(1.f));
    }
}

TEST_CASE("Pascal reversal", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    for (const auto& mode : modes) {
        Basis::DSP::Compressor c;
        c.reset(rate);
        c.thresholdDb = -18.f;
        c.expand = mode.expand;
        c.upward = mode.upward;
        c.attackShape = c.releaseShape = 0.f;
        c.attack = 0.001f;
        c.release = 0.1f;
        const float side = Basis::DSP::amplitude(-18.f + mode.activeOffset);
        auto run = [&](int n) {
            for (int i = 0; i < n; ++i) c.process(1.f, side, 1.f / rate);
            return 20.f * std::log10(c.envelope());
        };
        const float sign = mode.upward ? 1.f : -1.f;
        REQUIRE_THAT(run(int(rate * 0.005f)), Near(sign * 12.f, 0.001f));
        // Switch to the opposite gain direction on the same side of threshold.
        c.expand = !c.expand;
        c.upward = !c.upward;
        REQUIRE_THAT(run(int(rate * 0.05f)), Near(sign * 6.f, 0.01f));
        REQUIRE_THAT(run(int(rate * 0.05f)), Near(0.f, 0.01f));
        const float after = run(int(rate * 0.001f));
        REQUIRE(after * sign < -2.9f);
    }
}

TEST_CASE("Pascal curves", "[pascal]") {
    Basis::DSP::Compressor c;
    c.thresholdDb = -12.f;
    for (bool expand : {false, true}) {
        c.expand = expand;
        for (bool up : {false, true}) {
            c.upward = up;
            const float sign = up ? 1.f : -1.f;
            const float side = up == expand ? 1.f : -1.f;
            for (float ratio : {2.f, 4.f, 10.f}) {
                c.ratio = ratio;
                const float slope = expand ? ratio - 1.f : 1.f - 1.f / ratio;
                c.softKnee = false;
                REQUIRE_THAT(c.gainDb(-12.f), Near(0.f));
                REQUIRE_THAT(c.gainDb(-12.f + side), Near(sign * slope));
                REQUIRE_THAT(c.gainDb(-12.f - side), Near(0.f));
                c.softKnee = true;
                REQUIRE_THAT(c.gainDb(-12.f), Near(sign * slope * 0.75f));
                REQUIRE_THAT(c.gainDb(-12.f - side * 3.f), Near(0.f));
                REQUIRE_THAT(c.gainDb(-12.f + side * 3.f), Near(sign * std::min(up ? 12.f : 60.f, 3.f * slope)));
            }
        }
    }
    c.upward = c.expand = false;
    c.thresholdDb = -40.f;
    REQUIRE_THAT(c.autoMakeup(), Near(Basis::DSP::amplitude(12.f)));
}

TEST_CASE("Pascal soft knee", "[pascal]") {
    Basis::DSP::Compressor c;
    c.softKnee = true;
    c.thresholdDb = -18.f;
    for (const auto& mode : modes) {
        c.expand = mode.expand;
        c.upward = mode.upward;
        for (float ratio : {2.f, 4.f, 10.f}) {
            c.ratio = ratio;
            float previous = -120.f;
            for (int i = -960; i <= 120; ++i) {
                const float input = i / 10.f;
                const float gain = c.gainDb(input);
                const float output = input + gain;
                // Compression cannot reverse level order. Expansion cannot
                // reduce the spacing between two input levels, even at a cap.
                if (i > -960) {
                    const float step = output - previous;
                    REQUIRE((step >= (mode.expand ? 0.1f : 0.1f / ratio) - 0.0001f));
                    REQUIRE((step <= (mode.expand ? 0.1f * ratio : 0.1f) + 0.0001f));
                }
                REQUIRE((mode.upward ? gain >= 0.f : gain <= 0.f));
                REQUIRE((gain >= -60.f && gain <= 12.f));
                if (std::abs(input - c.thresholdDb) >= 3.f) {
                    c.softKnee = false;
                    REQUIRE_THAT(gain, Near(c.gainDb(input)));
                    c.softKnee = true;
                }
                previous = output;
            }
        }
    }
}

TEST_CASE("Pascal sine and silence", "[pascal]") {
    Basis::DSP::Compressor c;
    c.reset(48000.f);
    c.thresholdDb = -12.f;
    c.release = 0.001f;
    // A 1 kHz sine spans precisely one RMS window at 48 kHz.
    for (int i = 0; i < 480; ++i) {
        const float sample = std::sin(2. * 3.141592653589793 * i / 48.);
        c.process(1.f, sample, 1.f / 48000.f);
        if (i >= 240) {
            REQUIRE_THAT(c.detectorLevel(), Near(std::sqrt(0.5f)));
            REQUIRE_THAT(20.f * std::log10(c.envelope()), Near(-6.742275f));
        }
    }
    c.reset(192000.f);
    c.expand = true;
    c.attack = 1.f;
    for (int i = 0; i < 3 * 192000; ++i) {
        const float sample = c.process(0.f, 0.f, 1.f / 192000.f);
        REQUIRE_THAT(sample, Near(0.f));
    }
    REQUIRE_THAT(20.f * std::log10(c.envelope()), Near(-60.f));
}

TEST_CASE("Pascal envelope", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    Basis::DSP::Compressor c;
    c.peak = true;
    c.thresholdDb = -16.f; // 12 dB reduction at 4:1
    c.attack = c.release = 0.02f;
    const float dt = 1.f / rate;
    float previousMidpoint = 0.f;
    for (float shape : {-0.5f, 0.f, 0.5f}) {
        c.reset(rate);
        c.attackShape = c.releaseShape = shape;
        const int half = int(rate * 0.01f);
        for (int i = 0; i < half; ++i)
            c.process(1.f, 1.f, dt);
        REQUIRE(c.gainChange() > previousMidpoint);
        previousMidpoint = c.gainChange();
        for (int i = 0; i < 2 * half; ++i)
            c.process(1.f, 1.f, dt);
        REQUIRE_THAT(c.envelope(), Near(Basis::DSP::amplitude(-12.f)));
        for (int i = 0; i < 3 * half; ++i)
            c.process(1.f, 0.f, dt);
        REQUIRE_THAT(c.envelope(), Near(1.f));
    }
}

TEST_CASE("Pascal transitions", "[pascal]") {
    const float rate = GENERATE(44100.f, 48000.f, 96000.f, 192000.f);
    CATCH_CAPTURE(rate);
    Basis::DSP::Compressor c;
    c.reset(rate);
    const float dt = 1.f / rate;
    for (int i = 0; i < int(rate * 0.02f); ++i)
        c.process(1.f, 0.f, dt);
    c.setLookAhead(0.01f, rate);
    REQUIRE_THAT(c.process(-1.f, 0.f, dt), Near(-1.f));
    for (int i = 0; i < int(rate * 0.006f); ++i)
        c.process(-1.f, 0.f, dt);
    REQUIRE_THAT(c.delayedInput(), Near(1.f));
    c.makeup = Basis::DSP::amplitude(12.f);
    const float first = c.process(-1.f, 0.f, dt);
    REQUIRE((first > 1.f && first < 1.05f));
    for (int i = 0; i < int(rate * 0.03f); ++i)
        c.process(-1.f, 0.f, dt);
    REQUIRE_THAT(c.process(-1.f, 0.f, dt), Near(-c.makeup));
}

TEST_CASE("Hertz voices", "[hertz]") {
    auto create = [](int rotation) {
        std::unique_ptr<Module> m(modelHertz->createModule());
        for (auto& output : m->outputs) output.channels = 1;
        json_t* data = json_pack("{s:i}", "strikeRotation", rotation);
        m->dataFromJson(data);
        json_decref(data);
        data = m->dataToJson();
        REQUIRE(json_integer_value(json_object_get(data, "strikeRotation")) == rotation);
        json_decref(data);
        return m;
    };
    // A mono source and mono modulation fan out across independent ladders.
    auto bank = create(2);
    auto single = create(0);
    for (auto* m : {bank.get(), single.get()}) {
        m->inputs[0].channels = m->inputs[4].channels = 1;
        m->inputs[4].setVoltage(2);
    }
    bank->inputs[2].channels = bank->inputs[5].channels = 16;
    single->inputs[2].channels = 1;
    single->inputs[2].setVoltage(-1);
    bank->inputs[2].setVoltage(-1, 15);
    bank->inputs[5].setVoltage(10, 15);
    float peak = 0;
    for (int i = 0; i < 1024; ++i) {
        for (auto* m : {bank.get(), single.get()}) {
            m->inputs[0].setVoltage(3 * std::sin(i * 0.07f));
            m->process({48000, 1.f / 48000, i});
        }
        for (int b = 0; b < 3; ++b) {
            auto& out = bank->outputs[b];
            REQUIRE(out.channels == 16);
            REQUIRE_THAT(out.getVoltage(15), Near(single->outputs[b].getVoltage()));
            peak = std::max(peak, std::abs(out.getVoltage(15)));
            for (int c = 0; c < 15; ++c) REQUIRE(out.getVoltage(c) == 0);
        }
    }
    REQUIRE(peak > 0.5f);
    bank->inputs[2].channels = bank->inputs[5].channels = 1;
    bank->process({48000, 1.f / 48000, 1024});
    bank->inputs[2].channels = 16;
    bank->process({48000, 1.f / 48000, 1025});
    for (auto& out : bank->outputs) REQUIRE(out.getVoltage(15) == 0);

    // Compare the rotating mix to individually pitched, independently struck
    // ladders, including held gates, pitch changes between hits and wraparound.
    for (int mode : {1, 2}) {
        auto m = create(mode);
        m->inputs[2].channels = m->inputs[7].channels = 1;
        m->params[0].setValue(std::log2(0.01f));
        m->params[2].setValue(0.97f);
        m->params[4].setValue(0.4f);
        m->params[7].setValue(0.5f);
        Basis::DSP::Hertz voices[4];
        float notes[4] = {};
        const int count = 1 << mode;
        for (int i = 0; i < 6000; ++i) {
            const int active = (i / 1000) % count;
            const float pitch = i % 1000 == 0 ? i / 2000.f : -2.f;
            const float gate = i % 1000 < 500 ? 8.f : 0.f;
            if (i % 1000 == 0) notes[active] = pitch;
            m->inputs[2].setVoltage(pitch);
            m->inputs[7].setVoltage(gate);
            m->process({48000, 1.f / 48000, i});
            double sum[3] = {};
            for (int j = 0; j < count; ++j) {
                const float hz = 20000 * std::exp2(m->params[0].getValue() + notes[j]);
                const auto y = voices[j].process(0, hz, 0.97f, 0.4f, 1.f / 48000,
                    0, 0.5, active == j ? gate : 0);
                sum[0] += y.low;
                sum[1] += y.band;
                sum[2] += y.high;
            }
            for (int b = 0; b < 3; ++b) {
                REQUIRE(m->outputs[b].channels == 1);
                REQUIRE_THAT(m->outputs[b].getVoltage(), Near(10 * std::tanh(0.5 * sum[b])));
            }
        }
    }
}

TEST_CASE_METHOD(TestRackContext, "Hertz controls", "[hertz]") {
    std::unique_ptr<Module> m(modelHertz->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    auto step = [&] { m->process({48000, 1.f / 48000, 0}); };
    auto rotation = [&] {
        auto* data = m->dataToJson();
        int mode = json_integer_value(json_object_get(data, "strikeRotation"));
        json_decref(data);
        return mode;
    };
    m->params[1].setValue(-0.3f);
    m->params[3].setValue(0.7f);
    m->params[5].setValue(-0.6f);
    m->paramQuantities[6]->randomizeEnabled = false;
    for (int i = 0; i < 128; ++i) {
        m->onRandomize({});
        float hz = 20000 * std::exp2(m->params[0].getValue());
        REQUIRE((hz >= 179.99f && hz <= 4800.01f));
        REQUIRE_THAT(m->params[1].getValue(), Near(-0.3f));
        REQUIRE_THAT(m->params[3].getValue(), Near(0.7f));
        REQUIRE_THAT(m->params[5].getValue(), Near(-0.6f));
        REQUIRE_THAT(m->params[6].getValue(), Near(0));
    }
    m->paramQuantities[6]->randomizeEnabled = true;
    m->inputs[2].channels = 1;
    m->params[0].setValue(-7);
    m->params[7].setValue(0);
    m->onRandomize({});
    REQUIRE_THAT(m->params[0].getValue(), Near(-7));
    REQUIRE_THAT(m->params[7].getValue(), Near(0));
    m->inputs[2].channels = 0;
    m->inputs[7].channels = 1;
    auto* data = json_pack("{s:i}", "strikeRotation", 2);
    m->dataFromJson(data);
    json_decref(data);
    float minRes = 1, maxRes = 0;
    for (int i = 0; i < 128; ++i) {
        m->onRandomize({});
        REQUIRE_THAT(m->params[0].getValue(), Near(-7));
        REQUIRE_THAT(m->params[7].getValue(), Near(0));
        REQUIRE(rotation() == 2);
        float res = m->params[2].getValue();
        REQUIRE((res >= 0.85f && res <= 0.99f));
        minRes = std::min(minRes, res);
        maxRes = std::max(maxRes, res);
    }
    REQUIRE(maxRes - minRes > 0.05f);
    m->inputs[7].setVoltage(10);
    for (int i = 0; i < 64; ++i) step();
    m->onReset({});
    const float defaults[] = {std::log2(0.05f), 0, 0.72f, 1, 0.25f, 1, 0, 0.2f, 0};
    for (int i = 0; i < 9; ++i) REQUIRE_THAT(m->params[i].getValue(), Near(defaults[i]));
    REQUIRE(rotation() == 0);
    REQUIRE_THAT(m->lights[6].getBrightness(), Near(1));
    for (int i = 0; i < 256; ++i) {
        step();
        for (auto& out : m->outputs) REQUIRE(out.getVoltage() == 0);
    }
    m->inputs[7].setVoltage(0);
    step();
    m->inputs[7].setVoltage(10);
    for (int i = 0; i < 16; ++i) step();
    REQUIRE(std::abs(m->outputs[0].getVoltage()) > 0.01f);

    struct Preset { const char* name; bool strike; int mode, band; };
    const Preset presets[] = {
        {"Acid bass", false, 0, 0}, {"Open ladder", false, 0, 0},
        {"Envelope brass", false, 0, 0}, {"Hollow fifths", false, 0, 1},
        {"Reverse sweep", false, 0, 1}, {"Hat extractor", false, 0, 2},
        {"Sub kick", true, 0, 0}, {"Glass mallet", true, 0, 1},
        {"Twin toms", true, 1, 0}, {"Four ringing strings", true, 2, 0}
    };
    for (auto preset : presets) {
        m.reset(modelHertz->createModule());
        auto path = std::string("presets/Hertz/") + preset.name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && json_is_string(json_object_get(root, "model"))));
        REQUIRE(modelHertz->slug == json_string_value(json_object_get(root, "model")));
        auto* controls = json_object_get(root, "params");
        REQUIRE(json_array_size(controls) == m->params.size());
        m->paramsFromJson(controls);
        for (size_t i = 0; i < m->params.size(); ++i) {
            auto* item = json_array_get(controls, i);
            REQUIRE(size_t(json_integer_value(json_object_get(item, "id"))) == i);
            REQUIRE(json_is_number(json_object_get(item, "value")));
            REQUIRE_THAT(m->params[i].getValue(), Near(json_number_value(json_object_get(item, "value"))));
        }
        m->dataFromJson(json_object_get(root, "data"));
        json_decref(root);
        REQUIRE(rotation() == preset.mode);
        auto& input = m->inputs[preset.strike ? 7 : 0];
        input.channels = 1;
        for (auto& out : m->outputs) out.channels = 1;
        float peak = 0;
        for (int i = 0; i < 4800; ++i) {
            input.setVoltage(preset.strike ? (i == 0 ? 10.f : 0.f) : (i % 240) / 24.f - 5.f);
            step();
            for (auto& out : m->outputs) REQUIRE(std::abs(out.getVoltage()) <= 10);
            peak = std::max(peak, std::abs(m->outputs[preset.band].getVoltage()));
        }
        REQUIRE(peak > 0.1f);
    }
}

TEST_CASE("Hertz filter response and modulation", "[hertz]") {
    REQUIRE(modelHertz->slug == "Hertz");
    std::unique_ptr<Module> m(modelHertz->createModule());
    REQUIRE((m->params.size() == 9 && m->inputs.size() == 8 && m->outputs.size() == 3));
    for (auto& port : m->inputs) port.channels = 1;
    for (auto& port : m->outputs) port.channels = 1;
    m->inputs[5].setVoltage(10);
    m->params[4].setValue(0);
    m->inputs[1].setVoltage(0.5f);
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
        const float dt = 1 / rate;
        for (int i = 0; i <= 8; ++i) {
            m->inputs[6].setVoltage(1.25f * i);
            for (int j = 0; j < int(0.2f * rate); ++j)
                m->process({rate, dt, j});
            REQUIRE_THAT(m->lights[3 * i].getBrightness(), Near(1));
            REQUIRE_THAT(m->outputs[0].getVoltage(), Near(0, 0.002f));
            REQUIRE_THAT(m->outputs[1].getVoltage(), Near(0));
            REQUIRE_THAT(m->outputs[2].getVoltage(), Near(0));
        }

        // A gated signal passes through the Rack controls and all outputs.
        m->params[6].setValue(0.75f);
        m->params[7].setValue(1);
        float peaks[3] = {};
        for (int j = 0; j < int(0.1f * rate); ++j) {
            m->inputs[0].setVoltage(5 * std::sin(440 * 6.2831853 * dt * j));
            m->process({rate, dt, j});
            for (int k = 0; k < 3; ++k) {
                const float v = std::abs(m->outputs[k].getVoltage());
                REQUIRE(v <= 10);
                peaks[k] = std::max(peaks[k], v);
            }
        }
        for (float v : peaks) REQUIRE(v > 0.1f);
        m->inputs[0].setVoltage(0);
        m->params[6].setValue(0);
        m->params[7].setValue(0.5f);

        // The gate amplitude is sampled on the rising edge. Neither holding
        // it nor releasing it may alter the ring, even with the VCA closed.
        auto ping = [&](float volts, float damp, bool held) {
            std::unique_ptr<Module> voice(modelHertz->createModule());
            voice->inputs[5].channels = voice->inputs[7].channels = 1;
            voice->outputs[0].channels = 1;
            voice->params[0].setValue(std::log2(180.f / 20000));
            voice->params[2].setValue(0.94f);
            voice->params[8].setValue(damp);
            double energy = 0;
            for (int j = 0; j < rate / 4; ++j) {
                voice->inputs[7].setVoltage(j == 0 ? volts : (held ? 8.f : 0.f));
                voice->process({rate, dt, j});
                const double v = voice->outputs[0].getVoltage();
                energy += v * v * dt;
            }
            return energy;
        };
        REQUIRE(ping(0.9f, 0, false) == 0);
        const double loud = ping(10, 0, true);
        REQUIRE(loud == ping(10, 0, false));
        REQUIRE((loud > ping(5, 0, false) && ping(5, 0, false) > 0));
        REQUIRE(ping(10, 1, false) < loud * 0.6);
        Basis::DSP::Hertz pulse;
        pulse.excite(5, dt);
        for (int j = 0; j < int(rate * 0.055f); ++j) pulse.excite(0.2, dt);
        REQUIRE_THAT(pulse.sweep, Near(0.5 / std::exp(1.), 0.001));
        pulse.excite(10, dt);
        REQUIRE(pulse.impulse == 0);
        pulse.excite(0, dt);
        pulse.excite(12, dt);
        REQUIRE((pulse.impulse == 1 && pulse.sweep == 1));

        Basis::DSP::Hertz filter;
        for (int i = 0; i < 50000; ++i) {
            const double phase = (i % 1001) / 1000.;
            const double x = std::sin(1337 * 6.2831853 * dt * i);
            const auto y = filter.process(x, 20 * std::pow(1000., phase), 1, phase, dt, 1, 1, i % 101 == 0 ? 10 : 0, 1);
            for (double v : {y.low, y.band, y.high})
                REQUIRE((std::isfinite(v) && std::abs(v) < 100));
        }
    }
    // Switch both controls between extremes at audio rate. Check raw
    // feedback levels before the module's output limiter.
    std::mt19937 random(123);
    Basis::DSP::Hertz stress;
    for (int i = 0; i < 100000; ++i) {
        const double hz = (random() & 1) ? 20000 : 20;
        const double x = (random() & 1) ? 1 : -1;
        const double resonance = random() & 1;
        const double melt = (random() % 1001) * 0.001;
        const auto y = stress.process(x, hz, resonance, melt, 1. / 44100, 1 - melt, resonance);
        for (double v : {y.low, y.band, y.high}) REQUIRE(std::abs(v) < 32);
    }

    // Measure the clean small-signal response at and around the cutoff.
    auto response = [](double frequency, double resonance) {
        Basis::DSP::Hertz filter;
        Basis::DSP::Bands power = {};
        for (int i = 0; i < 12000; ++i) {
            const double x = 0.001 * std::sin(6.283185307 * frequency * i / 48000);
            const auto y = filter.process(x, 1000, resonance, 0, 1. / 48000);
            if (i < 6000) continue;
            power.low += y.low * y.low;
            power.band += y.band * y.band;
            power.high += y.high * y.high;
        }
        return power;
    };
    const auto bass = response(100, 0.72);
    const auto peak = response(1000, 0.72);
    const auto treble = response(5000, 0.72);
    REQUIRE((bass.low > 0.002 && bass.low < 0.004));
    REQUIRE((peak.low > 25 * bass.low && peak.low > 100 * response(1000, 0).low));
    REQUIRE(peak.band > 100 * std::max(bass.band, treble.band));
    REQUIRE((treble.high > 100 * bass.high && treble.low < 0.01 * bass.low));

    // Each new control must change the tone of a gated saw independently.
    Basis::DSP::Hertz clean, melted, driven, accented;
    double meltDelta = 0, driveDelta = 0, accentDelta = 0;
    for (int i = 0; i < 48000; ++i) {
        const double x = i < 12000 ? (i % 480) / 240. - 1 : 0;
        const double dry = clean.process(x, 600, 0.8, 0, 1. / 48000).low;
        const double wet = melted.process(x, 600, 0.8, 1, 1. / 48000).low;
        const double hot = driven.process(x, 600, 0.8, 0, 1. / 48000, 1).low;
        const double hit = accented.process(x, 600, 0.8, 0, 1. / 48000, 0, 1).low;
        meltDelta += std::abs(wet - dry);
        driveDelta += std::abs(hot - dry);
        accentDelta += std::abs(hit - dry);
        if (i > 47000)
            for (double v : {dry, wet, hot, hit}) REQUIRE_THAT(v, Near(0));
    }
    REQUIRE((meltDelta > 1000 && driveDelta > 1000 && accentDelta > 1000));
}

// Both modules should complete repeated cycles without any cables or button presses.
static void checkDefaultLoop(rack::Model* model, int eoc) {
    std::unique_ptr<Module> module(model->createModule());
    auto& output = module->outputs[eoc];
    output.channels = 1;
    int cycles = 0;
    bool high = false;
    for (int frame = 0; frame < 2 * 48000; ++frame) {
        module->process({48000, 1.f / 48000, frame});
        bool next = output.getVoltage() > 0;
        if (next && !high) ++cycles;
        high = next;
    }
    REQUIRE(cycles >= 2);
}

TEST_CASE("Farad cycles without a cable", "[farad]") {
    checkDefaultLoop(modelFarad, 2);
}

TEST_CASE("Both Ampere channels cycle without cables", "[ampere]") {
    checkDefaultLoop(modelAmpere, 2);
    checkDefaultLoop(modelAmpere, 3);
}

TEST_CASE("Basis registers ten instruments and ten passive guides", "[plugin]") {
    REQUIRE(pluginInstance->models.size() == 20);
    for (const char* slug : {"PascalManual", "HertzManual", "WeberManual", "KirchhoffManual", "AmpereManual", "FaradManual", "RadianManual", "CoulombManual", "VoltManual", "HenryManual"}) {
        auto* model = pluginInstance->getModel(slug);
        REQUIRE(model);
        std::unique_ptr<Module> guide(model->createModule());
        REQUIRE((guide->params.empty() && guide->inputs.empty() && guide->outputs.empty()));
        REQUIRE(guide->lights.empty());
    }
}

TEST_CASE("Pascal recalls settings and processes sidechain and modulation inputs", "[pascal]") {
    REQUIRE(modelPascal->slug == "Pascal");
    std::unique_ptr<Module> module(modelPascal->createModule());
    auto& m = *module;
    REQUIRE((m.params.size() == 19 && m.inputs.size() == 14 && m.outputs.size() == 2));
    m.inputs[0].channels = 1;
    m.outputs[0].channels = m.outputs[1].channels = 1;

    json_t* state = json_pack("{s:b,s:f,s:f,s:f,s:i}", "is_peak_metering", 1,
        "attack_shape", -0.5, "release_shape", 0.0, "look_ahead", double(0.01f), "clipping_mode", 2);
    json_object_set_new(state, "env_mode", json_integer(2));
    m.dataFromJson(state);
    json_t* saved = m.dataToJson();
    REQUIRE(json_equal(state, saved));
    json_decref(state);
    json_decref(saved);

    state = json_pack("{s:f,s:i}", "look_ahead", -100.0, "clipping_mode", 99);
    m.dataFromJson(state);
    json_decref(state);
    m.onSampleRateChange({48000.f, 1.f / 48000.f});
    m.params[Mix].setValue(1.f);
    m.params[Threshold].setValue(0.5f);
    m.inputs[0].setVoltage(-5.f);
    auto settle = [&] {
        for (int i = 0; i < 12000; ++i) m.process({48000.f, 1.f / 48000.f, i});
        return m.outputs[0].getVoltage();
    };
    const float gain = std::pow(0.5f, 0.75f);
    REQUIRE_THAT(settle(), Near(-5.f * gain));
    REQUIRE_THAT(m.outputs[1].getVoltage(), Near(10.f * gain));
    m.params[Auto].setValue(1.f);
    REQUIRE_THAT(settle(), Near(-5.f));
    m.params[Auto].setValue(0.f);
    m.inputs[1].channels = 1;
    m.inputs[1].setVoltage(1.25f);
    REQUIRE_THAT(settle(), Near(-5.f));
    m.params[Mode].setValue(1.f);
    REQUIRE_THAT(settle(), Near(-5.f * 0.125f));
    m.params[Direction].setValue(1.f);
    REQUIRE_THAT(settle(), Near(-5.f));
    m.inputs[1].setVoltage(5.f);
    REQUIRE_THAT(settle(), Near(-5.f * Basis::DSP::amplitude(12.f)));
    m.params[Auto].setValue(1.f);
    REQUIRE_THAT(settle(), Near(-5.f));
    m.params[Auto].setValue(0.f);
    m.inputs[1].setVoltage(1.25f);
    m.params[Mode].setValue(0.f);
    REQUIRE_THAT(settle(), Near(-5.f / gain));
    m.processBypass({48000.f, 1.f / 48000.f, 0});
    REQUIRE_THAT(m.outputs[0].getVoltage(), Near(-5.f));

    // Rack's parameter reset requires a running engine. Exercise the module's
    // internal reset independently, keeping the panel values locked.
    for (auto* param : m.paramQuantities) param->resetEnabled = false;
    m.onReset({});
    m.params[Mode].setValue(0.f);
    m.params[Direction].setValue(0.f);
    REQUIRE_THAT(settle(), Near(-5.f));
    m.inputs[1].setVoltage(-5.f);
    m.params[Threshold].setValue(0.5f);
    m.params[Makeup].setValue(2.f);
    state = json_pack("{s:b,s:i}", "is_peak_metering", 1, "clipping_mode", 1);
    m.dataFromJson(state);
    REQUIRE_THAT(settle(), Near(-5.f));
    REQUIRE_THAT(m.outputs[1].getVoltage(), Near(10.f * gain));
    json_object_set_new(state, "clipping_mode", json_integer(2));
    m.dataFromJson(state);
    json_decref(state);
    REQUIRE_THAT(settle(), Near(-5.f * std::tanh(2.f * gain)));

    m.params[Makeup].setValue(1.f);
    m.params[Threshold].setValue(1.f);
    state = json_pack("{s:i}", "env_mode", 1);
    m.dataFromJson(state);
    json_decref(state);
    for (int i = 2; i < 6; ++i) m.inputs[i].channels = 1;
    m.inputs[2].setVoltage(-3.f);
    m.inputs[3].setVoltage(-2.5f);
    REQUIRE_THAT(settle(), Near(-5.f * Basis::DSP::amplitude(-6.f)));
    REQUIRE_THAT(m.outputs[1].getVoltage(), Near(5.f));
    m.inputs[4].setVoltage(-3.f);
    m.inputs[5].setVoltage(-10.f);
    REQUIRE_THAT(settle(), Near(-5.f * Basis::DSP::amplitude(-6.f)));
    m.inputs[5].setVoltage(0.f);
    REQUIRE_THAT(settle(), Near(-5.f * Basis::DSP::amplitude(-12.f)));
    state = json_pack("{s:i}", "env_mode", 2);
    m.dataFromJson(state);
    json_decref(state);
    m.inputs[1].setVoltage(2.5f);
    settle();
    REQUIRE_THAT(m.outputs[1].getVoltage(), Near(5.f));
}

TEST_CASE("Pascal look-ahead follows the sample rate", "[pascal]") {
    std::unique_ptr<Module> module(modelPascal->createModule());
    auto& m = *module;
    m.inputs[0].channels = 1;
    m.outputs[0].channels = m.outputs[1].channels = 1;
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
        for (float seconds : {0.f, 0.001f, 0.01f})
            checkDelay(m, rate, seconds);
    }
}
