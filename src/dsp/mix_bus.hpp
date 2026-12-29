// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace Basis {

struct MixBus {
    float low[4][2] = {};
    float envelope = 0, attack = 0, release = 0, pole = 0;

    // Clear filter and detector state at the new sample rate in Hz.
    // The envelope time constants are 10 ms on attack and 200 ms on release.
    void prepare(float rate) {
        *this = MixBus{};
        attack = 1 - std::exp(-100.f / rate);
        release = 1 - std::exp(-5.f / rate);
        pole = 1 - std::exp(-2.f * float(M_PI) * 1200.f / rate);
    }

    // One pass only. A strip feeds its immediate neighbors before their
    // balance controls. The effect send always uses the isolated strip.
    float bleed(int strip, int side, float sample, float amount) {
        float& state = low[strip][side];
        state += pole * (sample - state);
        return amount * 0.05f * (sample - state);
    }

    void process(float& l, float& r, float glue, float drive) {
        float peak = std::max(std::abs(l), std::abs(r));
        envelope += (peak > envelope ? attack : release) * (peak - envelope);
        if (glue > 0 && envelope > 5) {
            // Stereo-linked 2:1 above 5 V, blended with unity gain.
            float gain = 1 + glue * (std::sqrt(5 / envelope) - 1);
            l *= gain;
            r *= gain;
        }
        if (drive > 0) {
            // Normalize the soft knee so a 5 V peak stays at 5 V.
            float k = 0.6f * drive;
            float scale = 5 / std::tanh(5 * k);
            l = scale * std::tanh(k * l);
            r = scale * std::tanh(k * r);
        }
    }
};

}  // namespace Basis
