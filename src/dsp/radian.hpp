// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Basis {
namespace DSP {

struct Radian {
    static double wrap(double turns) { return turns - std::floor(turns); }

    // Bend the two ramps without changing either turning point or cycle length.
    static float wave(float p, float shape, float skew, float curve) {
        float t = p < skew ? p / skew : (1.f - p) / (1.f - skew);
        t += curve * t * (1.f - t);
        if (shape < 0.f) {
            const float sine = 0.5f - 0.5f * std::cos(3.14159265f * t);
            t += (-shape) * (sine - t);
        } else {
            t += shape * ((t >= 0.5f ? 1.f : 0.f) - t);
        }
        return std::max(0.f, std::min(1.f, t));
    }

    enum Mode { Quadrature, Harmonic, Subharmonic, Octaves, Polyrhythm, Pendulum, Modes };

    // Signed multipliers in twelfths. All six patterns meet after 12 turns.
    static double frequency(int mode, int output) {
        static constexpr int multiples[Modes][4] = {
            {12, 12, 12, 12}, {12, 24, 36, 48}, {12, 6, 4, 3},
            {12, 24, 48, 96}, {24, 36, 60, 84}, {12, -12, 24, -24}
        };
        return multiples[mode][output] / 12.;
    }

    // Indexing a fixed ring of knots makes the result independent of playback
    // order, sampling rate, voice count and the state of Rack's random engine.
    static float knot(int seed, int index) {
        uint32_t x = (8u * seed + (index & 7) + 1u) * 0x9e3779b9u;
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        return float(x >> 8) / 16777215.f;
    }

    struct Shape {
        float morph, skew, curve, warp;
        int seed; // Zero selects the classic wave.
        bool window;

        Shape(float morph, float skew, float curve, float warp, int seed, bool window = false)
            : morph(morph), skew(skew), curve(curve), warp(warp), seed(seed), window(window) {}

        float sample(double phase) const {
            // Two bends per cycle. Above 1/(4*pi*0.22) in magnitude,
            // the local slope goes negative and playback briefly reverses.
            double p = wrap(phase);
            if (warp != 0.f)
                p = wrap(p + 0.22 * warp * std::sin(12.566370614359172 * p));
            if (window) {
                // Skew is the active fraction. Half-open windows tile the
                // cycle without double triggers at a shared gate boundary.
                if (p >= skew) return 0.f;
                const float slope = wave(p / skew, std::min(0.f, morph), 0.5f, curve);
                return slope + std::max(0.f, morph) * (1.f - slope);
            }
            if (!seed) return wave(p, morph, skew, curve);
            // Snap roundoff at step edges so a reverse scan picks the
            // same held value after crossing the twelve-cycle boundary.
            const double step = 8 * p;
            const int index = int(step + 1e-10);
            const float a = knot(seed, index);
            if (morph >= 1.f) return a;
            const float b = knot(seed, index + 1);
            float t = std::max(0., step - index);
            // Skew moves the midpoint of each transition, preserving the knots.
            t = t < skew ? 0.5f * t / skew : 1.f - 0.5f * (1.f - t) / (1.f - skew);
            t += curve * t * (1.f - t);
            if (morph < 0.f) t += -morph * (t * t * (3.f - 2.f * t) - t);
            else t *= 1.f - morph;
            return a + (b - a) * t;
        }
    };

    double phase = 0., orbit = 0.;
    double elapsed = 0., period = 0., sinceTick = 0.;
    bool seen = false, clockHigh = false, resetHigh = false, frozen = false;
    bool tracking = false, anchored = false;
    int beat = 0, previousRatio = 0;

    double position(int mode, int output, float spread) const {
        return wrap(phase * frequency(mode, output) + output * (spread + orbit));
    }

    static bool edge(float volts, bool& high) {
        const bool before = high;
        high = volts >= (before ? 0.1f : 1.f);
        return high && !before;
    }

    // Address (10 V per cycle) takes priority over clock and free run.
    // Measure clock intervals in seconds so a rate change preserves tempo.
    // Keep whole cycles for subharmonics. Integrate Orbit from signed travel
    // so that a stopped address holds still and reversing retraces the drift.
    double process(double dt, double hz, int ratio, bool clocked, float clock,
                   bool addressed, float address, float reset, float freeze, float speed) {
        const bool restart = edge(reset, resetHigh);
        edge(freeze, frozen);
        const bool tick = edge(clocked && !addressed ? clock : 0.f, clockHigh);
        if (!clocked || addressed) {
            seen = false;
            elapsed = period = 0.;
        }
        if (!clocked || addressed || ratio != previousRatio) {
            anchored = false;
            beat = 0;
        }
        previousRatio = ratio;
        const int divisor = ratio < 0 ? -ratio : 1;
        const int multiplier = ratio > 0 ? ratio : 1;
        double travel = 0.;
        if (addressed) {
            if (!frozen) {
                const double target = wrap(address / 10.);
                if (!tracking || restart) {
                    phase = target;
                    orbit = 0.;
                } else {
                    // A change over half a turn is a wrap in the other direction.
                    travel = target - wrap(phase);
                    if (travel > 0.5) travel -= 1.;
                    if (travel < -0.5) travel += 1.;
                    phase = std::round(phase + travel - target) + target;
                }
                tracking = true;
            }
        } else if (clocked) {
            if (seen) elapsed += dt;
            if (tick) {
                if (seen) period = elapsed;
                elapsed = 0.;
                seen = true;
                if (!frozen) {
                    // Correct the predicted interval, including whole turns
                    // at high multipliers and the first interval before lock.
                    if (anchored) travel = double(multiplier) / divisor - sinceTick;
                    sinceTick = 0.;
                    anchored = true;
                    phase = double((beat * multiplier) % (12 * divisor)) / divisor;
                    beat = (beat + 1) % (12 * divisor);
                }
            } else if (!frozen && period > 0.) {
                travel = dt * multiplier / (divisor * period);
                sinceTick += travel;
                phase += travel;
            }
        } else if (!frozen) {
            travel = dt * hz;
            phase += travel;
        }
        if (!addressed) tracking = false;
        if (restart) {
            orbit = 0.;
            if (!addressed) {
                phase = 0.;
                beat = tick ? 1 : 0;
                anchored = tick;
                sinceTick = 0.;
            } else phase = wrap(phase);
        } else if (speed != 0.f) {
            orbit = wrap(orbit + travel * speed * std::abs(speed) * 0.25);
        }
        if (phase >= 12. || phase < 0.) phase -= 12. * std::floor(phase / 12.);
        return wrap(phase);
    }
};

} // namespace DSP
} // namespace Basis
