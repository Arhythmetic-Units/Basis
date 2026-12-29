// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "compressor.hpp"

#include <algorithm>
#include <cmath>

namespace Basis {
namespace DSP {

// Trapezoidal one-pole low-pass. Subtract its output to get the
// complementary high-pass without adding delay to the summed path.
struct Pole {
    float state = 0.f;
    float coefficient = 0.f;

    void tune(float hz, float rate) {
        const float g = std::tan(3.14159265f * std::min(0.45f, hz / rate));
        coefficient = g / (1.f + g);
    }

    float low(float input) {
        const float delta = coefficient * (input - state);
        const float output = state + delta;
        state = output + delta;
        return output;
    }
};

struct Split {
    Pole bass, treble;

    void reset(float rate) {
        bass = treble = {};
        bass.tune(150.f, rate);
        treble.tune(2500.f, rate);
    }

    void process(float input, float (&out)[3]) {
        out[0] = bass.low(input);
        const float rest = input - out[0];
        out[1] = treble.low(rest);
        out[2] = rest - out[1];
    }
};

struct Pascal {
    Compressor full, bands[3];
    Split audioSplit, keySplit;
    Pole key, tone, keyTuning;
    float keyBlend = 0.f, blend = 0.f, drive = 0.f;
    float trim[3] = {1.f, 1.f, 1.f};
    float bassGain = 1.f, trebleGain = 1.f;
    float gainChange = 0.f, envelope = 1.f;

    void reset(float rate) {
        full.reset(rate);
        for (auto& band : bands) band.reset(rate);
        audioSplit.reset(rate);
        keySplit.reset(rate);
        key = tone = {};
        tone.tune(1000.f, rate);
        keyBlend = blend = drive = gainChange = 0.f;
        for (auto& value : trim) value = 1.f;
        bassGain = trebleGain = envelope = 1.f;
    }

    // Rate and key high-pass cutoff are in Hz, delay in seconds, tilt and
    // band trims in dB. Copy settings only so each band keeps its own history.
    void configure(float rate, float delay, float hp, float amount, float saturation,
                   float tilt, const float (&levels)[3]) {
        full.setLookAhead(delay, rate);
        for (auto& band : bands) {
            static_cast<CompressorSettings&>(band) = full;
            band.setLookAhead(delay, rate);
        }
        keyTuning.tune(std::max(20.f, hp), rate);
        keyTarget = std::min(1.f, hp / 20.f);
        blendTarget = amount;
        driveTarget = saturation;
        bassTarget = amplitude(-tilt);
        trebleTarget = amplitude(tilt);
        for (int i = 0; i < 3; ++i) trimTarget[i] = amplitude(levels[i]);
    }

    float process(float input, float side, float dt) {
        const float speed = std::min(1.f, dt * 500.f);
        auto smooth = [speed](float& value, float target) {
            value += speed * (target - value);
            if (std::abs(target - value) < 0.00002f * std::max(1.f, target)) value = target;
        };
        key.coefficient += speed * (keyTuning.coefficient - key.coefficient);
        smooth(keyBlend, keyTarget);
        smooth(blend, blendTarget);
        smooth(drive, driveTarget);
        smooth(bassGain, bassTarget);
        smooth(trebleGain, trebleTarget);
        side -= keyBlend * key.low(side);
        float wet = full.process(input, side, dt);
        float audio[3], detector[3];
        audioSplit.process(input, audio);
        keySplit.process(side, detector);
        // Keep the parallel envelopes and delay taps running across CV fades.
        float sum = 0.f;
        float peakChange = 0.f, gainSum = 0.f;
        for (int i = 0; i < 3; ++i) {
            smooth(trim[i], trimTarget[i]);
            sum += trim[i] * bands[i].process(audio[i], detector[i], dt);
            peakChange = std::max(peakChange, bands[i].gainChange());
            gainSum += bands[i].envelope();
        }
        wet += blend * (sum - wet);
        gainChange = full.gainChange() + blend * (peakChange - full.gainChange());
        envelope = full.envelope() + blend * (gainSum / 3.f - full.envelope());

        // Normalize saturation at 2.5 V, then tilt around 1 kHz.
        if (drive > 0.f)
            wet = 0.5f * std::tanh(drive * wet) / std::tanh(0.5f * drive);
        const float low = tone.low(wet);
        return trebleGain * wet + (bassGain - trebleGain) * low;
    }

private:
    float keyTarget = 0.f, blendTarget = 0.f, driveTarget = 0.f;
    float bassTarget = 1.f, trebleTarget = 1.f;
    float trimTarget[3] = {1.f, 1.f, 1.f};
};

} // namespace DSP
} // namespace Basis
