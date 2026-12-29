// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>

namespace Basis {
namespace DSP {

struct Farad {
    enum Mode { ADSR, AD, Loop, GatedLoop };
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    // Attack, decay and release are in seconds. Sustain is a fraction of
    // full scale (10 V). Rise and fall are positive curvature coefficients.
    struct Controls {
        Mode mode;
        double attack, decay, sustain, release;
        double rise, fall;
    };

    Stage stage = Idle;
    double value = 0;
    double lag = 0;
    double charge = 0;
    double start = 0;
    double phase = 0;
    double pulse = 0;
    bool gate = false;
    bool trigger = false;
    bool finishAttack = false;
    Mode previous = ADSR;

    // Articulation is sampled on each strike. Moving the velocity cable
    // during a sustained note cannot abruptly change the sounding level.
    double peak = 1, floorScale = 1, attackScale = 1, decayScale = 1;

    static bool edge(bool& high, float volts) {
        const bool before = high;
        high = volts >= (high ? 0.1f : 1.f);
        return high && !before;
    }

    void begin(Stage next) {
        stage = next;
        start = value;
        phase = 0;
    }

    void strike(double amount, double velocityDepth, double velocity) {
        const double softness = velocityDepth < 0 ? -velocityDepth * velocity : velocityDepth * (1. - velocity);
        const double accent = velocityDepth * (2. * velocity - 1.);
        peak = 1. - 0.75 * softness;
        floorScale = peak * (1. - 0.8 * softness);
        // Use the charge left by earlier notes before charging the reservoir.
        attackScale = (1. + 3. * charge) * (1. - 0.65 * accent);
        decayScale = (1. + 2. * charge) * (1. + 0.7 * accent);
        charge += (1. - charge) * 0.48 * amount * peak;
        begin(Attack);
    }

    // dt, stage durations and the EOC pulse use seconds. A trigger without
    // a held gate completes the attack before entering release in gated modes.
    void process(double dt, const Controls& c, float gateVoltage, float trigVoltage,
                 double amount = 0, double velocityDepth = 0, double velocity = 1) {
        const double sampleTime = dt;
        const bool on = edge(gate, gateVoltage);
        const bool hit = edge(trigger, trigVoltage);
        const bool changed = c.mode != previous;
        const bool gated = c.mode == ADSR || c.mode == GatedLoop;
        const bool leaveGate = previous == ADSR || previous == GatedLoop;
        previous = c.mode;
        charge = amount == 0 ? 0 : charge / (1. + dt / (0.08 + 0.62 * amount));
        if (charge < 1e-10) charge = 0;
        pulse = std::max(0., pulse - dt);
        if (on || hit || (changed && (c.mode == Loop || (gated && gate)))) {
            finishAttack = hit && !gate;
            strike(amount, velocityDepth, velocity);
        } else if (gated && !gate && stage != Idle && stage != Release
                   && !(stage == Attack && finishAttack)) {
            begin(Release);
        } else if (leaveGate && c.mode == AD && (stage == Sustain || stage == Decay)) {
            begin(Decay);
        }

        // Carry fractional samples across boundaries so the loop stays in time.
        for (int step = 0; step < 2 && dt > 0; ++step) {
            if (stage == Idle) break;
            const double floor = gated ? c.sustain * floorScale : 0.;
            if (stage == Sustain) {
                value = floor;
                break;
            }
            const double attack = std::max(0.00025, c.attack * attackScale);
            const double decay = std::max(0.00025, c.decay * decayScale);
            const double duration = stage == Attack ? attack : stage == Decay ? decay : c.release;
            const double target = stage == Attack ? peak : stage == Decay ? floor : 0.;
            const double remaining = (1. - phase) * duration;
            if (dt < remaining) {
                phase += dt / duration;
                const double k = stage == Attack ? c.rise : c.fall;
                const double t = phase / (phase + k * (1. - phase));
                value = start + (target - start) * t;
                break;
            }
            dt -= remaining;
            value = target;
            if (stage == Attack) {
                begin(gated && !gate ? Release : Decay);
            } else if (stage == Decay && c.mode == ADSR) {
                begin(Sustain);
            } else {
                const bool repeat = c.mode == Loop || (c.mode == GatedLoop && gate);
                pulse = repeat ? std::min(0.001, 0.5 * (attack + decay)) : 0.001;
                if (repeat) strike(amount, velocityDepth, velocity);
                else begin(Idle);
            }
        }

        // Asymmetric optical response. Bright signals open faster, while
        // residual charge slows the return to darkness, even after EOC.
        const double tau = value > lag ? 0.018 / (1. + 3. * value) : 0.035 + 0.085 * lag;
        lag += (value - lag) * sampleTime / (sampleTime + tau * (1. + 2. * charge));
        if (lag < 1e-10) lag = 0;
    }
};

} // namespace DSP
} // namespace Basis
