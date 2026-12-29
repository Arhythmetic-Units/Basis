// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>

namespace Basis {
namespace DSP {

// Initialize clears the delay lines immediately. Bridge the last output
// voltage to the new signal over 2 ms without replaying buffered audio.
struct ResetFade {
    float from = 0.f;
    float remaining = 0.f;

    void start(float voltage) {
        from = voltage;
        remaining = 1.f;
    }

    float process(float voltage, float dt) {
        if (remaining <= 0.f) return voltage;
        const float weight = remaining * remaining * (3.f - 2.f * remaining);
        remaining = std::max(0.f, remaining - 500.f * dt);
        return voltage + weight * (from - voltage);
    }
};

} // namespace DSP
} // namespace Basis
