// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <rack.hpp>

#include <algorithm>
#include <cmath>

namespace Basis {
namespace DSP {

struct Henry {
    using Frame = rack::simd::float_4;
    static constexpr int oversample = 4;
    // Two cascaded 1 ms poles smooth knob steps and CV without portamento on A.
    // Double precision prevents the glide from stalling audibly short of the target.
    double first = 0, ratio = 0;
    float pull = 0;
    float tune(float dt, float target, bool pulling) {
        const double k = dt / (.001 + dt);
        if (!ratio) {
            first = ratio = target;
            pull = pulling;
        }
        first += k * (target - first);
        ratio += k * (first - ratio);
        pull += k * (float(pulling) - pull);
        if (std::abs(pull - float(pulling)) < .00001f) pull = pulling;
        return float(ratio);
    }

    struct Shape {
        float bias, gain, norm, edge, width, response;
    };

    struct Core {
        double phase = 0;
        float memory = 0, field = 0;
        float slow = 0, dark = 0;
        bool high = false;

        void sync(float voltage) {
            if (!high && voltage >= 1.f) {
                high = true;
                phase = 0;
            }
            if (voltage <= 0.1f) high = false;
        }

        float tick(double step, float modulation, const Shape& shape, float damp) {
            const float sine = std::sin(float(6.28318530718 * phase) + modulation);
            phase += step;
            if (phase >= 1.) phase -= 1.;

            // Opposite bias shifts the switching point of each winding. The
            // moving dead band holds magnetization until the field reverses.
            const float x = sine + shape.bias * (1.f - sine * sine);
            memory = rack::clamp(memory, x - shape.width, x + shape.width);
            const float u = memory / (1.f - shape.width);
            const float core = shape.norm * u / std::sqrt(1.f + shape.gain * u * u);
            field += shape.response * (core - field);

            // Induction emphasizes changes of magnetization. Reference the
            // lag to the winding period so the pulse follows the played note.
            const float speed = float(step) * 38.f;
            slow += speed / (1.f + speed) * (core - slow);
            const float pulse = 4.5f * (core - slow);
            const float bright = pulse / std::sqrt(1.f + pulse * pulse);
            const float tone = core + shape.edge * (bright - core);
            dark += shape.response * (tone - dark);
            return tone + damp * (dark - tone);
        }
    } a, b;

    rack::dsp::Decimator<oversample, 12, Frame> filter;
    Frame dc = 0.f;

    void reset() {
        a = b = {};
        first = ratio = pull = 0;
        filter.reset();
        dc = 0.f;
    }

    // dt covers one host sample in seconds. Divide each winding's phase
    // advance across the substeps. Output lanes are A, B, Field and Main in volts.
    Frame process(float dt, float hzA, float hzB, float couple, float bias,
                  float drive, float edge, float memory, float damp, float ring,
                  bool external = false, float carrier = 0.f) {
        const double da = hzA * double(dt) / oversample;
        const double db = hzB * double(dt) / oversample;
        // Sharp reversals and strong feedback need more spectral headroom.
        // Each uncoupled winding must remain independent of its neighbor's pitch.
        const float depth = std::abs(couple);
        const float fastest = std::max(hzA, hzB);
        const float richness = .45f * depth + .25f * drive + .2f * memory + .1f * edge;
        auto taper = [&](float hz) {
            const float x = rack::clamp((hz * dt * (.8f + richness) - .04f) / .14f, 0.f, 1.f);
            return x * x * (3.f - 2.f * x);
        };
        auto shape = [&](float hz, float offset) {
            const float soften = taper(hz + depth * (fastest - hz));
            const float gain = 24.f * drive * drive * (1.f - .94f * soften);
            const float lag = .000025f + damp * damp * std::min(.0015f, .22f / std::max(1.f, hz));
            return Shape{
                .85f * offset * (1.f - .6f * soften),
                gain, std::sqrt(1.f + gain),
                edge * (1.f - .65f * soften),
                .72f * memory * (1.f - .75f * soften),
                dt / (dt + oversample * lag)
            };
        };
        const Shape shapeA = shape(hzA, bias);
        const Shape shapeB = shape(hzB, -bias);
        const float feedback = 3.f * couple / (1.f + 6.f * taper(fastest) * depth);
        // Symmetric phase pulling trades instantaneous frequency between carriers.
        // Positive coupling attracts near unison, negative favors opposite phases.
        const double strength = .12 * pull * couple * std::min(da, db);
        const double ceiling = .4 / oversample;
        Frame frames[oversample];
        for (int i = 0; i < oversample; ++i) {
            // Both windings read the previous fields, independent of evaluation order.
            const float ma = feedback * b.field;
            const float mb = feedback * a.field;
            double shift = 0;
            if (strength != 0.) {
                shift = strength * std::sin(6.28318530718 * (b.phase - a.phase));
                shift = std::max(db - ceiling, std::min(ceiling - da, shift));
            }
            // Preserve the played pitch when two heavily damped signals multiply.
            const float root = std::sin(float(6.28318530718 * a.phase));
            const float x = a.tick(da + shift, ma, shapeA, damp);
            const float y = b.tick(db - shift, mb, shapeB, damp);
            // Multiply before decimation to filter the new sidebands. Keep A
            // audible in the blend so opposed phases cannot null the whole voice.
            const float body = .68f * x + .32f * y;
            const float product = x * (external ? carrier : y);
            const float mix = body + ring * (1.35f * product - .8f * body)
                            + .24f * ring * damp * damp * root;
            const float main = (1.55f + .6f * edge + .45f * damp) * mix /
                               std::sqrt(1.f + 2.5f * mix * mix);
            frames[i] = Frame(x, y, .5f * (a.field + b.field), main);
        }
        // Asymmetric phase modulation and hysteresis can both introduce DC.
        Frame audio = filter.process(frames);
        dc += (audio - dc) * (dt * 31.41593f);
        audio -= dc;
        // Allow 4.5 V of clean swing, then round off asymmetric peaks below 6 V.
        const Frame excess = rack::simd::fmax(rack::simd::abs(audio) - .9f, 0.f);
        return audio * (5.f / (1.f + excess * excess / (.27f + 1.2f * excess)));
    }
};

} // namespace DSP
} // namespace Basis
