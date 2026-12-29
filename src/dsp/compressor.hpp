// A simple compressor.
// Copyright 2020 Christian Kauten
//
// Author: Christian Kauten (arhythmetic.units@gmail.com)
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

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Basis {
namespace DSP {

inline float amplitude(float db) {
    return std::pow(10.f, db / 20.f);
}

// A one-millisecond sliding window. Keep the sum in double precision to
// avoid accumulating audible drift over long sessions.
class Meter {
    std::vector<float> squares = {0.f};
    size_t index = 0;
    size_t count = 0;
    double sum = 0;

public:
    void reset(float sampleRate) {
        squares.assign(std::max(1L, std::lround(sampleRate * 0.001f)), 0.f);
        count = 0;
        index = 0;
        sum = 0;
    }

    // Return mean square. The detector takes the square root only in RMS mode.
    float process(float sample) {
        sum -= squares[index];
        squares[index] = sample * sample;
        sum += squares[index];
        if (++index == squares.size()) index = 0;
        // Zero padding a new window falsely engages below-threshold modes.
        if (count < squares.size()) ++count;
        return std::max(0.f, float(sum / count));
    }
};

// Attack and release are in seconds. Threshold and gap are in dB relative
// to a 5 V reference. Makeup is a linear gain.
struct CompressorSettings {
    float attack = 0.0005f;
    float release = 0.05f;
    float attackShape = 0.5f;
    float releaseShape = 0.5f;
    float thresholdDb = 0.f;
    float ratio = 4.f;
    float makeup = 1.f;
    float gapDb = 0.f;  // Zero disables the opposite compression curve.
    bool peak = false;
    bool smooth = false;
    bool expand = false;
    bool upward = false;
    bool softKnee = false;
};

struct Compressor : CompressorSettings {
    // Reset at the host rate in Hz. Allocate the full 10 ms delay here
    // so moving the read tap during playback needs no buffer resize.
    void reset(float sampleRate) {
        meter.reset(sampleRate);
        history.assign(1 + size_t(sampleRate * 0.01f), 0.f);
        head = 0;
        delay = previousDelay = 0;
        fading = false;
        started = false;
        fadeStep = 1.f / (sampleRate * 0.005f);
        changeDb = 0.f;
        multiplier = 1.f;
        appliedMakeup = 1.f;
        detector = 0.f;
        power = 0.f;
        rise = -std::expm1(-1.f / (sampleRate * 0.002f));
        fall = -std::expm1(-1.f / (sampleRate * 0.030f));
        peakDecay = std::exp(-1.f / (sampleRate * 0.001f));
        dry = 0.f;
    }

    // The first tap takes effect immediately. During a 5 ms crossfade,
    // ignore new requests until the next control update after the fade.
    void setLookAhead(float seconds, float sampleRate) {
        const auto next = std::min(history.size() - 1, size_t(std::max(0.f, seconds) * sampleRate));
        if (next == delay || fading) return;
        previousDelay = delay;
        delay = next;
        fade = 0.f;
        fading = started;
    }

    float envelope() const { return multiplier; }
    float detectorLevel() const { return detector; }
    float gainChange() const { return std::min(1., std::abs(changeDb) / 12.); }
    float delayedInput() const { return dry; }

    float gainDb(float level) const {
        // Reflect the knee around the threshold for below-threshold modes.
        float x = (expand == upward ? 1.f : -1.f) * (level - thresholdDb);
        bool boost = upward;
        // The second knee faces the other way. A gap of at least 6 dB
        // keeps the two soft knees from overlapping.
        const float gap = std::max(6.f, gapDb);
        if (!expand && gapDb > 0.f && x < -0.5f * gap) {
            x = -x - gap;
            boost = !boost;
        }
        float over = std::max(0.f, x);
        if (softKnee && std::abs(x) < 3.f)
            over = (x + 3.f) * (x + 3.f) / 12.f;
        const float depth = over * (expand ? ratio - 1.f : 1.f - 1.f / ratio);
        const float gain = boost ? std::min(depth, 12.f) : -std::min(depth, 60.f);
        // Fade after limiting so even a silent key gets a gradual lift.
        return boost == upward ? gain : gain * std::min(1.f, gapDb / 6.f);
    }

    // Match a steady 5 V reference without chasing transients or silence.
    float autoMakeup() const {
        return amplitude(std::min(12.f, -gainDb(0.f)));
    }

    // Input and side use 1.0 for 5 V. Only the audio is delayed, so the
    // key can anticipate a transient. dt is the host sample time in seconds.
    float process(float input, float side, float dt) {
        // Keep every tap warm so changing look-ahead needs no allocation.
        history[head] = input;
        dry = history[(head + history.size() - delay) % history.size()];
        started = true;
        if (fading) {
            const float old = history[(head + history.size() - previousDelay) % history.size()];
            dry = old + fade * (dry - old);
            fade += fadeStep;
            fading = fade < 1.f;
        }
        if (++head == history.size()) head = 0;

        const float meanSquare = meter.process(side);
        // Keep the asymmetric power follower warm when switching detectors.
        const float energy = side * side;
        power += (energy > power ? rise : fall) * (energy - power);
        // A short peak decay prevents zero crossings from triggering below-threshold gain.
        detector = peak ? std::max(std::abs(side), peakDecay * detector) : std::sqrt(smooth ? power : meanSquare);
        const float requested = gainDb(20.f * std::log10(std::max(detector, 1e-6f)));
        // A direction change must release the previous gain to unity before
        // attacking on the other side, even if the new target is stronger.
        const float target = requested * changeDb < 0. ? 0.f : requested;
        const bool attacking = std::abs(target) > std::abs(changeDb);
        const float shape = attacking ? attackShape : releaseShape;
        const float time = attacking ? attack : release;
        const double delta = target - changeDb;
        // Slew in dB. The linear setting travels 12 dB in the selected time.
        const double distance = std::abs(delta);
        if (distance > 0.f) {
            double step = 12. * dt / time;
            if (shape > 0.f) step *= 2.f * std::sqrt(distance / 12.f);
            if (shape < 0.f) step *= (2.f / 3.f) * std::sqrt(12.f / distance);
            changeDb = step >= distance ? target : changeDb + std::copysign(step, delta);
            multiplier = amplitude(changeDb);
        }
        // Smooth the switch and manual changes over a few milliseconds.
        appliedMakeup += std::min(1.f, dt * 500.f) * (makeup - appliedMakeup);
        return dry * multiplier * appliedMakeup;
    }

private:
    Meter meter;
    std::vector<float> history = {0.f};
    size_t head = 0;
    size_t delay = 0;
    size_t previousDelay = 0;
    float fade = 0.f;
    float fadeStep = 1.f;
    bool started = false;
    bool fading = false;
    // Small steps near a deep reduction can fall below one float ULP.
    double changeDb = 0.;
    float multiplier = 1.f;
    double appliedMakeup = 1.;
    float detector = 0.f;
    float power = 0.f, rise = 0.f, fall = 0.f;
    float peakDecay = 0.f;
    float dry = 0.f;
};

} // namespace DSP
} // namespace Basis
