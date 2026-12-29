// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace Basis {
namespace DSP {

struct Ampere {
    enum Mode { Independent, Relay, Lock, Gravity, Coupled, Modes };
    enum Response { Curve, Smooth, Terrace, Elastic, Inertia };
    enum Target { Both, Rising, Falling };

    // Signal, trigger and freeze are in volts. Rise and fall are seconds
    // before octave modulation. Both channels advance by the same dt in seconds.
    struct Input {
        float signal = 0, trigger = 0, freeze = 0;
        float rise = 0.1f, fall = 0.4f, shape = 0, octaves = 0;
        float depth = 0.5f, mass = 0.4f;
        Response response = Curve;
        Target target = Both;
        bool cycle = false, fire = false;
    };

    static double limit(double x) { return std::max(-10., std::min(10., x)); }
    static double seconds(double t) { return std::max(0.0005, std::min(120., t)); }

    struct Channel {
        enum Stage { Track, Rise, Fall } stage = Track;
        double volts = 0, velocity = 0, pulse = 0, phase = 0;
        double ramp = 0, origin = 0;
        bool high = false, pressed = false, frozen = false;
        bool started = false, handed = false;

        bool read(const Input& in, double dt) {
            pulse = std::max(0., pulse - dt);
            started = handed = false;
            const bool previous = high;
            high = in.trigger >= (high ? 0.1f : 1.f);
            frozen = in.freeze >= (frozen ? 0.1f : 1.f);
            const bool edge = (high && !previous) || (in.fire && !pressed);
            pressed = in.fire;
            return edge && !frozen;
        }

        void start() {
            stage = Rise;
            phase = 0;
            origin = ramp;
            started = true;
        }

        void end() {
            stage = Track;
            phase = 1;
            pulse = 0.001;
        }

        // Invert a monotone quadratic. Both endpoints stay fixed as curvature changes.
        static double bend(double x, double shape) {
            const double k = 0.9 * shape, a = 1 + k;
            return 2 * x / (a + std::sqrt(a * a - 4 * k * std::abs(x)));
        }

        void envelope(const Input& in) {
            const double x = stage == Rise ? 2 * phase : 2 * (1 - phase);
            double y = std::min(1., bend(x, in.shape));
            if (in.response == Smooth) y = y * y * (3 - 2 * y);
            ramp = stage == Rise ? origin + (10 - origin) * y : 10 * y;
        }

        void advance(double dt, const Input& in, double rise, double fall) {
            if (frozen) return;
            if (stage == Track) {
                const double target = limit(in.signal);
                if (ramp == target) return;
                const double step = dt / (target > ramp ? rise : fall);
                auto warp = [&](double v) {
                    const double x = 0.1 * v;
                    return x * (1 + 0.9 * in.shape * (1 - std::abs(x)));
                };
                const double x = warp(ramp);
                const double distance = warp(target) - x;
                ramp = std::abs(distance) <= step ? target :
                    10 * bend(x + std::copysign(step, distance), in.shape);
            } else if (stage == Rise) {
                phase += 0.5 * dt / rise;
                if (phase >= 0.5) {
                    phase = 0.5;
                    stage = Fall;
                }
                envelope(in);
            } else {
                phase = std::min(1., phase + 0.5 * dt / fall);
                envelope(in);
                if (phase >= 1) end();
            }
        }

        // A spring follows the ideal trajectory. Only its position is sent to
        // the jacks. Overshoot cannot retrigger a stage or stall a relay.
        void move(double dt, const Input& in, double force, bool gravity) {
            if (frozen) return;
            double goal = ramp;
            if (in.response == Terrace) {
                const int steps = 2 + int(30 * (1 - std::abs(in.shape)));
                goal = std::round(goal * steps / 10) * 10 / steps;
            }
            if (!gravity && in.response != Elastic && in.response != Inertia) {
                volts = goal;
                velocity = 0;
                return;
            }
            const double mass = in.mass;
            const double omega = 1. / (0.002 + 0.12 * mass * mass);
            const double damping = in.response == Elastic ? 0.16 :
                in.response == Inertia ? 0.68 : 0.9 - 0.55 * mass;
            // Semi-implicit Euler with a bounded step, damping implicit.
            const double w = std::min(omega, 0.25 / dt);
            velocity = (velocity + dt * w * w * (goal - volts + force)) /
                       (1 + 2 * damping * w * dt);
            const double position = volts + dt * velocity;
            volts = limit(position);
            if (position != volts) velocity = 0;
        }
    } channel[2];

    Mode previous = Independent;
    int leader = -1, pending = -1;
    bool returnTrip = false;
    double sharedPhase = 0, cross = 0;
    bool running = false;
    double lastTurn[2] = {};
    int sign = 0;

    void relay(const bool edge[2], const Input in[2], double link) {
        const bool loop = in[0].cycle || in[1].cycle;
        if (edge[0] || edge[1] || (loop && leader < 0 && pending < 0 &&
                channel[0].stage == Channel::Track && channel[1].stage == Channel::Track)) {
            leader = edge[0] || (!edge[1] && in[0].cycle) ? 0 : 1;
            pending = -1;
            returnTrip = false;
            if (channel[leader].frozen) {
                pending = leader;
                leader = -1;
                return;
            }
            channel[leader].start();
        }
        if (leader >= 0 && !channel[leader].frozen && channel[leader].phase >= link) {
            channel[leader].handed = true;
            if (!returnTrip || loop) pending = 1 - leader;
            returnTrip = !returnTrip;
            leader = -1;
        }
        // Queue early handoffs until the receiving envelope has finished.
        if (pending >= 0 && !channel[pending].frozen && channel[pending].stage == Channel::Track) {
            leader = pending;
            pending = -1;
            channel[leader].start();
        }
    }

    void lockPair(double dt, const Input in[2], const bool edge[2], double link,
                   const double rise[2], const double fall[2]) {
        const bool loop = in[0].cycle || in[1].cycle;
        const bool reset = edge[0] || edge[1] || (!running && loop);
        if (reset) {
            sharedPhase = 0;
            running = true;
        }
        if (!running) {
            for (int i = 0; i < 2; ++i) channel[i].advance(dt, in[i], rise[i], fall[i]);
            return;
        }
        for (int i = 0; i < 2; ++i) {
            auto& c = channel[i];
            if (c.frozen) continue;
            const double time = sharedPhase - (i ? link : 0.);
            if (!loop && (time < 0 || time >= 1)) {
                if (time >= 1 && c.stage != Channel::Track) c.end();
                c.stage = Channel::Track;
                c.ramp = 0;
                continue;
            }
            const double x = time - std::floor(time);
            const double split = rise[i] / (rise[i] + fall[i]);
            const bool rising = x < split;
            if (reset || c.stage == Channel::Track || std::floor(time) != lastTurn[i]) {
                if (!reset && c.stage != Channel::Track) c.end();
                c.start();
            }
            lastTurn[i] = std::floor(time);
            c.stage = rising ? Channel::Rise : Channel::Fall;
            c.phase = rising ? 0.5 * x / split : 0.5 + 0.5 * (x - split) / (1 - split);
            c.origin = 0;
            c.envelope(in[i]);
        }
        if (!loop && sharedPhase >= 1 + link) running = false;
        else sharedPhase += dt / (rise[0] + fall[0]);
        if (loop && sharedPhase >= 1) {
            sharedPhase -= 1;
            for (auto& turn : lastTurn) turn -= 1;
        }
    }

    void process(double dt, const Input in[2], Mode mode, float link) {
        if (mode != previous) {
            leader = pending = -1;
            running = false;
            previous = mode;
        }
        const bool edge[] = {channel[0].read(in[0], dt), channel[1].read(in[1], dt)};
        const double delta = channel[1].volts - channel[0].volts;
        const double gravity = link >= 0.5 ? 6 * (link - 0.5) : 0.8 * (link - 0.5);
        double rise[2], fall[2];
        if (mode == Relay) relay(edge, in, link);
        for (int i = 0; i < 2; ++i) {
            auto& c = channel[i];
            const auto& p = in[i];
            if (mode != Relay && mode != Lock && !c.frozen &&
                    (edge[i] || (p.cycle && c.stage == Channel::Track))) c.start();
            const double time = std::exp2(p.octaves + (mode == Independent ? 4 * (link - 0.5) : 0));
            const double ratio = mode == Coupled ?
                std::exp2(-0.3 * link * p.depth * channel[1 - i].volts) : 1;
            rise[i] = seconds(p.rise * time * (p.target == Falling ? 1 : ratio));
            fall[i] = seconds(p.fall * time * (p.target == Rising ? 1 : ratio));
            if (mode != Lock) c.advance(dt, p, rise[i], fall[i]);
        }
        if (mode == Lock) lockPair(dt, in, edge, link, rise, fall);
        for (int i = 0; i < 2; ++i)
            channel[i].move(dt, in[i], mode == Gravity ? (i ? -delta : delta) * gravity : 0, mode == Gravity);

        cross = std::max(0., cross - dt);
        const double difference = channel[0].volts - channel[1].volts;
        if (std::abs(difference) > 0.025) {
            const int polarity = difference > 0 ? 1 : -1;
            if (sign && sign != polarity) cross = 0.001;
            sign = polarity;
        }
    }
};

} // namespace DSP
} // namespace Basis
