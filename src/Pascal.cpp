// Copyright 2025 Arhythmetic Units
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

#include "plugin.hpp"
#include "dsp/reset_fade.hpp"
#include "dsp/pascal.hpp"
#include "rack_extensions/halo.hpp"
#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>

using namespace rack;

namespace {
constexpr float shapes[] = {0.5f, 0.f, -0.5f};
constexpr float gaps[] = {0.f, 6.f, 12.f};
constexpr float drives[] = {0.f, 2.f, 4.f};
constexpr float times[] = {0.f, 0.001f, 0.01f};

int readChoice(json_t* root, const char* key, const float (&choices)[3]) {
    json_t* field = json_object_get(root, key);
    if (json_is_number(field)) {
        const double value = json_number_value(field);
        for (int i = 0; i < 3; ++i)
            if (std::abs(value - choices[i]) < 1e-6) return i;
    }
    return 0;
}

struct Pascal : rack::Module {
private:
    Basis::DSP::Pascal processor;
    Basis::DSP::ResetFade resetFade;
    bool releaseOldBoost = false;
    // Track input, wet and output power between light updates.
    Basis::DSP::Meter rms[3];
    dsp::ClockDivider lightDivider;
    dsp::ClockDivider controlDivider;
    float maxima[12] = {};
    float currentRate = 44100.f;

public:
    enum ParamIds {
        PARAM_ATTACK,
        PARAM_RELEASE,
        PARAM_RATIO,
        PARAM_THRESHOLD,
        PARAM_MAKEUP,
        PARAM_MIX,
        PARAM_GAIN,
        PARAM_AUTO,
        PARAM_KNEE,
        PARAM_DIRECTION,
        PARAM_MODE,
        PARAM_HP, PARAM_GAP, PARAM_DRIVE, PARAM_TONE,
        PARAM_BANDS, PARAM_LOW, PARAM_MID, PARAM_HIGH,
        NUM_PARAMS
    };

    enum InputIds {
        INPUT_SIGNAL,
        INPUT_SIDE,
        INPUT_THRESHOLD,
        INPUT_RATIO,
        INPUT_GAIN,
        INPUT_MIX,
        INPUT_HP, INPUT_GAP, INPUT_DRIVE, INPUT_TONE,
        INPUT_BANDS, INPUT_LOW, INPUT_MID, INPUT_HIGH,
        NUM_INPUTS
    };

    enum OutputIds {
        OUTPUT_SIGNAL,
        OUTPUT_ENV,
        NUM_OUTPUTS
    };

    enum LightIds {
        ENUMS(LIGHT_THRESHOLD, NUM_HALO_POINTS_ROGAN_P2),
        ENUMS(LIGHT_MAKEUP, NUM_HALO_POINTS_ROGAN_P2),
        ENUMS(LIGHT_GAIN, NUM_HALO_POINTS_ROGAN_P2),
        ENUMS(LIGHT_MIX, NUM_HALO_POINTS_ROGAN_P2),
        ENUMS(LIGHT_BANDS, 8),
        ENUMS(LIGHT_POSITION, 16),
        NUM_LIGHTS
    };

    // Menu choices are shared between the UI and audio threads.
    std::atomic<int> detector{0}, envBand{0}, attackShape{0}, releaseShape{0}, lookAhead{0}, clipping{0}, envMode{1};

    Pascal() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        configParam(PARAM_ATTACK, -1.f, 3.f, std::log10(0.5f), "Attack", " ms", 10.f);
        configParam(PARAM_RELEASE, 0.f, 3.f, std::log10(50.f), "Release", " ms", 10.f);
        configParam(PARAM_RATIO, 2, 10, 4, "Ratio", ":1");
        configParam(PARAM_THRESHOLD, 0.01f, 1, 1, "Threshold", " dB", -10, 20);
        configParam(PARAM_GAIN, 0, Basis::DSP::amplitude(6.f), 1, "Input gain", " dB", -10, 20);
        configParam(PARAM_MAKEUP, 1, Basis::DSP::amplitude(12.f), 1, "Manual makeup", " dB", -10, 20);
        configParam(PARAM_MIX, 0, 1, 1, "Mix", "%", 0, 100);
        configSwitch(PARAM_AUTO, 0, 1, 0, "Makeup", {"Manual", "Auto"});
        configSwitch(PARAM_KNEE, 0, 1, 0, "Knee", {"Hard", "Soft"});
        configSwitch(PARAM_DIRECTION, 0, 1, 0, "Direction", {"Down", "Up"});
        configSwitch(PARAM_MODE, 0, 1, 0, "Mode", {"Compress", "Expand"});
        configInput(INPUT_SIGNAL, "Audio");
        configInput(INPUT_SIDE, "Sidechain");
        configInput(INPUT_THRESHOLD, "Threshold CV (4 dB/V)");
        configInput(INPUT_RATIO, "Ratio CV (0.8/V)");
        configInput(INPUT_GAIN, "Input gain CV (2 dB/V)");
        configInput(INPUT_MIX, "Mix CV (10%/V)");
        configParam(PARAM_HP, 0, 500, 0, "Detector high-pass", " Hz");
        configParam(PARAM_GAP, 0, 12, 0, "Two-way compression (0–6 depth, 6–12 gap in dB)");
        configParam(PARAM_DRIVE, 0, 4, 0, "Wet drive", "×");
        configParam(PARAM_TONE, -6, 6, 0, "Wet tone tilt", " dB");
        configParam(PARAM_BANDS, 0, 1, 0, "Three-band blend", "%", 0, 100);
        configInput(INPUT_HP, "Detector high-pass CV (50 Hz/V)");
        configInput(INPUT_GAP, "Two-way compression CV (1.2/V)");
        configInput(INPUT_DRIVE, "Wet drive CV (0.4×/V)");
        configInput(INPUT_TONE, "Wet tone CV (1.2 dB/V)");
        configInput(INPUT_BANDS, "Three-band blend CV (10%/V)");
        const char* names[] = {"Low", "Mid", "High"};
        for (int i = 0; i < 3; ++i) {
            configParam(PARAM_LOW + i, -12, 12, 0, std::string(names[i]) + " band trim", " dB");
            configInput(INPUT_LOW + i, std::string(names[i]) + " trim CV (2.4 dB/V)");
        }
        configOutput(OUTPUT_SIGNAL, "Audio");
        configOutput(OUTPUT_ENV, "Envelope (select signal in the ENV output menu)");
        configBypass(INPUT_SIGNAL, OUTPUT_SIGNAL);
        lightDivider.setDivision(128);
        controlDivider.setDivision(16);
    }

    void resetState(float sampleRate) {
        resetFade = {};
        releaseOldBoost = false;
        currentRate = sampleRate;
        processor.reset(sampleRate);
        for (auto& meter : rms) meter.reset(sampleRate);
        for (auto& value : maxima) value = 0.f;
        lightDivider.reset();
        controlDivider.reset();
        for (auto& light : lights) light.setBrightness(0.f);
    }

    void onSampleRateChange(const SampleRateChangeEvent& e) override {
        resetState(e.sampleRate);
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        detector = envBand = attackShape = releaseShape = lookAhead = clipping = 0;
        envMode = 1;
        resetState(currentRate);
        if (outputs[OUTPUT_SIGNAL].isConnected())
            resetFade.start(outputs[OUTPUT_SIGNAL].getVoltage() / 5.f);
    }

    void onRandomize(const RandomizeEvent&) override {
        auto draw = [](float lo, float hi) { return lo + random::uniform() * (hi - lo); };
        auto set = [&](int id, float value) {
            if (paramQuantities[id]->randomizeEnabled) params[id].setValue(value);
        };
        // Keep input gain and all menu choices, especially ENV routing and latency.
        // Expansion needs a short release to let the next note through.
        releaseOldBoost = true;
        controlDivider.reset();
        const int style = random::u32() % 3;
        const bool expand = style == 2;
        const bool punch = style == 1;
        set(PARAM_MODE, expand);
        set(PARAM_DIRECTION, 0);
        set(PARAM_AUTO, 0);
        set(PARAM_KNEE, punch ? random::get<bool>() : 1);
        set(PARAM_ATTACK, std::log10(punch ? draw(8, 25) : expand ? draw(12, 45) : draw(1, 6)));
        set(PARAM_RELEASE, std::log10(expand ? draw(2, 8) : punch ? draw(45, 120) : draw(90, 240)));
        set(PARAM_THRESHOLD, Basis::DSP::amplitude(expand ? draw(-34, -22) : draw(-15, -7)));
        set(PARAM_RATIO, punch ? draw(3, 6) : draw(2, 3));
        set(PARAM_MAKEUP, expand ? 1.f : Basis::DSP::amplitude(draw(0, 3)));
        set(PARAM_MIX, draw(0.45f, 0.8f));
        set(PARAM_HP, expand ? 0.f : draw(0, 110));
        set(PARAM_GAP, 0);
        set(PARAM_DRIVE, punch ? draw(0.5f, 1.6f) : 0.f);
        set(PARAM_TONE, draw(-1.5f, 1.5f));
        set(PARAM_BANDS, expand ? 0.f : draw(0.2f, 0.8f));
        for (int i = 0; i < 3; ++i)
            set(PARAM_LOW + i, expand ? 0.f : draw(-2, 2));
    }

    json_t* dataToJson() override {
        const int type = detector.load();
        const int band = envBand.load();
        auto* state = json_pack("{s:i,s:b,s:f,s:f,s:f,s:i}",
            "env_mode", envMode.load(),
            "is_peak_metering", int(type == 1),
            "attack_shape", shapes[attackShape],
            "release_shape", shapes[releaseShape],
            "look_ahead", times[lookAhead],
            "clipping_mode", clipping.load());
        if (type == 2) json_object_set_new(state, "detector", json_integer(type));
        if (band) json_object_set_new(state, "env_band", json_integer(band));
        return state;
    }

    void dataFromJson(json_t* root) override {
        // Older development patches stored these choices in the menu.
        if (json_object_get(root, "compression_gap_db"))
            params[PARAM_GAP].setValue(gaps[readChoice(root, "compression_gap_db", gaps)]);
        if (json_object_get(root, "wet_drive"))
            params[PARAM_DRIVE].setValue(drives[readChoice(root, "wet_drive", drives)]);
        const auto env = json_integer_value(json_object_get(root, "env_mode"));
        envMode = env >= 0 && env <= 2 ? env : 0;
        const auto band = json_integer_value(json_object_get(root, "env_band"));
        envBand = band >= 0 && band <= 4 ? band : 0;
        const auto type = json_integer_value(json_object_get(root, "detector"));
        detector = json_object_get(root, "detector") ? (type >= 0 && type <= 2 ? type : 0)
            : json_is_true(json_object_get(root, "is_peak_metering"));
        attackShape = readChoice(root, "attack_shape", shapes);
        releaseShape = readChoice(root, "release_shape", shapes);
        lookAhead = readChoice(root, "look_ahead", times);
        const auto mode = json_integer_value(json_object_get(root, "clipping_mode"));
        clipping = mode >= 0 && mode <= 2 ? mode : 0;
    }

    void updateControls(float sampleRate) {
        auto& compressor = processor.full;
        auto modulated = [&](int id, float low, float high) {
            const int jack = INPUT_HP + (id - PARAM_HP);
            const float value = clamp(params[id].getValue() + 0.1f * (high - low) * inputs[jack].getVoltage(), low, high);
            const int light = LIGHT_POSITION + (id - PARAM_HP);
            lights[light].setBrightness((value - low) / (high - low));
            lights[light + 8].setBrightness(inputs[jack].isConnected());
            return value;
        };
        compressor.attack = std::pow(10.f, params[PARAM_ATTACK].getValue()) * 0.001f;
        compressor.release = std::pow(10.f, params[PARAM_RELEASE].getValue()) * 0.001f;
        compressor.ratio = clamp(params[PARAM_RATIO].getValue()
            + 0.8f * inputs[INPUT_RATIO].getVoltage(), 2.f, 10.f);
        compressor.thresholdDb = clamp(20.f * std::log10(params[PARAM_THRESHOLD].getValue())
            + 4.f * inputs[INPUT_THRESHOLD].getVoltage(), -40.f, 0.f);
        compressor.expand = params[PARAM_MODE].getValue() >= 0.5f;
        compressor.upward = params[PARAM_DIRECTION].getValue() >= 0.5f;
        compressor.softKnee = params[PARAM_KNEE].getValue() >= 0.5f;
        compressor.gapDb = modulated(PARAM_GAP, 0, 12);
        compressor.makeup = params[PARAM_AUTO].getValue() >= 0.5f
            ? compressor.autoMakeup() : params[PARAM_MAKEUP].getValue();
        const int type = detector.load();
        compressor.peak = type == 1;
        compressor.smooth = type == 2;
        compressor.attackShape = shapes[attackShape];
        compressor.releaseShape = shapes[releaseShape];
        float levels[3];
        for (int i = 0; i < 3; ++i) levels[i] = modulated(PARAM_LOW + i, -12, 12);
        processor.configure(sampleRate, times[lookAhead], modulated(PARAM_HP, 0, 500),
            modulated(PARAM_BANDS, 0, 1), modulated(PARAM_DRIVE, 0, 4),
            modulated(PARAM_TONE, -6, 6), levels);
        // A new long release must not carry a previous upward or Gap boost
        // into the next hit. Leave normal releases and live Gap CV alone.
        if (releaseOldBoost) {
            releaseOldBoost = false;
            if (!compressor.upward && (compressor.expand || compressor.gapDb == 0.f)) {
                auto release = [&](Basis::DSP::Compressor& path) {
                    if (path.envelope() > 1.f) {
                        path.release = 0.001f;
                        releaseOldBoost = true;
                    }
                };
                release(compressor);
                for (auto& band : processor.bands) release(band);
            }
        }
    }

    void process(const ProcessArgs& args) override {
        if (controlDivider.getClock() == 0) updateControls(args.sampleRate);
        controlDivider.process();

        const float signal = inputs[INPUT_SIGNAL].getVoltage();
        float gain = params[PARAM_GAIN].getValue();
        if (inputs[INPUT_GAIN].isConnected())
            gain = std::min(Basis::DSP::amplitude(6.f), gain * Basis::DSP::amplitude(clamp(
                2.f * inputs[INPUT_GAIN].getVoltage(), -60.f, 60.f)));
        // An unpatched key follows the signal before input gain. Both paths
        // use 5 V as unity until the final conversion back to Rack volts.
        const float input = gain * signal / 5.f;
        const float side = inputs[INPUT_SIDE].getNormalVoltage(signal) / 5.f;
        const float wet = processor.process(input, side, args.sampleTime);
        const float mix = clamp(params[PARAM_MIX].getValue()
            + 0.1f * inputs[INPUT_MIX].getVoltage(), 0.f, 1.f);
        float output = mix * wet + (1.f - mix) * processor.full.delayedInput();
        switch (clipping.load()) {
            case 1: output = clamp(output, -1.f, 1.f); break;
            case 2: output = std::tanh(output); break;
        }
        output = resetFade.process(output, args.sampleTime);
        outputs[OUTPUT_SIGNAL].setVoltage(output * 5.f);
        const int band = envBand.load();
        const auto& source = band < 2 ? processor.full : processor.bands[band - 2];
        float env = band ? source.envelope() : processor.envelope;
        switch (envMode.load()) {
            case 1: env = band ? source.gainChange() : processor.gainChange; break;
            case 2: env = std::min(1.f, source.detectorLevel()); break;
        }
        outputs[OUTPUT_ENV].setVoltage(env * 10.f);

        // Capture short hits between display updates. The level meters store power.
        const float levels[] = {processor.gainChange, rms[0].process(input),
            rms[1].process(wet), rms[2].process(output)};
        for (int j = 0; j < 4; ++j) maxima[j] = std::max(maxima[j], levels[j]);
        for (int i = 0; i < 4; ++i) {
            const auto& path = i == 0 ? processor.full : processor.bands[i - 1];
            const int index = 4 + 2 * i + (path.envelope() > 1.f);
            maxima[index] = std::max(maxima[index], path.gainChange());
        }
        if (lightDivider.process()) {
            const float dt = args.sampleTime * lightDivider.getDivision();
            const int rings[] = {LIGHT_THRESHOLD, LIGHT_GAIN, LIGHT_MAKEUP, LIGHT_MIX};
            for (unsigned i = 0; i < NUM_HALO_POINTS_ROGAN_P2; ++i) {
                const float level = float(i + 1) / NUM_HALO_POINTS_ROGAN_P2;
                lights[LIGHT_THRESHOLD + i].setSmoothBrightness(maxima[0] >= level, dt);
                for (int j = 1; j < 4; ++j)
                    lights[rings[j] + i].setSmoothBrightness(maxima[j] >= level * level, dt);
            }
            for (int i = 0; i < 8; ++i)
                lights[LIGHT_BANDS + i].setBrightnessSmooth(maxima[4 + i], dt, 18.f);
            for (auto& value : maxima) value = 0.f;
        }
    }
};

struct PascalWidget : rack::ModuleWidget {
    explicit PascalWidget(Pascal* module) {
        setModule(module);
        using Basis::Layout;
        setPanel(new Basis::Panel(300));
        for (float x : {7.5f, 292.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));

        const int knobs[] = {Pascal::PARAM_THRESHOLD, Pascal::PARAM_MAKEUP,
                             Pascal::PARAM_GAIN, Pascal::PARAM_MIX};
        const int rings[] = {Pascal::LIGHT_THRESHOLD, Pascal::LIGHT_MAKEUP,
                             Pascal::LIGHT_GAIN, Pascal::LIGHT_MIX};
        const int switches[] = {Pascal::PARAM_AUTO, Pascal::PARAM_KNEE,
                                Pascal::PARAM_DIRECTION, Pascal::PARAM_MODE};
        const int cv[] = {Pascal::INPUT_THRESHOLD, Pascal::INPUT_RATIO,
                          Pascal::INPUT_GAIN, Pascal::INPUT_MIX};
        for (int i = 0; i < 4; ++i) {
            addInput(createInputCentered<ThemedPJ301MPort>(Layout::cv(i), module, cv[i]));
            const auto center = Layout::mainKnob(i);
            addParam(createParamCentered<Basis::Dial<40>>(center, module, knobs[i]));
            addParam(createParamCentered<CKSS>(Layout::toggle(i), module, switches[i]));
            for (unsigned j = 0; j < NUM_HALO_POINTS_ROGAN_P2; ++j) {
                const auto pos = halo_point_rogan_p2(center.x - 28, center.y - 28, j);
                const int id = rings[i] + j;
                if (i == 0 || j < 9) addChild(createLightCentered<Basis::SignalLight>(pos, module, id));
                else if (j < 14) addChild(createLightCentered<Basis::RingLight<YellowLight>>(pos, module, id));
                else addChild(createLightCentered<Basis::RingLight<RedLight>>(pos, module, id));
            }
        }
        for (int i = 0; i < 8; ++i) {
            addInput(createInputCentered<ThemedPJ301MPort>(Layout::extraCv(i), module, Pascal::INPUT_HP + i));
            const auto pos = Layout::extraKnob(i);
            if (i < 4)
                addParam(createParamCentered<Basis::Dial<40>>(pos, module, Pascal::PARAM_HP + i));
            else
                addParam(createParamCentered<Basis::Dial<30>>(pos, module, Pascal::PARAM_HP + i));
        }
        addChild(new Basis::PascalDisplay(module ? &module->lights[Pascal::LIGHT_BANDS] : nullptr,
                                          module ? &module->lights[Pascal::LIGHT_POSITION] : nullptr));
        const int small[] = {Pascal::PARAM_ATTACK, Pascal::PARAM_RELEASE, Pascal::PARAM_RATIO};
        for (int i = 0; i < 3; ++i)
            addParam(createParamCentered<Basis::Dial<32>>(Layout::smallKnob(i), module, small[i]));

        addInput(createInputCentered<ThemedPJ301MPort>(Layout::port(0), module, Pascal::INPUT_SIGNAL));
        addInput(createInputCentered<ThemedPJ301MPort>(Layout::port(1), module, Pascal::INPUT_SIDE));
        addOutput(createOutputCentered<ThemedPJ301MPort>(Layout::port(2), module, Pascal::OUTPUT_ENV));
        addOutput(createOutputCentered<ThemedPJ301MPort>(Layout::port(3), module, Pascal::OUTPUT_SIGNAL));
    }

    void appendContextMenu(Menu* menu) override {
        auto* m = getModule<Pascal>();
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem("Detector", {"RMS", "Peak", "Smooth (2 ms rise, 30 ms fall)"},
            [m] { return m->detector.load(); }, [m](int i) { m->detector = i; }));
        menu->addChild(createIndexSubmenuItem("Attack shape", {"Logarithmic", "Linear", "Exponential"},
            [m] { return m->attackShape.load(); },
            [m](int i) { m->attackShape = i; }));
        menu->addChild(createIndexSubmenuItem("Release shape", {"Logarithmic", "Linear", "Exponential"},
            [m] { return m->releaseShape.load(); }, [m](int i) { m->releaseShape = i; }));
        menu->addChild(createIndexSubmenuItem("ENV output", {"Gain (10 V at unity)", "Gain change", "Detector"},
            [m] { return m->envMode.load(); }, [m](int i) { m->envMode = i; }));
        menu->addChild(createIndexSubmenuItem("ENV source", {"Follow Bands", "Full", "Low", "Mid", "High"},
            [m] { return m->envBand.load(); }, [m](int i) { m->envBand = i; }));
        menu->addChild(createIndexSubmenuItem("Look-ahead", {"Off", "1 ms", "10 ms"},
            [m] { return m->lookAhead.load(); }, [m](int i) { m->lookAhead = i; }));
        menu->addChild(createIndexSubmenuItem("Output clipping", {"None", "Hard", "Soft"},
            [m] { return m->clipping.load(); }, [m](int i) { m->clipping = i; }));
    }
};

}  // namespace

Model* modelPascal = createModel<Pascal, PascalWidget>("Pascal");
