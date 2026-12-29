// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace Basis {
namespace DSP {
namespace Volt {

struct Range {
    float low = 0, high = 0;
    bool valid() const {
        return std::isfinite(low) && std::isfinite(high) && high - low >= 0.01f;
    }
};

// A single calibration across voices preserves intervals and stereo balance.
// Keep the previous mapping active until the button is released.
struct Capture {
    Range pending;
    bool active = false;

    void add(float v) {
        if (!active) {
            pending.low = pending.high = v;
            active = true;
        }
        pending.low = std::min(pending.low, v);
        pending.high = std::max(pending.high, v);
    }

    bool finish(Range& saved) {
        if (!active) return false;
        active = false;
        if (!pending.valid()) return false;
        saved = pending;
        return true;
    }
};

struct Transfer {
    Range learned;
    float scale = 1, bias = 0, curve = 0, fold = 0;
    int steps = 0;
    bool unipolar = false;

    float process(float input) const {
        float v = input;
        const float center = unipolar ? 5.f : 0.f;
        if (learned.valid()) {
            const float t = (input - learned.low) / (learned.high - learned.low);
            v = center - 5.f + 10.f * std::max(0.f, std::min(1.f, t));
        }
        v = scale * v + bias;
        // Signed power preserves zero and the selected full-scale voltage.
        if (curve != 0) {
            const float full = unipolar ? 10.f : 5.f;
            const float t = std::min(1.f, std::abs(v) / full);
            v += std::copysign(full * std::pow(t, std::exp2(2.f * curve)), v)
                 - std::copysign(full * t, v);
        }
        if (fold > 0) {
            const float drive = 1.f + 4.f * fold;
            const float folded = 5.f - std::abs(std::remainder((v - center) * drive - 5.f, 20.f));
            v += fold * (center + folded - v);
        }
        if (steps > 0) v = std::round(v * (steps / 10.f)) * (10.f / steps);
        return v;
    }
};

// Pitches in semitones above the root. The octave closes the last interval.
struct Scale {
    const char* name;
    int count;
    int notes[13];
};

constexpr Scale scales[] = {
    {"Off", 0, {}},
    {"Chromatic", 12, {0,1,2,3,4,5,6,7,8,9,10,11,12}},
    {"Major", 7, {0,2,4,5,7,9,11,12}},
    {"Natural minor", 7, {0,2,3,5,7,8,10,12}},
    {"Dorian", 7, {0,2,3,5,7,9,10,12}},
    {"Mixolydian", 7, {0,2,4,5,7,9,10,12}},
    {"Major pentatonic", 5, {0,2,4,7,9,12}},
    {"Minor pentatonic", 5, {0,3,5,7,10,12}},
    {"Whole tone", 6, {0,2,4,6,8,10,12}}
};
constexpr int scaleCount = sizeof(scales) / sizeof(scales[0]);

struct Pitch {
    int scale = 0, root = 0, shift = 0;
};

struct Quantizer {
    int scale = 0, root = 0;
    float low = 0, high = 0, base = 0;
    int degree = 0;

    // Convert 1 V/octave to semitones for the midpoint tests. Bypass and
    // non-finite input both invalidate the held degree before the next note.
    float process(float voltage, Pitch pitch) {
        if (!pitch.scale || !std::isfinite(voltage)) {
            scale = 0;
            return voltage;
        }
        const auto& s = scales[pitch.scale];
        const float note = voltage * 12.f;
        if (pitch.scale != scale || pitch.root != root || note < low || note > high) {
            scale = pitch.scale;
            root = pitch.root;
            base = root + 12.f * std::floor((note - root) / 12.f);
            degree = 0;
            while (degree < s.count &&
                   note - base >= 0.5f * (s.notes[degree] + s.notes[degree+1]))
                ++degree;
            if (degree == s.count) {
                degree = 0;
                base += 12.f;
            }
            // Hold five cents past each midpoint, independently per voice.
            const int previous = degree ? s.notes[degree-1] : s.notes[s.count-1] - 12;
            low = base + 0.5f * (previous + s.notes[degree]) - 0.05f;
            high = base + 0.5f * (s.notes[degree] + s.notes[degree+1]) + 0.05f;
        }
        // Shift by scale degrees after snapping so both parts change together.
        int target = degree + pitch.shift;
        float octave = base;
        while (target < 0) { target += s.count; octave -= 12.f; }
        while (target >= s.count) { target -= s.count; octave += 12.f; }
        return (octave + s.notes[target]) / 12.f;
    }
};

enum Operation { Sum, Average, Minimum, Multiply, Maximum, Distance, Subtract, Power, Count };

inline float operation(int index, float a, float b) {
    switch (index) {
        case Sum: return a + b;
        case Average: return (a + b) * 0.5f;
        case Minimum: return std::min(a, b);
        case Multiply: return a * b * 0.1f;
        case Maximum: return std::max(a, b);
        case Distance: return std::abs(a - b);
        case Subtract: return a - b;
        default: {
            // B sets the exponent from 1/4 to 4. Keep A's polarity.
            const float exponent = std::exp2(std::max(-2.f, std::min(2.f, b / 5.f)));
            return std::copysign(5.f * std::pow(std::min(1.f, std::abs(a) / 5.f), exponent), a);
        }
    }
}

inline float morph(float position, float a, float b) {
    position = std::max(0.f, std::min(float(Count - 1), position));
    const int index = int(position);
    const float first = operation(index, a, b);
    if (position == index) return first;
    return first + (position - index) * (operation(index + 1, a, b) - first);
}

struct Meter {
    float low = 0, high = 0;
    double sum = 0, squares = 0;
    int count = 0;

    void add(float v) {
        low = count ? std::min(low, v) : v;
        high = count ? std::max(high, v) : v;
        sum += v;
        squares += double(v) * v;
        ++count;
    }

    double mean() const { return count ? sum / count : 0; }
    double rms() const { return count ? std::sqrt(squares / count) : 0; }
};

} // namespace Volt
} // namespace DSP
} // namespace Basis
