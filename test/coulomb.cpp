// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "../src/dsp/coulomb.hpp"
#include "rack_context.hpp"
#include <catch_amalgamated.hpp>
#include <memory>

TEST_CASE_METHOD(TestRackContext, "Coulomb randomize", "[coulomb]") {
    std::unique_ptr<rack::Module> m(modelCoulomb->createModule());
    for (auto& out : m->outputs) out.channels = 1;
    int frame = 0;
    auto tick = [&] {
        for (int j = 0; j < 6000; ++j) m->process({48000, 1.f / 48000, frame++});
    };
    m->process({48000, 1.f / 48000, frame++});
    tick();
    const float downbeat = m->outputs[0].getVoltage();
    REQUIRE((downbeat > 5 && m->outputs[4].getVoltage() == 10));
    for (int i = 1; i < 16; ++i) tick();
    m->params[6].setValue(1);
    m->process({48000, 1.f / 48000, frame++});
    m->params[6].setValue(0);
    auto* take = m->dataToJson();
    REQUIRE(json_array_size(json_object_get(take, "capture")) == 16);
    m->params[0].setValue(97);
    m->params[1].setValue(11);
    m->params[15].setValue(1);
    m->onRandomize({});
    REQUIRE((m->params[0].getValue() == 97 && m->params[1].getValue() == 11));
    REQUIRE((m->params[15].getValue() == 1 && std::abs(m->params[4].getValue()) >= 0.2f));
    auto* varied = m->dataToJson();
    REQUIRE(json_equal(take, varied));
    json_decref(take);
    json_decref(varied);
    auto* legacy = json_pack("[{s:i,s:i}]", "id", 0, "value", 120);
    m->paramsFromJson(legacy);
    json_decref(legacy);
    REQUIRE(m->params[15].getValue() == 0);
    m->onReset({});
    for (auto* q : m->paramQuantities) REQUIRE(q->getValue() == q->getDefaultValue());
    m->process({48000, 1.f / 48000, frame++});
    tick();
    REQUIRE((m->outputs[0].getVoltage() == downbeat && m->lights.back().getBrightness() == 0));
    for (int pass = 0; pass < 32; ++pass) {
        m->params[15].setValue(pass % 2);
        m->onRandomize({});
        REQUIRE((m->params[4].getValue() == 0 && m->params[6].getValue() == 0));
        int hits[2] = {};
        for (int i = 0; i < 16; ++i) {
            tick();
            for (int j = 0; j < 2; ++j) hits[j] += m->outputs[j].getVoltage() > 0;
        }
        REQUIRE((hits[0] && hits[1]));
        if (pass % 2) REQUIRE(hits[0] + hits[1] == 16);
    }
}

TEST_CASE_METHOD(TestRackContext, "Coulomb rhythm generation, capture and routing", "[coulomb]") {
    using C = Basis::DSP::Coulomb;
    {
        C split(87);
        C::Controls controls;
        controls.split = true;
        controls.length = 8;
        // Even empty reservoirs pass the clock. A take remembers routing
        // and articulation independently of subsequent live controls.
        for (int i = 0; i < 8; ++i) {
            controls.coupling = i % 2 ? 1 : -1;
            split.tick(controls, 0.125);
            REQUIRE(split.display[i][i % 2].count == 1);
            REQUIRE(!split.display[i][1 - i % 2].count);
        }
        split.toggle(8);
        controls.velocity = 0;
        for (int i = 0; i < 8; ++i) {
            split.tick(controls, 0.125);
            REQUIRE(split.history[8 + i][i % 2].count == 1);
        }
        split.toggle(8);
        REQUIRE(!split.generate(controls)[1].count);
        controls.velocity = 1;
        controls.coupling = 0;
        for (int i = 0; i < 128; ++i) {
            split.tank[i % 2].energy = 1;
            split.tank[1 - i % 2].energy = 0;
            const auto step = split.generate(controls);
            REQUIRE((step[i % 2].count && !step[1 - i % 2].count));
        }
    }
    C::Controls c;
    C engine(42);
    c.length = 7;
    for (int i = 0; i < 128; ++i) {
        c.coupling = -1;
        engine.tank[0].energy = engine.tank[1].energy = 1;
        engine.tick(c, 0.125);
        REQUIRE(engine.tank[0].fired != engine.tank[1].fired);
        for (auto& t : engine.tank) t.advance(0.125, true);
    }
    engine.reset();
    engine.tank[0].energy = 1;
    c.coupling = 0;
    engine.tick(c, 0.125);
    REQUIRE((engine.tank[0].fired && !engine.tank[1].fired));
    engine.reset();
    engine.tank[0].energy = 1;
    c.coupling = 1;
    engine.tick(c, 0.125);
    REQUIRE((engine.tank[0].fired && engine.tank[1].fired));

    // A single external peak charges a stopped reservoir. A four-hit train
    // divides the debit and repeats at the same phase across sample rates.
    c.coupling = 0;
    c.voice[0].threshold = 0.25f;
    c.voice[0].charge = 0;
    c.voice[0].discharge = 1;
    c.burst = 1;
    for (int rate : {44100, 48000, 96000, 192000}) {
        const double dt = 1. / rate;
        engine.reset();
        auto& t = engine.tank[0];
        t.integrate(dt, 0.2, c.voice[0], 0, -10);
        REQUIRE((t.energy > 0.9 && t.energy <= 1));
        engine.tick(c, 0.2);
        REQUIRE((t.fired && t.remaining == 3 && t.gate > t.strike));
        int count = 1;
        float last = t.level;
        for (int i = 1; i <= rate / 5; ++i) {
            t.advance(dt, false);
            if (t.fired) {
                REQUIRE((std::abs(i - count * rate / 20) <= 1 && t.level < last));
                ++count;
                last = t.level;
            }
            REQUIRE((t.envelope >= 0 && t.envelope <= 1 && t.energy >= 0));
        }
        REQUIRE((count == 4 && t.strike == 0 && t.gate == 0 && t.energy < 1e-6));
        t.energy = 1;
        for (int i = 0; i < rate; ++i) t.integrate(dt, 0.2, c.voice[0], 1, 0);
        REQUIRE(t.energy < 0.02);
    }

    // Capture the last 7 of 40 steps across a ring wrap. Each step is
    // distinguishable by its tail, including after a paired shuffle.
    engine.reset();
    for (int i = 0; i < 40; ++i) {
        for (int j = 0; j < 2; ++j) {
            engine.tank[j].energy = 1;
            c.voice[j].tail = i * 0.02f;
        }
        engine.tick(c, 0.2);
    }
    engine.toggle(7);
    REQUIRE(engine.size == 7);
    c.burst = 0;
    c.velocity = 0;
    for (int i = 0; i < 7; ++i) {
        engine.tick(c, 0.1);
        REQUIRE(engine.tank[0].tail == (33 + i) * 0.02f);
        REQUIRE((engine.tank[0].remaining == 3 && engine.tank[0].spacing == 0.025));
    }
    c.memory = 1;
    int seen = 0;
    for (int i = 0; i < 7; ++i) {
        engine.tick(c, 0.1);
        REQUIRE(engine.tank[0].tail == engine.tank[1].tail);
        int index = std::lround(engine.tank[0].tail * 50) - 33;
        REQUIRE((index >= 0 && index < 7));
        seen |= 1 << index;
    }
    REQUIRE(seen == 127);
    c.memory = -1;
    engine.tick(c, 0.1);
    REQUIRE(!engine.display[0][0].count);
    engine.reset();
    c.memory = 0;
    engine.tick(c, 0.1);
    REQUIRE(engine.tank[0].remaining == 3);
    engine.toggle(7);
    REQUIRE(!engine.size);

    std::unique_ptr<rack::Module> m(modelCoulomb->createModule());
    std::unique_ptr<rack::Module> h(modelHertz->createModule());
    REQUIRE((m->outputs.size() == 10 && m->inputs.size() == 13));
    for (auto& out : m->outputs) out.channels = 1;
    h->inputs[7].channels = 1;
    m->params[2].setValue(1);
    m->params[9].setValue(0);
    m->params[3].setValue(0);
    int frame = 0;
    auto run = [&](int samples) {
        while (samples--) m->process({48000, 1.f / 48000, frame++});
    };
    run(5999);
    REQUIRE((m->outputs[0].getVoltage() == 0 && m->outputs[8].getVoltage() > 9));
    run(2);
    REQUIRE((m->outputs[0].getVoltage() >= 3 && m->outputs[4].getVoltage() == 10));
    float peak = 0;
    for (int i = 0; i < 4800; ++i) {
        h->inputs[7].setVoltage(m->outputs[0].getVoltage());
        h->process({48000, 1.f / 48000, i});
        peak = std::max(peak, std::abs(h->outputs[1].getVoltage()));
        run(1);
    }
    REQUIRE(peak > 0.001f);
    m->params[6].setValue(1);
    run(1);
    auto* saved = m->dataToJson();
    REQUIRE(json_array_size(json_object_get(saved, "capture")) == 1);
    m->params[6].setValue(0);
    m->dataFromJson(saved);
    auto* loaded = m->dataToJson();
    REQUIRE(json_equal(saved, loaded));
    json_decref(saved);
    json_decref(loaded);
    auto& clock = m->inputs[0];
    clock.channels = 1;
    run(12000);
    REQUIRE(m->outputs[0].getVoltage() == 0);
    clock.setVoltage(5);
    run(1);
    REQUIRE((m->outputs[0].getVoltage() > 0 && m->outputs[4].getVoltage() == 10));
    clock.setVoltage(0);
    run(480);
    clock.setVoltage(10);
    run(1);
    REQUIRE(m->outputs[5].getVoltage() == 0);
    run(1);
    REQUIRE(m->outputs[5].getVoltage() == 10);
    run(12000);
    REQUIRE((m->outputs[0].getVoltage() == 0 && m->outputs[4].getVoltage() == 0));
    clock.setVoltage(0);
    run(1);
    m->inputs[1].channels = 1;
    m->inputs[1].setVoltage(10);
    clock.setVoltage(10);
    run(1);
    REQUIRE((m->outputs[0].getVoltage() > 0 && m->outputs[4].getVoltage() == 10));

    auto* old = json_pack("{s:i,s:[]}", "seed", 42, "phrase");
    for (int i = 0; i < 16; ++i)
        json_array_append_new(json_object_get(old, "phrase"), json_integer(i % 2 ? 65535 : 1));
    m->params[2].setValue(0.5);
    m->params[3].setValue(0.5);
    m->dataFromJson(old);
    auto* migrated = m->dataToJson();
    auto* rows = json_object_get(migrated, "capture");
    REQUIRE(json_array_size(rows) == 16);
    for (int i = 0; i < 16; ++i)
        REQUIRE(json_integer_value(json_array_get(json_array_get(json_array_get(rows, i), i % 2), 0)) == 1);
    json_decref(old);
    json_decref(migrated);

    for (auto name : {"Backbeat", "Three over four", "Seven against four", "Hertz call and response", "Drifting offbeats",
                      "Linked showers", "Split current", "External sparks"}) {
        const auto path = std::string("presets/Coulomb/") + name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE(root);
        auto* controls = json_object_get(root, "params");
        REQUIRE(json_array_size(controls) == m->params.size());
        for (size_t i = 0; i < m->params.size(); ++i) {
            auto* entry = json_array_get(controls, i);
            REQUIRE(json_integer_value(json_object_get(entry, "id")) == int(i));
            const double value = json_number_value(json_object_get(entry, "value"));
            auto* q = m->paramQuantities[i];
            REQUIRE((value >= q->minValue && value <= q->maxValue));
        }
        m->paramsFromJson(controls);
        auto* data = json_object_get(root, "data");
        m->dataFromJson(data);
        auto* restored = m->dataToJson();
        REQUIRE(json_equal(json_object_get(data, "seed"), json_object_get(restored, "seed")));
        REQUIRE(json_array_size(json_object_get(data, "capture")) ==
               json_array_size(json_object_get(restored, "capture")));
        if (std::string(name) == "Split current") {
            // Check the entire step, including any late burst repeats.
            clock.setVoltage(0);
            run(6000);
            int hits[2] = {};
            for (int step = 0; step < 32; ++step) {
                int strikes = 0;
                bool high[2] = {};
                for (int sample = 0; sample < 6000; ++sample) {
                    clock.setVoltage(sample == 0 ? 10 : 0);
                    run(1);
                    for (int j = 0; j < 2; ++j) {
                        const bool gate = m->outputs[j].getVoltage() >= 1;
                        if (gate && !high[j]) {
                            ++hits[j];
                            ++strikes;
                        }
                        high[j] = gate;
                    }
                }
                REQUIRE(strikes == 1);
            }
            REQUIRE((hits[0] && hits[1]));
        }
        if (std::string(name) == "Backbeat" || std::string(name) == "Three over four") {
            int hits[2] = {};
            for (int step = 0; step < m->params[1].getValue(); ++step) {
                clock.setVoltage(0);
                run(6000);
                clock.setVoltage(10);
                run(1);
                for (int j = 0; j < 2; ++j) hits[j] += m->outputs[j].getVoltage() > 0;
            }
            const bool backbeat = std::string(name) == "Backbeat";
            REQUIRE((hits[0] == (backbeat ? 4 : 3) && hits[1] == (backbeat ? 6 : 4)));
        }
        json_decref(restored);
        json_decref(root);
    }

    // With both reservoirs empty, LINK still steers the entire clock.
    m->params[15].setValue(1);
    m->params[3].setValue(0);
    m->inputs[5].channels = 1;
    for (int i = 0; i < 8; ++i) {
        clock.setVoltage(0);
        run(6000);
        m->inputs[5].setVoltage(i % 2 ? 5 : -5);
        clock.setVoltage(10);
        run(1);
        REQUIRE(m->outputs[i % 2].getVoltage() > 0);
        REQUIRE(m->outputs[1 - i % 2].getVoltage() == 0);
    }
    m->inputs[5].channels = 0;
    m->params[15].setValue(0);

    // External sparks has no internal charge. Either polarity excites a
    // reservoir between clocks. LOCK does not turn a temporary loop into
    // a permanent take when the patch is saved.
    clock.setVoltage(0);
    m->inputs[1].setVoltage(0);
    run(6000);
    REQUIRE((m->outputs[8].getVoltage() == 0 && m->outputs[9].getVoltage() == 0));
    m->inputs[10].channels = 1;
    m->inputs[10].setVoltage(-10);
    run(1);
    m->inputs[10].setVoltage(0);
    REQUIRE((m->outputs[8].getVoltage() > 9 && m->outputs[0].getVoltage() == 0));
    clock.setVoltage(5);
    run(1);
    REQUIRE(m->outputs[0].getVoltage() > 0);
    m->inputs[2].channels = 1;
    m->inputs[2].setVoltage(10);
    run(128);
    REQUIRE(m->lights.back().getBrightness() == 1);
    auto* temporary = m->dataToJson();
    REQUIRE(json_array_size(json_object_get(temporary, "capture")) == 0);
    json_decref(temporary);
    m->inputs[2].setVoltage(0);
    run(128);
    REQUIRE(m->lights.back().getBrightness() == 0);
}
