// Copyright 2020 Christian Kauten, 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "dsp/reset_fade.hpp"
#include "dsp/mix_bus.hpp"
#include "rack_extensions/kirchhoff.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

using namespace rack;

struct Kirchhoff : Module {
    enum ParamIds {
        ENUMS(PAN, 4), ENUMS(SEND, 4), ENUMS(WIDTH, 4), ENUMS(LEVEL, 4),
        ENUMS(SOLO, 4), ENUMS(MUTE, 4), MASTER, RETURN, DRIVE, CROSSTALK, GLUE, PARAMS
    };
    enum InputIds {
        ENUMS(LEFT, 4), ENUMS(RIGHT, 4), ENUMS(LEVEL_CV, 4), ENUMS(PAN_CV, 4),
        ENUMS(SEND_CV, 4), ENUMS(WIDTH_CV, 4), RETURN_L, RETURN_R = 28, DRIVE_CV, CROSSTALK_CV, GLUE_CV, INPUTS
    };
    enum OutputIds { SEND_L, SEND_R = 4, MAIN_L = 8, MAIN_R, OUTPUTS };
    enum LightIds { ENUMS(SOLO_LED, 4), ENUMS(MUTE_LED, 4), ENUMS(PEAK, 6),
        ENUMS(HOLD, 6), ENUMS(POSITION, 16), ENUMS(BUS_POS, 3), CORRELATION, LIGHTS };

    struct Strip {
        std::vector<float> delay;
        int head = 0;
        float gain = 0, sendGain = 0, pan = 0, width = 0, send = 0;

        float previousWidth = 0, fade = 0;

        float tap(float samples) const {
            const int whole = int(samples);
            int a = head - whole;
            const int size = int(delay.size());
            if (a < 0) a += size;
            const int b = a ? a - 1 : size - 1;
            return delay[a] + (samples - whole) * (delay[b] - delay[a]);
        }

        float widen(float right, float range, float dt) {
            delay[head] = right;
            float value = tap(width * range);
            if (fade > 0.f) {
                value += fade * (tap(previousWidth * range) - value);
                fade = std::max(0.f, fade - dt * 125.f);
            }
            if (++head == int(delay.size())) head = 0;
            return value;
        }
    } strips[4];

    std::atomic<int> preFaderMask{0};
    std::atomic<bool> equalPower{false};
    float master = 1, wet = 1, widthSamples = 0;
    bool first = true, switchTaps = false;
    Basis::DSP::ResetFade resetFade[2];
    float peaks[6] = {};
    float held[6] = {}, remaining[6] = {};
    float ll = 0, rr = 0, lr = 0, average = 0;
    float drive = 0, crosstalk = 0, glue = 0;
    Basis::MixBus bus;
    dsp::ClockDivider meterClock;

    const float boost = std::pow(10.f, 6.f / 20.f);

    Kirchhoff() {
        config(PARAMS, INPUTS, OUTPUTS, LIGHTS);
        for (int i = 0; i < 4; ++i) {
            const auto ch = "Channel " + std::to_string(i + 1) + " ";
            configParam(PAN + i, -1, 1, 0, ch + "pan", "%", 0, 100);
            configParam(SEND + i, 0, 1, 0, ch + "send", " dB", -10, 20);
            configParam(WIDTH + i, 0, 1, 0, ch + "width", " ms", 0, 40);
            configParam(LEVEL + i, 0, boost, 1, ch + "level", " dB", -10, 20);
            configSwitch(SOLO + i, 0, 1, 0, ch + "solo", {"Off", "On"});
            configSwitch(MUTE + i, 0, 1, 0, ch + "mute", {"Off", "On"});
            configInput(LEFT + i, ch + "left / mono");
            configInput(RIGHT + i, ch + "right");
            configInput(PAN_CV + i, ch + "pan CV (±10 V)");
            configInput(LEVEL_CV + i, ch + "level CV (0–10 V)");
            configInput(SEND_CV + i, ch + "send CV (0–10 V)");
            configInput(WIDTH_CV + i, ch + "width CV (0–10 V)");
        }
        configParam(MASTER, 0, boost, 1, "Master level", " dB", -10, 20);
        configParam(RETURN, 0, 1, 1, "Return level", " dB", -10, 20);
        const char* names[] = {"Drive", "Crosstalk", "Glue"};
        for (int i = 0; i < 3; ++i) {
            configParam(DRIVE + i, 0, 1, 0, names[i], "%", 0, 100);
            configInput(DRIVE_CV + i, std::string(names[i]) + " CV (10%/V)");
        }
        configInput(RETURN_L, "Return left / mono");
        configInput(RETURN_R, "Return right");
        configOutput(SEND_L, "Send left");
        configOutput(SEND_R, "Send right");
        configOutput(MAIN_L, "Main left");
        configOutput(MAIN_R, "Main right");
        meterClock.setDivision(64);
        prepare(44100);
    }

    void prepare(float rate) {
        widthSamples = rate * 0.04f;
        for (auto& s : strips) {
            s.delay.assign(int(widthSamples) + 2, 0.f);
            s.head = 0;
            s.fade = 0;
        }
        first = true;
        switchTaps = false;
        for (auto& fade : resetFade) fade = {};
        bus.prepare(rate);
        average = 1 - std::exp(-5.f / rate);
        ll = rr = lr = 0;
        meterClock.reset();
        for (auto& light : lights) light.setBrightness(0.f);
        lights[CORRELATION].setBrightness(0.5f);
        for (int i = 0; i < 4; ++i)
            lights[POSITION + PAN + i].setBrightness(0.5f);
        for (int i = 0; i < 6; ++i)
            peaks[i] = held[i] = remaining[i] = 0;
    }

    void onSampleRateChange(const SampleRateChangeEvent& e) override { prepare(e.sampleRate); }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        preFaderMask = 0;
        equalPower = false;
        prepare(widthSamples / 0.04f);
        for (int i = 0; i < 2; ++i)
            if (outputs[MAIN_L + i].isConnected())
                resetFade[i].start(outputs[MAIN_L + i].getVoltage());
    }

    void onRandomize(const RandomizeEvent&) override {
        auto draw = [](float lo, float hi) { return lo + random::uniform() * (hi - lo); };
        auto set = [&](int id, float value) {
            if (paramQuantities[id]->randomizeEnabled) params[id].setValue(value);
        };
        // Preserve the mix levels, effects routing and audition state. Place
        // each pair on opposite sides and leave existing stereo timing alone.
        for (int i = 0; i < 4; i += 2) {
            float pan = draw(0.12f, 0.65f) * (random::get<bool>() ? 1.f : -1.f);
            set(PAN + i, pan);
            set(PAN + i + 1, -pan);
            for (int j = i; j < i + 2; ++j)
                if (!inputs[RIGHT + j].isConnected())
                    set(WIDTH + j, random::get<bool>() ? draw(0.05f, 0.25f) : 0.f);
        }
        switchTaps = true;
        set(DRIVE, draw(0, 0.35f));
        set(CROSSTALK, draw(0, 0.3f));
        set(GLUE, draw(0.1f, 0.65f));
    }

    json_t* dataToJson() override {
        return json_pack("{s:i,s:b}", "pre_fader", preFaderMask.load(),
            "equal_power", int(equalPower.load()));
    }

    // Old patches stored button states separately from momentary parameters.
    void dataFromJson(json_t* root) override {
        switchTaps = true;
        const auto mask = json_integer_value(json_object_get(root, "pre_fader"));
        preFaderMask = mask >= 0 && mask <= 15 ? mask : 0;
        equalPower = json_is_true(json_object_get(root, "equal_power"));
        for (int id : {SOLO, MUTE}) {
            auto* states = json_object_get(root, id == SOLO ? "solo" : "mute");
            for (int i = 0; i < 4; ++i)
                if (json_is_array(states))
                    params[id + i].setValue(json_is_true(json_array_get(states, i)));
        }
    }

    float scaled(int param, int cv) {
        return params[param].getValue() * clamp(inputs[cv].getNormalVoltage(10.f) * 0.1f, 0.f, 1.f);
    }

    void process(const ProcessArgs& args) override {
        bool solo[4], mute[4], anySolo = false;
        for (int i = 0; i < 4; ++i) {
            solo[i] = params[SOLO + i].getValue() > 0.5f;
            mute[i] = params[MUTE + i].getValue() > 0.5f;
            anySolo |= solo[i];
        }
        // Slew a full-scale move over 5 ms, starting at saved levels on load.
        auto slew = [&](float& value, float target, float range) {
            float step = range * 200.f * args.sampleTime;
            value = first ? target : clamp(target, value - step, value + step);
        };
        auto modulate = [&](float& value, int i) {
            slew(value, clamp(params[DRIVE + i].getValue() + 0.1f * inputs[DRIVE_CV + i].getVoltage(), 0.f, 1.f), 1);
        };
        modulate(drive, 0);
        modulate(crosstalk, 1);
        modulate(glue, 2);
        float leak[6][2] = {}; // Silent boundaries outside strips 1 and 4.
        const int pre = preFaderMask.load();
        const bool power = equalPower.load();
        float left = 0, right = 0, sendL = 0, sendR = 0;
        for (int i = 0; i < 4; ++i) {
            auto& s = strips[i];
            bool audible = !mute[i] && (!anySolo || solo[i]);
            float cv = clamp(inputs[LEVEL_CV + i].getNormalVoltage(10.f) * 0.1f, 0.f, 1.f);
            float level = params[LEVEL + i].getValue() * (power ? std::sqrt(cv) : cv);
            slew(s.gain, audible ? level : 0.f, 2);
            // Slew the send tap separately so switching routing cannot step the signal.
            slew(s.sendGain, audible ? ((pre & (1 << i)) ? 1.f : level) : 0.f, 2);
            slew(s.pan, clamp(params[PAN + i].getValue() + inputs[PAN_CV + i].getVoltage() * 0.1f, -1.f, 1.f), 2);
            const float width = scaled(WIDTH + i, WIDTH_CV + i);
            // Discrete recalls crossfade fixed taps over 8 ms. Keep the
            // moving tap for intentional pitch bends from the knob and CV.
            if (switchTaps && !first && width != s.width) {
                s.previousWidth = s.width;
                s.width = width;
                s.fade = 1.f;
            } else {
                slew(s.width, width, 1);
            }
            slew(s.send, scaled(SEND + i, SEND_CV + i), 1);

            float l = inputs[LEFT + i].getVoltageSum();
            float r = inputs[RIGHT + i].isConnected() ? inputs[RIGHT + i].getVoltageSum() : l;
            r = s.widen(r, widthSamples, args.sampleTime);
            leak[i + 1][0] = bus.bleed(i, 0, l * s.gain, crosstalk);
            leak[i + 1][1] = bus.bleed(i, 1, r * s.gain, crosstalk);
            l *= 1.f - std::max(s.pan, 0.f);
            r *= 1.f + std::min(s.pan, 0.f);
            sendL += l * s.sendGain * s.send;
            sendR += r * s.sendGain * s.send;
            l *= s.gain;
            r *= s.gain;
            peaks[i] = std::max(peaks[i], std::max(std::abs(l), std::abs(r)));
            left += l;
            right += r;
        }
        if (crosstalk > 0) {
            for (int i = 0; i < 4; ++i) {
                const auto& s = strips[i];
                left += (leak[i][0] + leak[i+2][0]) * s.gain * (1 - std::max(s.pan, 0.f));
                right += (leak[i][1] + leak[i+2][1]) * s.gain * (1 + std::min(s.pan, 0.f));
            }
        }
        outputs[SEND_L].setVoltage(sendL);
        outputs[SEND_R].setVoltage(sendR);
        slew(wet, params[RETURN].getValue(), 1);
        slew(master, params[MASTER].getValue(), 2);
        const float ret = inputs[RETURN_L].getVoltageSum();
        left += wet * ret;
        right += wet * (inputs[RETURN_R].isConnected() ? inputs[RETURN_R].getVoltageSum() : ret);
        bus.process(left, right, glue, drive);
        left = resetFade[0].process(left * master, args.sampleTime);
        right = resetFade[1].process(right * master, args.sampleTime);
        switchTaps = false;
        ll += average * (left * left - ll);
        rr += average * (right * right - rr);
        lr += average * (left * right - lr);
        outputs[MAIN_L].setVoltage(left);
        outputs[MAIN_R].setVoltage(right);
        first = false;
        peaks[4] = std::max(peaks[4], std::abs(left));
        peaks[5] = std::max(peaks[5], std::abs(right));
        if (meterClock.process()) {
            for (int i = 0; i < 4; ++i) {
                const auto& s = strips[i];
                lights[POSITION + PAN + i].setBrightness((s.pan + 1) * 0.5f);
                lights[POSITION + SEND + i].setBrightness(s.send);
                lights[POSITION + WIDTH + i].setBrightness(s.width);
                lights[POSITION + LEVEL + i].setBrightness(s.gain / boost);
                lights[SOLO_LED + i].setBrightness(solo[i]);
                lights[MUTE_LED + i].setBrightness(mute[i]);
            }
            lights[BUS_POS].setBrightness(drive);
            lights[BUS_POS + 1].setBrightness(crosstalk);
            lights[BUS_POS + 2].setBrightness(glue);
            float norm = std::sqrt(ll * rr);
            lights[CORRELATION].setBrightness(norm > 1e-8f ? 0.5f + 0.5f * clamp(lr / norm, -1.f, 1.f) : 0.5f);
            const float elapsed = args.sampleTime * meterClock.getDivision();
            for (int i = 0; i < 6; ++i) {
                if (peaks[i] >= held[i] || remaining[i] <= 0) {
                    held[i] = peaks[i];
                    remaining[i] = 1.f;
                }
                remaining[i] -= elapsed;
                lights[HOLD + i].setBrightness(held[i] / 5.f);
                lights[PEAK + i].setBrightnessSmooth(peaks[i] / 5.f, elapsed, 8.f);
                peaks[i] = 0;
            }
        }
    }
};

struct KirchhoffWidget : ModuleWidget {
    template<int Size>
    Basis::MixDial<Size>* makeDial(Kirchhoff* m, Vec pos, int param, int cv, int led, NVGcolor color) {
        auto* knob = createParamCentered<Basis::MixDial<Size>>(pos, m, param);
        knob->color = color;
        if (m) {
            knob->position = &m->lights[led];
            knob->cv = &m->inputs[cv];
        }
        return knob;
    }

    explicit KirchhoffWidget(Kirchhoff* module) {
        using K = Basis::Kirchhoff;
        setModule(module);
        setPanel(new Basis::ThemedPanel<K>(465));
        for (float x : {7.5f, 457.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));

        auto light = [&](int id) { return module ? &module->lights[id] : nullptr; };
        auto meter = [&](float x, int index) {
            addChild(new Basis::PeakMeter({x, 222}, light(Kirchhoff::PEAK + index), light(Kirchhoff::HOLD + index)));
        };
        auto* display = new Basis::BusDisplay;
        display->box = Rect(K::bus - 32, 45, 64, 212);
        display->peaks = light(Kirchhoff::PEAK);
        display->correlation = light(Kirchhoff::CORRELATION);
        addChild(display);
        auto dial = [&](Vec pos, int param, int cv, int led, bool large, NVGcolor color) {
            if (large) addParam(makeDial<40>(module, pos, param, cv, led, color));
            else addParam(makeDial<24>(module, pos, param, cv, led, color));
        };
        const Vec ports[] = {{K::bus - 17, 301}, {K::bus + 17, 301}, {K::bus, 343}};
        const float heights[] = {77, 144, 199};
        for (int i = 0; i < 3; ++i) {
            dial({K::bus, heights[i]}, Kirchhoff::DRIVE + i, Kirchhoff::DRIVE_CV + i,
                Kirchhoff::BUS_POS + i, i == 0, Basis::cyan());
            addInput(createInputCentered<ThemedPJ301MPort>(ports[i], module, Kirchhoff::DRIVE_CV + i));
        }
        for (int i = 0; i < 4; ++i) {
            const float x = K::center(i);
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 0, 48), module, Kirchhoff::LEFT + i));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 1, 48), module, Kirchhoff::RIGHT + i));
            auto stripDial = [&](Vec pos, int param, int cv, bool large) {
                dial(pos, param + i, cv + i, Kirchhoff::POSITION + param + i, large,
                    large ? Basis::stripColor(i) : Basis::cyan());
            };
            stripDial({x, 91}, Kirchhoff::PAN, Kirchhoff::PAN_CV, true);
            stripDial(K::pair(i, 0, 144), Kirchhoff::WIDTH, Kirchhoff::WIDTH_CV, false);
            stripDial(K::pair(i, 1, 144), Kirchhoff::SEND, Kirchhoff::SEND_CV, false);
            auto* fader = createParamCentered<Basis::MixFader>(K::fader(i), module, Kirchhoff::LEVEL + i);
            fader->position = light(Kirchhoff::POSITION + Kirchhoff::LEVEL + i);
            fader->color = Basis::stripColor(i);
            addParam(fader);
            meter(x + 5, i);
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<YellowLight>>>(
                {x + 23, 202}, module, Kirchhoff::SOLO + i, Kirchhoff::SOLO_LED + i));
            addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<RedLight>>>(
                {x + 23, 245}, module, Kirchhoff::MUTE + i, Kirchhoff::MUTE_LED + i));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 0, 301), module, Kirchhoff::PAN_CV + i));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 1, 301), module, Kirchhoff::LEVEL_CV + i));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 0, 343), module, Kirchhoff::WIDTH_CV + i));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(i, 1, 343), module, Kirchhoff::SEND_CV + i));
        }
        for (int side = 0; side < 2; ++side) {
            addOutput(createOutputCentered<ThemedPJ301MPort>(K::pair(4, side, 48), module, side ? Kirchhoff::SEND_R : Kirchhoff::SEND_L));
            addInput(createInputCentered<ThemedPJ301MPort>(K::pair(4, side, 99), module, side ? Kirchhoff::RETURN_R : Kirchhoff::RETURN_L));
            addOutput(createOutputCentered<ThemedPJ301MPort>(K::pair(4, side, 328), module, side ? Kirchhoff::MAIN_R : Kirchhoff::MAIN_L));
            meter(K::center(4) + 12 + side * 12, 4 + side);
        }
        addParam(createParamCentered<Basis::Dial<24>>({K::center(4), 144}, module, Kirchhoff::RETURN));
        addParam(createParamCentered<Basis::MixFader>(K::fader(4), module, Kirchhoff::MASTER));
    }

    void appendContextMenu(Menu* menu) override {
        auto* m = getModule<Kirchhoff>();
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem("Level CV response", {"Linear", "Equal power"},
            [m] { return int(m->equalPower.load()); }, [m](int i) { m->equalPower = i != 0; }));
        menu->addChild(createMenuLabel("Pre-fader sends"));
        for (int i = 0; i < 4; ++i) {
            const int bit = 1 << i;
            menu->addChild(createCheckMenuItem("Channel " + std::to_string(i + 1), "",
                [m, bit] { return (m->preFaderMask.load() & bit) != 0; },
                [m, bit] { m->preFaderMask.fetch_xor(bit); }));
        }
    }
};

Model* modelKirchhoff = createModel<Kirchhoff, KirchhoffWidget>("Kirchhoff");
