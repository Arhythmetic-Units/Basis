// SPDX-License-Identifier: GPL-3.0-or-later
#include "rack_context.hpp"
#include "../src/plugin.hpp"
#include "near.hpp"
#include <cmath>
#include <memory>

namespace {
void checkPresetsAndReset(rack::Model* model, std::initializer_list<const char*> names) {
    std::unique_ptr<rack::Module> module(model->createModule());
    auto& m = *module;
    m.onSampleRateChange({48000, 1.f / 48000});
    auto* defaults = m.dataToJson();
    for (auto& output : m.outputs) output.channels = 1;
    m.inputs[0].channels = 1;
    int frame = 0;
    for (auto name : names) {
        const auto path = "presets/" + model->slug + "/" + name + ".vcvm";
        auto* root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && model->slug == json_string_value(json_object_get(root, "model"))));
        auto* params = json_object_get(root, "params");
        REQUIRE(json_array_size(params) == m.params.size());
        for (size_t i = 0; i < m.params.size(); ++i) {
            auto* entry = json_array_get(params, i);
            REQUIRE(size_t(json_integer_value(json_object_get(entry, "id"))) == i);
            auto* value = json_object_get(entry, "value");
            REQUIRE(json_is_number(value));
            const auto v = json_number_value(value);
            auto* q = m.paramQuantities[i];
            REQUIRE((v >= q->minValue && v <= q->maxValue));
        }
        m.paramsFromJson(params);
        m.dataFromJson(json_object_get(root, "data"));
        json_decref(root);
        float peak = 0;
        for (int j = 0; j < 12000; ++j) {
            m.inputs[0].setVoltage(4 * std::sin(j * 0.05f));
            m.process({48000, 1.f / 48000, frame++});
            for (auto& output : m.outputs) REQUIRE(std::isfinite(output.getVoltage()));
            if (j >= 10000) {
                // Wet-only intentionally routes channel one exclusively to SEND.
                int port = model == modelPascal || std::string(name) == "Wet only on channel one" ? 0 : 8;
                peak = std::max(peak, std::abs(m.outputs[port].getVoltage()));
            }
        }
        REQUIRE((peak > 0.1f && peak < 10.f));
        const bool lift = std::string(name) == "Quiet detail";
        if (lift || std::string(name) == "Short room") {
            // A quiet tail followed by a louder note. Both presets should
            // release their previous gain in time for the delayed attack.
            auto hold = [&](float voltage, int samples) {
                m.inputs[0].setVoltage(voltage);
                for (int i = 0; i < samples; ++i)
                    m.process({48000, 1.f / 48000, frame++});
                return m.outputs[0].getVoltage();
            };
            const float tail = hold(0.15f, 24000);
            REQUIRE((lift ? tail > 0.18f : tail < 0.055f));
            REQUIRE_THAT(hold(3.f, 49), Near(3.f, 0.05f));
        }
    }
    const int main = model == modelKirchhoff ? 8 : 0;
    const float last = m.outputs[main].getVoltage();
    m.onReset({});
    auto* restored = m.dataToJson();
    REQUIRE(json_equal(defaults, restored));
    json_decref(defaults);
    json_decref(restored);
    for (auto* q : m.paramQuantities) REQUIRE_THAT(q->getValue(), Near(q->getDefaultValue()));
    if (model == modelKirchhoff) {
        REQUIRE_THAT(m.lights[39].getBrightness(), Near(0.5f));
        for (int i = 0; i < 20; ++i) REQUIRE_THAT(m.lights[i].getBrightness(), Near(0));
    } else {
        for (auto& light : m.lights) REQUIRE_THAT(light.getBrightness(), Near(0));
    }
    m.inputs[0].setVoltage(2);
    m.process({48000, 1.f / 48000, frame++});
    REQUIRE_THAT(m.outputs[main].getVoltage(), Near(last));
    for (int i = 0; i < 97; ++i)
        m.process({48000, 1.f / 48000, frame++});
    if (model == modelKirchhoff) {
        REQUIRE_THAT(m.outputs[8].getVoltage(), Near(2));
        REQUIRE_THAT(m.outputs[9].getVoltage(), Near(2));
        REQUIRE_THAT(m.outputs[0].getVoltage(), Near(0));
    } else {
        REQUIRE_THAT(m.outputs[0].getVoltage(), Near(2));
        REQUIRE_THAT(m.outputs[1].getVoltage(), Near(0));
    }
}

TEST_CASE_METHOD(TestRackContext, "Kirchhoff width recall", "[kirchhoff]") {
    // A 10 ms tap is exactly three cycles behind a 300 Hz sine. A moving
    // tap would chirp through those cycles during the preset change.
    for (float rate : {44100.f, 48000.f, 96000.f}) {
        std::unique_ptr<rack::Module> m(modelKirchhoff->createModule());
        m->onSampleRateChange({rate, 1.f / rate});
        m->inputs[0].channels = m->outputs[9].channels = 1;
        for (int i = 0; i < 0.1f * rate; ++i) {
            if (i == int(0.05f * rate)) {
                m->params[8].setValue(0.25f);
                auto* state = json_object();
                m->dataFromJson(state);
                json_decref(state);
            }
            float signal = 4 * std::sin(2 * M_PI * 300 * i / rate);
            m->inputs[0].setVoltage(signal);
            m->process({rate, 1.f / rate, i});
            REQUIRE_THAT(m->outputs[9].getVoltage(), Near(signal));
        }
    }
}

TEST_CASE_METHOD(TestRackContext, "Kirchhoff randomize after boost", "[kirchhoff]") {
    std::unique_ptr<rack::Module> m(modelPascal->createModule());
    m->onSampleRateChange({48000, 1.f / 48000});
    m->inputs[0].channels = m->outputs[0].channels = m->outputs[1].channels = 1;
    auto* state = json_pack("{s:i}", "env_mode", 0);
    m->dataFromJson(state);
    json_decref(state);
    int frame = 0;
    for (int i = 0; i < 16; ++i) {
        m->params[12].setValue(6); // Gap lifts silence by 12 dB
        m->params[10].setValue(0);
        m->params[0].setValue(0);
        m->inputs[0].setVoltage(0);
        for (int j = 0; j < 1024; ++j) m->process({48000, 1.f / 48000, frame++});
        REQUIRE(m->outputs[1].getVoltage() > 39);
        m->onRandomize({});
        for (int j = 0; j < 100; ++j) m->process({48000, 1.f / 48000, frame++});
        REQUIRE(m->outputs[1].getVoltage() <= 10.001f);
        m->inputs[0].setVoltage(4);
        m->process({48000, 1.f / 48000, frame++});
        REQUIRE(m->outputs[0].getVoltage() < 8);
    }
}

TEST_CASE_METHOD(TestRackContext, "Kirchhoff mix randomize", "[kirchhoff]") {
    std::unique_ptr<rack::Module> mixer(modelKirchhoff->createModule());
    std::unique_ptr<rack::Module> dynamics(modelPascal->createModule());
    auto& k = mixer->params;
    auto& p = dynamics->params;
    mixer->inputs[4].channels = 1;
    k[8].setValue(0.7f);
    k[4].setValue(0.6f);
    k[12].setValue(0.4f);
    k[16].setValue(1);
    k[22].setValue(1);
    k[24].setValue(0.5f);
    k[25].setValue(0.3f);
    p[6].setValue(0.8f);
    dynamics->paramQuantities[14]->randomizeEnabled = false;
    mixer->paramQuantities[26]->randomizeEnabled = false;
    auto* routing = json_pack("{s:i,s:b,s:i,s:i,s:f}", "pre_fader", 5, "equal_power", 1,
        "env_mode", 2, "env_band", 3, "look_ahead", 0.01);
    mixer->dataFromJson(routing);
    dynamics->dataFromJson(routing);
    json_decref(routing);
    auto* before = mixer->dataToJson();
    auto* env = dynamics->dataToJson();
    int styles = 0;
    for (int i = 0; i < 128; ++i) {
        for (auto* m : {mixer.get(), dynamics.get()}) {
            m->onRandomize({});
            for (auto* q : m->paramQuantities)
                REQUIRE((q->getValue() >= q->minValue && q->getValue() <= q->maxValue));
        }
        REQUIRE_THAT(k[0].getValue(), Near(-k[1].getValue()));
        REQUIRE((std::abs(k[0].getValue()) >= 0.12f && std::abs(k[0].getValue()) <= 0.65f));
        REQUIRE_THAT(k[8].getValue(), Near(0.7f));
        REQUIRE_THAT(k[4].getValue(), Near(0.6f));
        REQUIRE_THAT(k[12].getValue(), Near(0.4f));
        REQUIRE_THAT(k[16].getValue(), Near(1));
        REQUIRE_THAT(k[22].getValue(), Near(1));
        REQUIRE_THAT(k[24].getValue(), Near(0.5f));
        REQUIRE_THAT(k[25].getValue(), Near(0.3f));
        REQUIRE_THAT(k[26].getValue(), Near(0));
        REQUIRE_THAT(p[6].getValue(), Near(0.8f));
        REQUIRE_THAT(p[14].getValue(), Near(0));
        REQUIRE((p[4].getValue() <= 1.413f && p[5].getValue() >= 0.45f && p[5].getValue() <= 0.8f));
        REQUIRE((!p[7].getValue() && !p[9].getValue() && !p[12].getValue()));
        styles |= p[10].getValue() ? 4 : p[13].getValue() ? 2 : 1;
    }
    REQUIRE(styles == 7);
    auto* after = mixer->dataToJson();
    auto* saved = dynamics->dataToJson();
    REQUIRE((json_equal(before, after) && json_equal(env, saved)));
    for (auto* state : {before, after, env, saved}) json_decref(state);
}
} // namespace

TEST_CASE_METHOD(TestRackContext, "Pascal factory presets and reset", "[pascal]") {
    checkPresetsAndReset(modelPascal, {"Bass follower", "Parallel drum lift", "Quiet detail",
        "Short room", "Tame bright hats", "Kick pocket"});
}

TEST_CASE_METHOD(TestRackContext, "Kirchhoff factory presets and reset", "[kirchhoff]") {
    checkPresetsAndReset(modelKirchhoff, {"Equal power crossfade", "Four voice stage", "Drum bus",
        "Shared space", "Wide keys", "Wet only on channel one"});
}

TEST_CASE_METHOD(TestRackContext, "Kirchhoff stereo routing and mixing", "[kirchhoff]") {
    REQUIRE(modelKirchhoff->slug == "Kirchhoff");
    std::unique_ptr<rack::Module> module(modelKirchhoff->createModule());
    auto& m = *module;
    auto& p = m.params;
    auto& out = m.outputs;
    auto input = [&](int id, float v) {
        m.inputs[id].channels = 1;
        m.inputs[id].setVoltage(v);
    };
    int frame = 0;
    auto run = [&](int count) {
        while (count--) m.process({48000, 1.f / 48000, frame++});
    };
    m.onSampleRateChange({48000, 1.f / 48000});
    input(0, 2);
    run(1);
    REQUIRE_THAT(out[8].getVoltage(), Near(2));
    REQUIRE_THAT(out[9].getVoltage(), Near(2));
    input(4, -2);
    m.inputs[4].channels = 2;
    m.inputs[4].setVoltage(-1, 1);
    input(1, 1);
    input(2, 2);
    input(3, 3);
    run(300);
    REQUIRE_THAT(out[8].getVoltage(), Near(8));
    REQUIRE_THAT(out[9].getVoltage(), Near(3));
    REQUIRE(m.lights[12].getBrightness() >= 1.5f);

    p[16].setValue(1);
    p[17].setValue(1);
    run(1);
    REQUIRE(out[8].getVoltage() > 7.9f);
    run(300);
    REQUIRE_THAT(out[8].getVoltage(), Near(3));
    p[21].setValue(1);
    p[4].setValue(1);
    input(8, 5);
    input(12, 5);
    input(16, 5);
    input(24, 2);
    p[24].setValue(0.5f);
    p[25].setValue(0.25f);
    run(300);
    REQUIRE_THAT(out[0].getVoltage(), Near(0.25f));
    REQUIRE_THAT(out[4].getVoltage(), Near(-0.75f));
    REQUIRE_THAT(out[8].getVoltage(), Near(0.5f));
    REQUIRE_THAT(out[9].getVoltage(), Near(-0.5f));
    input(28, -4);
    p[20].setValue(1);
    run(300);
    REQUIRE_THAT(out[0].getVoltage(), Near(0));
    REQUIRE_THAT(out[4].getVoltage(), Near(0));
    REQUIRE_THAT(out[8].getVoltage(), Near(0.25f));
    REQUIRE_THAT(out[9].getVoltage(), Near(-0.5f));
    json_t* legacy = json_pack("{s:[bbbb],s:[bbbb]}", "solo", 0,0,1,0, "mute", 0,0,0,1);
    m.dataFromJson(legacy);
    json_decref(legacy);
    run(300);
    REQUIRE_THAT(out[8].getVoltage(), Near(1.25f));
    REQUIRE_THAT(p[23].getValue(), Near(1));
    REQUIRE_THAT(p[20].getValue(), Near(0));

    for (float rate : {44100.f, 48000.f, 96000.f}) {
        m.onSampleRateChange({rate, 1.f / rate});
        p[10].setValue(1);
        input(22, 5);
        input(24, 0);
        input(28, 0);
        int delay = std::lround(rate * 0.02f);
        for (int j = 0; j <= delay + 1; ++j) {
            input(2, j == 0 ? 2 : 0);
            m.process({rate, 1.f / rate, frame++});
            REQUIRE_THAT(out[8].getVoltage(), Near(j == 0 ? 1 : 0));
            REQUIRE_THAT(out[9].getVoltage(), Near(j == delay ? 1 : 0));
        }
    }

    // Exercise the registered module with the original patch IDs.
    for (auto* quantity : m.paramQuantities)
        m.params[quantity->paramId].setValue(quantity->getDefaultValue());
    m.onSampleRateChange({48000, 1.f / 48000});
    for (auto& port : m.inputs) port = rack::engine::Input{};
    input(0, 10);
    input(4, -5);
    p[4].setValue(1);
    run(512);
    REQUIRE_THAT(out[8].getVoltage(), Near(10));
    REQUIRE_THAT(m.lights[39].getBrightness(), Near(0)); // inverted pair
    REQUIRE_THAT(m.lights[14].getBrightness(), Near(2));
    input(0, 0);
    input(4, 0);
    run(24000);
    REQUIRE_THAT(m.lights[14].getBrightness(), Near(2));
    run(25000);
    REQUIRE_THAT(m.lights[14].getBrightness(), Near(0));

    input(0, 10);
    input(4, 5);
    input(29, 10);
    m.onSampleRateChange({48000, 1.f / 48000});
    run(512);
    REQUIRE_THAT(m.lights[36].getBrightness(), Near(1));
    REQUIRE_THAT(m.lights[39].getBrightness(), Near(1));
    REQUIRE_THAT(out[0].getVoltage(), Near(10));
    REQUIRE_THAT(out[9].getVoltage(), Near(5));
    REQUIRE((out[8].getVoltage() > 5 && out[8].getVoltage() < 5.1f));
    input(29, 0);
    p[28].setValue(1);
    run(48000);
    REQUIRE_THAT(out[8].getVoltage(), Near(std::sqrt(50.f), 0.001f));
    REQUIRE_THAT(out[9].getVoltage(), Near(out[8].getVoltage() * 0.5f));
    REQUIRE_THAT(out[0].getVoltage(), Near(10));

    // A hard-left strip leaks into the next strip's right side only.
    p[28].setValue(0);
    p[0].setValue(-1);
    p[1].setValue(1);
    p[27].setValue(1);
    input(0, 0);
    input(4, 0);
    run(1024);
    input(4, 5);
    run(1);
    REQUIRE((out[9].getVoltage() > 0.2f && out[9].getVoltage() < 0.25f));
    REQUIRE_THAT(out[4].getVoltage(), Near(0));
    run(512);
    REQUIRE_THAT(out[9].getVoltage(), Near(0));
    p[21].setValue(1);
    run(512);
    input(4, 0);
    run(1);
    REQUIRE_THAT(out[9].getVoltage(), Near(0));

    input(8, 5);
    input(12, 5);
    input(16, 2);
    p[8].setValue(0.5f);
    input(20, 5);
    run(512);
    REQUIRE_THAT(m.lights[20].getBrightness(), Near(0.25f));
    REQUIRE_THAT(m.lights[24].getBrightness(), Near(0.2f));
    REQUIRE_THAT(m.lights[28].getBrightness(), Near(0.25f));
    REQUIRE_THAT(m.lights[32].getBrightness(), Near(0.5f / std::pow(10.f, 0.3f)));

    for (auto* q : m.paramQuantities) p[q->paramId].setValue(q->getDefaultValue());
    for (auto& port : m.inputs) port = rack::engine::Input{};
    m.onSampleRateChange({48000, 1.f / 48000});
    input(0, 4);
    input(1, 4);
    p[0].setValue(-1);
    p[1].setValue(1);
    p[4].setValue(1);
    p[5].setValue(1);
    input(8, 0);
    input(9, 10);
    run(512);
    json_t* routing = json_pack("{s:i,s:b}", "pre_fader", 1, "equal_power", 1);
    m.dataFromJson(routing);
    json_decref(routing);
    run(1);
    REQUIRE((out[0].getVoltage() > 0 && out[0].getVoltage() < 0.04f));
    for (int i = 0; i <= 10; ++i) {
        input(8, i);
        input(9, 10 - i);
        run(512);
        REQUIRE_THAT(std::hypot(out[8].getVoltage(), out[9].getVoltage()), Near(4));
        REQUIRE_THAT(out[0].getVoltage(), Near(4));
        REQUIRE_THAT(out[4].getVoltage(), Near(out[9].getVoltage()));
    }
    p[12].setValue(0);
    run(512);
    REQUIRE_THAT(out[8].getVoltage(), Near(0));
    REQUIRE_THAT(out[0].getVoltage(), Near(4));
    p[20].setValue(1);
    run(512);
    REQUIRE_THAT(out[0].getVoltage(), Near(0));
    p[20].setValue(0);
    p[17].setValue(1);
    run(512);
    REQUIRE_THAT(out[0].getVoltage(), Near(0));
    routing = m.dataToJson();
    REQUIRE(json_integer_value(json_object_get(routing, "pre_fader")) == 1);
    REQUIRE(json_is_true(json_object_get(routing, "equal_power")));
    json_decref(routing);

    // Patch Pascal's low-band follower to a pre-fader send for bass-triggered effects.
    p[17].setValue(0);
    for (float rate : {44100.f, 48000.f, 96000.f}) {
        std::unique_ptr<rack::Module> follower(modelPascal->createModule());
        follower->onSampleRateChange({rate, 1.f / rate});
        auto& side = follower->inputs[1];
        side.channels = 1;
        auto follow = [&](int samples, float v) {
            side.setVoltage(v);
            while (samples--) follower->process({rate, 1.f / rate, frame++});
            return follower->outputs[1].getVoltage();
        };
        auto select = [&](int band) {
            auto* config = json_pack("{s:i,s:i,s:i}", "env_mode", 2, "env_band", band, "detector", 2);
            follower->dataFromJson(config);
            json_decref(config);
        };
        select(1);
        REQUIRE_THAT(follow(std::lround(rate * 0.002), 5), Near(10 * std::sqrt(1 - std::exp(-1.)), 0.02f));
        follow(rate / 10, 5);
        REQUIRE_THAT(follow(std::lround(rate * 0.030), 0), Near(10 * std::exp(-0.5), 0.002f));
        select(4);
        REQUIRE(follow(rate, 2.5f) < 0.001f);
        select(2);
        input(16, follow(1, 2.5f));
        run(512);
        REQUIRE_THAT(out[0].getVoltage(), Near(2, 0.001f));
        auto* saved = follower->dataToJson();
        REQUIRE(json_integer_value(json_object_get(saved, "env_band")) == 2);
        REQUIRE(json_integer_value(json_object_get(saved, "detector")) == 2);
        json_decref(saved);
    }
}
