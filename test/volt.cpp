// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/volt.hpp"
#include "rack_context.hpp"
#include "near.hpp"
#include <memory>

namespace {
namespace V = Basis::DSP::Volt;

TEST_CASE_METHOD(TestRackContext, "Volt transfer", "[volt]") {
    V::Transfer t;
    REQUIRE_THAT(t.process(-8), Near(-8, 1e-5f));
    t.scale = -2;
    t.bias = 5;
    REQUIRE_THAT(t.process(1), Near(3, 1e-5f));
    t = {};
    t.curve = 0.5f;
    REQUIRE_THAT(t.process(-2.5f), Near(-1.25f, 1e-5f));
    REQUIRE_THAT(t.process(7), Near(7, 1e-5f));
    t.unipolar = true;
    REQUIRE_THAT(t.process(5), Near(2.5f, 1e-5f));
    t.curve = -0.5f;
    REQUIRE_THAT(t.process(2.5f), Near(5, 1e-5f));
    t = {};
    t.fold = 1;
    REQUIRE_THAT(t.process(2), Near(0, 1e-5f));
    REQUIRE_THAT(t.process(-3), Near(5, 1e-5f));
    t = {};
    t.steps = 120;
    REQUIRE_THAT(t.process(-0.09f), Near(-1.f/12, 1e-5f));
    t.steps = 4;
    REQUIRE_THAT(t.process(3), Near(2.5f, 1e-5f));

    V::Meter meter;
    for (int i = 0; i < 4800; ++i) meter.add(i == 7 ? -5 : 0);
    REQUIRE_THAT(meter.low, Near(-5, 1e-5f));
    REQUIRE_THAT(meter.high, Near(0, 1e-5f));
    REQUIRE_THAT(meter.mean(), Near(-5.f / 4800, 1e-5f));
    REQUIRE_THAT(meter.rms(), Near(5 / std::sqrt(4800.f), 1e-5f));
}

TEST_CASE_METHOD(TestRackContext, "Volt pitch", "[volt]") {
    V::Pitch p;
    V::Quantizer q;
    REQUIRE_THAT(q.process(0.047f, p), Near(0.047f, 1e-5f));
    p.scale = 2;
    // C to D, then back. Jitter within five cents of C# holds either note.
    for (float note : {0.f, 0.99f, 1.04f}) REQUIRE_THAT(q.process(note/12, p), Near(0, 1e-5f));
    for (float note : {1.06f, 1.01f, 0.96f}) REQUIRE_THAT(q.process(note/12, p), Near(2.f/12, 1e-5f));
    REQUIRE_THAT(q.process(0.94f/12, p), Near(0, 1e-5f));
    p.root = 1;
    REQUIRE_THAT(q.process(0.99f/12, p), Near(1.f/12, 1e-5f));
    p.scale = 1;
    REQUIRE_THAT(q.process(-0.6f/12, p), Near(-1.f/12, 1e-5f));
    for (int i = 1; i < V::scaleCount; ++i) {
        p.scale = i;
        const auto& s = V::scales[i];
        for (int j = 0; j < s.count; ++j) {
            const float v = (s.notes[j] + p.root)/12.f - 2;
            p.shift = 0;
            REQUIRE_THAT(q.process(v, p), Near(v, 1e-5f));
            p.shift = s.count;
            REQUIRE_THAT(q.process(v, p), Near(v+1, 1e-5f));
            p.shift = -s.count;
            REQUIRE_THAT(q.process(v, p), Near(v-1, 1e-5f));
        }
    }
}

TEST_CASE_METHOD(TestRackContext, "Volt operations", "[volt]") {
    const float expected[] = {2, 1, -3, -1.5f, 5, 8, -8, -1.8f};
    for (int i = 0; i < V::Count; ++i) {
        REQUIRE_THAT(V::morph(i, -3, 5), Near(expected[i], 1e-5f));
        if (i + 1 < V::Count)
            REQUIRE_THAT(V::morph(i + 0.25f, -3, 5), Near(0.75f*expected[i] + 0.25f*expected[i+1], 1e-5f));
    }
    REQUIRE_THAT(V::morph(-10, -3, 5), Near(2, 1e-5f));
    REQUIRE_THAT(V::morph(20, -3, 5), Near(-1.8f, 1e-5f));
    REQUIRE_THAT(V::morph(7, 0, -10), Near(0, 1e-5f));
}
} // namespace

TEST_CASE_METHOD(TestRackContext, "Volt routing, presets and state", "[volt]") {
    std::unique_ptr<rack::Module> m(modelVolt->createModule());
    REQUIRE((m->params.size() == 16 && m->inputs.size() == 3 && m->outputs.size() == 4));
    for (auto& port : m->outputs) port.channels = 1;
    auto step = [&] { m->process({48000, 1.f / 48000, 0}); };
    auto read = [&](int i) { return m->outputs[i].getVoltage(); };
    auto& a = m->inputs[0];
    auto& b = m->inputs[1];
    auto& cv = m->inputs[2];
    a.channels = b.channels = 1;
    a.setVoltage(-3);
    b.setVoltage(5);
    step();
    REQUIRE_THAT(read(0), Near(-3, 1e-5f));
    REQUIRE_THAT(read(1), Near(5, 1e-5f));
    REQUIRE_THAT(read(2), Near(2, 1e-5f));
    REQUIRE_THAT(read(3), Near(-8, 1e-5f));

    cv.channels = 16;
    cv.setVoltage(3.5f, 15);
    step();
    for (auto& port : m->outputs) REQUIRE(port.getChannels() == 16);
    REQUIRE_THAT(m->outputs[2].getVoltage(15), Near(1.75f, 1e-5f));
    REQUIRE_THAT(m->outputs[3].getVoltage(15), Near(-8, 1e-5f));
    m->params[14].setValue(4);
    m->params[15].setValue(-0.5f);
    cv.setVoltage(2);
    step();
    REQUIRE_THAT(read(2), Near(-1.5f, 1e-5f));

    // Hold A through a 2..6 V excursion. Only release changes the mapping.
    cv.channels = 0;
    m->params[12].setValue(1);
    a.setVoltage(2);
    step();
    REQUIRE_THAT(read(0), Near(2, 1e-5f));
    a.setVoltage(6);
    step();
    REQUIRE_THAT(read(0), Near(6, 1e-5f));
    m->params[12].setValue(0);
    step();
    REQUIRE_THAT(read(0), Near(5, 1e-5f));
    REQUIRE_THAT(read(1), Near(5, 1e-5f));
    a.setVoltage(1);
    step();
    REQUIRE_THAT(read(0), Near(-5, 1e-5f));
    a.setVoltage(4);
    step();
    REQUIRE_THAT(read(0), Near(0, 1e-5f));
    m->params[10].setValue(1);
    step();
    REQUIRE_THAT(read(0), Near(5, 1e-5f));

    // A tiny or stationary signal must not overwrite a useful calibration.
    m->params[12].setValue(1);
    step();
    a.setVoltage(4.001f);
    step();
    m->params[12].setValue(0);
    a.setVoltage(4);
    step();
    REQUIRE_THAT(read(0), Near(5, 1e-5f));

    b.channels = 2;
    b.setVoltage(-1);
    b.setVoltage(1, 1);
    m->params[13].setValue(1);
    step();
    m->params[13].setValue(0);
    step();
    REQUIRE_THAT(read(1), Near(-5, 1e-5f));
    REQUIRE_THAT(m->outputs[1].getVoltage(1), Near(5, 1e-5f));
    REQUIRE_THAT(m->outputs[0].getVoltage(1), Near(5, 1e-5f));
    json_t* state = m->dataToJson();
    m->dataFromJson(nullptr);
    step();
    REQUIRE_THAT(read(0), Near(4, 1e-5f));
    REQUIRE_THAT(read(1), Near(-1, 1e-5f));
    m->dataFromJson(state);
    json_decref(state);
    step();
    REQUIRE_THAT(read(0), Near(5, 1e-5f));
    REQUIRE_THAT(read(1), Near(-5, 1e-5f));

    b.channels = 1;
    auto preset = [&](std::string name, float left, float right) {
        auto path = "presets/Volt/" + name + ".vcvm";
        json_t* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && json_array_size(json_object_get(root, "params")) == 16));
        m->dataFromJson(json_object_get(root, "data"));
        for (int i = 0; i < 16; ++i) {
            auto* entry = json_array_get(json_object_get(root, "params"), i);
            REQUIRE(json_integer_value(json_object_get(entry, "id")) == i);
            m->params[i].setValue(json_number_value(json_object_get(entry, "value")));
        }
        json_decref(root);
        a.setVoltage(left);
        b.setVoltage(right);
        step();
        for (int i = 0; i < 4; ++i) REQUIRE(std::isfinite(read(i)));
    };
    b.channels = 0;
    preset("Diatonic thirds", 0, 0);
    REQUIRE_THAT(read(0), Near(0, 1e-5f));
    REQUIRE_THAT(read(1), Near(4.f/12, 1e-5f));
    REQUIRE_THAT(read(2), Near(4.f/12, 1e-5f));
    REQUIRE_THAT(read(3), Near(-4.f/12, 1e-5f));
    a.channels = 16;
    a.setVoltage(2.f/12, 15);
    step();
    REQUIRE_THAT(m->outputs[1].getVoltage(15), Near(5.f/12, 1e-5f));
    // The same boundary voltage holds C on voice one and D on voice sixteen.
    a.setVoltage(1.f/12);
    a.setVoltage(1.f/12, 15);
    step();
    REQUIRE_THAT(read(1), Near(4.f/12, 1e-5f));
    REQUIRE_THAT(m->outputs[1].getVoltage(15), Near(5.f/12, 1e-5f));
    a.channels = 1;
    a.setVoltage(-1.f/12);
    step();
    REQUIRE_THAT(read(1), Near(2.f/12, 1e-5f));
    b.channels = 1;
    b.setVoltage(10.9f/12);
    step();
    REQUIRE_THAT(read(1), Near(14.f/12, 1e-5f));
    state = m->dataToJson();
    m->dataFromJson(nullptr);
    b.channels = 0;
    step();
    REQUIRE_THAT(read(1), Near(0, 1e-5f));
    m->dataFromJson(state);
    json_decref(state);
    step();
    REQUIRE_THAT(read(1), Near(2.f/12, 1e-5f));
    preset("Null test", 0.037f, 0);
    REQUIRE_THAT(read(0), Near(0.037f, 1e-5f));
    REQUIRE_THAT(read(1), Near(0, 1e-5f));
    b.channels = 1;
    preset("Mid and side", 6, -2);
    REQUIRE_THAT(read(2), Near(2, 1e-5f));
    REQUIRE_THAT(read(3), Near(4, 1e-5f));
    preset("Null test", 3, 3);
    REQUIRE_THAT(read(2), Near(0, 1e-5f));
    b.channels = 0;
    preset("Envelope and inverse", 4, 4);
    REQUIRE_THAT(read(0), Near(9, 1e-5f));
    REQUIRE_THAT(read(1), Near(1, 1e-5f));
    for (int i = 0; i < 32; ++i) {
        m->onRandomize({});
        for (float v : {-5.f, 5.f}) {
            a.setVoltage(v);
            step();
            REQUIRE_THAT(read(0), Near(5 + v, 1e-5f));
            REQUIRE_THAT(read(1), Near(5 - v, 1e-5f));
        }
    }
    preset("Chromatic staircase and fifth", 0.01f, 0.01f);
    REQUIRE_THAT(read(0), Near(0, 1e-5f));
    REQUIRE_THAT(read(1), Near(7.f / 12, 1e-5f));
    // Independent rounding on opposite sides of zero can widen a fifth at ties.
    for (int i = -24; i <= 24; ++i) {
        a.setVoltage((i + 0.5f) / 12);
        step();
        REQUIRE_THAT(read(1) - read(0), Near(7.f/12, 1e-5f));
    }
    const float melody = read(0);
    m->onRandomize({});
    step();
    REQUIRE_THAT(read(0), Near(melody, 1e-5f));
    REQUIRE(std::abs(read(1) - melody - 7.f/12) > 0.01f);
    preset("Full-wave rectifier", -3, 0);
    REQUIRE_THAT(read(2), Near(3, 1e-5f));
    a.setVoltage(4);
    step();
    REQUIRE_THAT(read(2), Near(4, 1e-5f));
    for (int i = 0; i < 64; ++i) {
        m->onRandomize({});
        step();
        REQUIRE((read(0) > 0 && read(1) < 0));
        for (int j : {8, 9}) REQUIRE(m->params[j].getValue() <= 0.32f);
    }
    preset("Velocity curves", 2.5f, 0);
    REQUIRE_THAT(read(0), Near(5, 1e-5f));
    REQUIRE_THAT(read(1), Near(0.625f, 1e-5f));
    preset("Pentatonic mirror", -5, 0);
    REQUIRE_THAT(read(0), Near(0, 1e-5f));
    REQUIRE_THAT(read(1), Near(1, 1e-5f));
    a.setVoltage(5);
    step();
    REQUIRE_THAT(read(0), Near(1, 1e-5f));
    REQUIRE_THAT(read(1), Near(0, 1e-5f));
    for (int i = 0; i < 64; ++i) {
        float old = read(1);
        m->onRandomize({});
        step();
        REQUIRE_THAT(read(0), Near(1, 1e-5f));
        REQUIRE((read(1) != old && std::abs(read(1)) < 2));
        REQUIRE_THAT(read(2), Near((read(0)+read(1))*0.5f, 1e-5f));
        state = m->dataToJson();
        REQUIRE(json_integer_value(json_object_get(state, "scale")) == 7);
        REQUIRE(json_is_true(json_object_get(state, "copyA")));
        json_decref(state);
    }

    // Reset through Rack's own parameter quantities, even during Learn.
    m->params[12].setValue(1);
    step();
    m->onReset({});
    const float defaults[] = {1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
    for (int i = 0; i < 16; ++i) REQUIRE_THAT(m->params[i].getValue(), Near(defaults[i], 1e-5f));
    a.setVoltage(-2.345f);
    step();
    REQUIRE_THAT(read(0), Near(-2.345f, 1e-5f));
    REQUIRE_THAT(read(1), Near(0, 1e-5f));
    REQUIRE_THAT(read(2), Near(-2.345f, 1e-5f));
    REQUIRE_THAT(read(3), Near(-2.345f, 1e-5f));
    for (int i = 0; i < 128; ++i) {
        m->onRandomize({});
        step();
        REQUIRE((std::abs(read(2)) > 0 && std::abs(read(2)) <= 5));
        REQUIRE(m->params[4].getValue() * m->params[5].getValue() < 0);
        for (int j : {2,3,10,11,12,13}) REQUIRE_THAT(m->params[j].getValue(), Near(0, 1e-5f));
    }
    preset("Velocity curves", 10, 0);
    cv.channels = 1;
    cv.setVoltage(0);
    for (int i = 0; i < 64; ++i) {
        m->onRandomize({});
        REQUIRE_THAT(m->params[14].getValue(), Near(1, 1e-5f));
        REQUIRE_THAT(m->params[15].getValue(), Near(1, 1e-5f));
        a.setVoltage(0);
        step();
        REQUIRE_THAT(read(0), Near(0, 1e-5f));
        REQUIRE_THAT(read(1), Near(0, 1e-5f));
        a.setVoltage(10);
        step();
        REQUIRE_THAT(read(0), Near(10, 1e-5f));
        REQUIRE_THAT(read(1), Near(10, 1e-5f));
    }
    cv.channels = 0;
    b.channels = 1;
    preset("Wavefold and ring modulate", 2, 4);
    REQUIRE_THAT(read(2), Near(read(0)*0.4f, 1e-5f));
    preset("Envelope intersection", 3, 8);
    REQUIRE_THAT(read(2), Near(std::min(read(0), read(1)), 1e-5f));
    preset("Carved steps", -3, 5);
    REQUIRE_THAT(read(2), Near(0.5f*(std::max(read(0), read(1)) + std::abs(read(3))), 1e-5f));
}
