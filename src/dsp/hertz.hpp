// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace Basis {
namespace DSP {

struct Bands {
    double low, band, high;
};

struct Hertz {
    double state[4] = {};
    double resonance = -1, drive = 0, accent = 0;
    double fast = 0, slow = 0, previous = 0;
    double impulse = 0, sweep = 0, damping = 0;
    bool gate = false;

    // Sample velocity once per gate. Keep the pitch sweep separate from the
    // audio detector so a strike can ring at a fixed pitch with Accent off.
    void excite(double volts, double dt) {
        if (!gate && volts >= 1) {
            gate = true;
            const double velocity = std::min(1., volts * 0.1);
            impulse = velocity;
            sweep = velocity;
        } else {
            if (volts <= 0.1) gate = false;
            impulse /= 1 + dt / 0.00045;
            sweep /= 1 + dt / 0.055;
            if (impulse < 1e-12) impulse = 0;
            if (sweep < 1e-12) sweep = 0;
        }
    }

    // Symmetric half-band FIR before returning to the host rate. Only the
    // central coefficient uses the odd phase. Remove asymmetric clip bias.
    struct Output {
        double even[5] = {}, odd[2] = {}, dc = 0;

        double process(double mid, double end, double dt) {
            const double v = 0.009 * (end + even[4]) - 0.057 * (even[0] + even[3])
                           + 0.298 * (even[1] + even[2]) + 0.5 * odd[1];
            for (int i = 4; i > 0; --i) even[i] = even[i - 1];
            even[0] = end;
            odd[1] = odd[0];
            odd[0] = mid;
            dc += 50 * dt * (v - dc);
            return v - dc;
        }
    } low, band, high;

    // Solve return = clip(rhs - loop * return) in the current sample.
    // Above the knee the excess z is compressed to width*z/(width+z).
    static double feedback(double rhs, double loop, double melt) {
        const double knee = 1.15 - melt * (rhs < 0 ? 0.88 : 0.63);
        const double excess = std::abs(rhs) - (1 + loop) * knee;
        if (excess <= 0) return rhs / (1 + loop);
        const double width = 0.65 - 0.4 * melt;
        const double b = width * (1 + loop) - excess;
        const double root = std::sqrt(b * b + 4 * width * excess);
        const double z = b > 0 ? 2 * width * excess / (root + b) : (root - b) / 2;
        return std::copysign(knee + width * z / (width + z), rhs);
    }

    // The audio input uses 1.0 for 5 V. Strike retains its jack voltage.
    // The first sample sets the control values directly so a fresh voice
    // does not sweep up from zero. dt is in seconds and cutoff is in Hz.
    Bands process(double x, double hz, double target, double melt, double dt,
                  double driveTarget = 0, double accentTarget = 0,
                  double strikeVolts = 0, double dampTarget = 0) {
        excite(strikeVolts, dt);
        if (resonance < 0) {
            resonance = target;
            drive = driveTarget;
            accent = accentTarget;
            damping = dampTarget;
        }
        const double smooth = std::min(1., 1000 * dt);
        resonance += smooth * (target - resonance);
        drive += smooth * (driveTarget - drive);
        accent += smooth * (accentTarget - accent);

        damping += smooth * (dampTarget - damping);

        // A fast peak detector opens the filter on attacks. As the slower
        // envelope catches up, Melt pulls the sustained note below cutoff.
        const double level = std::min(1.5, std::abs(x));
        fast += (level - fast) * std::min(1., dt * (level > fast ? 900 : 32));
        slow += (fast - slow) * dt * (12 - 6 * melt);
        const double attack = std::max(0., fast - slow);
        const double bend = (4 * accent + melt) * attack - 1.25 * melt * slow
                          + accent * (2 * sweep + impulse);
        x += impulse;
        const double g = std::tan(1.5707963267948966 * std::min(0.45, hz * dt * std::exp2(bend)));

        // Reciprocal pole pairs give exactly 180 degrees of phase at the bent cutoff.
        // The small-signal oscillation threshold is (0.4+2.5)*(0.8+1.25).
        constexpr double rates[] = {0.4, 0.8, 1.25, 2.5};
        const double q = resonance + 0.15 * accent * sweep * (1 - resonance);
        const double k = 5.88 * q * (1 + 0.85 * (1 - q));
        // Measure stored energy before both substeps. Reduce loop gain by
        // at most 25% on loud peaks, leaving makeup and quiet tails alone.
        const double energy = state[2] * state[2] + state[3] * state[3];
        const double loopGain = k * (1 - 0.25 * damping * energy / (energy + 0.01));
        double gain[4], slope = 1;
        for (int i = 0; i < 4; ++i) {
            gain[i] = rates[i] * g / (1 + rates[i] * g);
            slope *= gain[i];
        }
        const double pre = 0.7 + 2.8 * melt;
        const double makeup = (1 + k) * (1.4 - 0.4 * melt);
        const double boost = std::exp2(3 * drive);
        auto distort = [&](double v) {
            return v + drive * (1.2 * std::tanh(boost * v) - v);
        };

        // Two trapezoidal steps per sample. Tap the third pole for an
        // 18 dB/octave low-pass and keep all four in the resonance loop.
        auto tick = [&](double input) {
            const double source = std::tanh(pre * input) * (1 - 0.4 * melt);
            double offset = 0;
            for (int i = 0; i < 4; ++i)
                offset += (1 - gain[i]) * (state[i] - offset);
            double tap[5];
            tap[0] = source - feedback(loopGain * (offset + slope * source), loopGain * slope, melt);
            for (int i = 0; i < 4; ++i) {
                const double delta = gain[i] * (tap[i] - state[i]);
                tap[i + 1] = state[i] + delta;
                state[i] += 2 * delta;
            }
            const double bp = tap[1] - tap[3];
            const double hp = tap[0] - tap[1] - 2 * (tap[1] - tap[2]);
            return Bands{distort(makeup * tap[3]), distort(1.4 * bp), distort(hp)};
        };
        const Bands mid = tick(0.5 * (x + previous));
        const Bands end = tick(x);
        previous = x;
        return {low.process(mid.low, end.low, dt), band.process(mid.band, end.band, dt),
                high.process(mid.high, end.high, dt)};
    }
};

} // namespace DSP
} // namespace Basis
