// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace Basis {
namespace DSP {

struct Coulomb {
    static constexpr int steps = 32;
    static float unit(float x) { return std::max(0.f, std::min(1.f, x)); }

    struct Channel {
        float charge = 0.35f, threshold = 0.55f, discharge = 0.7f, tail = 0.4f;
    };
    struct Controls {
        Channel voice[2];
        int length = 16;
        bool split = false;
        float coupling = 0, burst = 0, leak = 0.2f, memory = 0, velocity = 1;
    };
    // A note stores a whole train in clock-relative time. No live articulation
    // parameters are consulted during playback of a captured note.
    struct Note {
        float level = 0, tail = 0, drain = 0;
        int count = 0;
    };
    using Step = std::array<Note, 2>;
    using Phrase = std::array<Step, steps>;

    struct Reservoir {
        double energy = 0, peak = 0;
        double strike = 0, gate = 0, age = 0, duration = 0;
        double spacing = 0, until = 0;
        int remaining = 0;
        float level = 0, envelope = 0, start = 0, tail = 0, debit = 0;
        bool fired = false;

        void integrate(double dt, double period, const Channel& c, float leak, float volts) {
            // A fast peak follower catches even a one-sample impulse. Sustained
            // audio and CV supply additional current while the peak decays.
            const double x = unit(std::abs(volts) * 0.1f);
            const double previous = peak;
            peak = std::max(x, peak * std::max(0., 1. - dt * 35));
            const double current = 1.1 * c.charge * c.charge + 0.65 * peak;
            energy += std::min(1., dt / period) * (current - leak * leak * energy);
            energy = std::min(1., energy + 0.92 * std::max(0., x - previous));
        }

        void fire() {
            fired = true;
            energy = std::max(0., energy - debit);
            strike = std::min(0.001, 0.2 * spacing);
            gate = spacing * (0.08 + 0.82 * tail) * (0.55 + 0.45 * level);
            duration = spacing * (0.1 + 1.85 * tail) * (0.5 + 0.5 * level);
            age = 0;
            start = envelope;
        }

        void begin(const Note& n, double period) {
            remaining = 0;
            if (!n.count) return;
            remaining = n.count - 1;
            spacing = until = period / n.count;
            level = n.level;
            tail = n.tail;
            debit = n.drain / n.count;
            fire();
        }

        void advance(double dt, bool newStep) {
            fired = false;
            gate = std::max(0., gate - dt);
            strike = std::max(0., strike - dt);
            if (!newStep && remaining && (until -= dt) <= 0) {
                --remaining;
                until += spacing;
                level *= 0.78f;
                fire();
            }
            if (duration <= 0) return;
            age += dt;
            const double attack = std::min(0.001, duration * 0.1);
            if (age >= duration) {
                envelope = duration = 0;
            } else if (age < attack) {
                envelope = start + (level - start) * age / attack;
            } else {
                const double left = (duration - age) / (duration - attack);
                envelope = level * left * left;
            }
        }
    };

    Reservoir tank[2];
    Phrase history{}, capture{}, playback{}, display{};
    int head = 0, available = 0, size = 0, position = -1;
    uint32_t seed;
    double loop = 0;

    explicit Coulomb(uint32_t initial = 1) : seed(initial ? initial : 1) {}

    float random() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return (seed >> 8) / 16777216.f;
    }

    // Rewind the captured phrase and clear live charge and history. Keep
    // the capture length and random sequence so reset can resume playback.
    void reset() {
        for (auto& t : tank) t = Reservoir{};
        position = -1;
        head = available = 0;
        loop = 0;
        display = playback = capture;
    }

    void toggle(int length) {
        if (size) {
            size = 0;
            capture = Phrase{};
            return;
        }
        if (!available) return;
        size = std::min(length, available);
        for (int i = 0; i < size; ++i)
            capture[i] = history[(head + steps - size + i) % steps];
        display = playback = capture;
        position = -1;
    }

    Step generate(const Controls& c) {
        Step notes{};
        bool hit[2];
        float excess[2];
        for (int i = 0; i < 2; ++i) {
            const float threshold = c.voice[i].threshold;
            excess[i] = tank[i].energy - threshold;
            const float bias = (position + 2 * i) % 4 == 0 ? 0.08f : 0.f;
            hit[i] = !c.split && tank[i].energy > 0.025 && random() < unit(0.45f + 3 * (excess[i] + bias));
        }
        // Resolve competition once, before either reservoir can affect the
        // other's decision. At full inhibition only one can win a collision.
        if (c.split) {
            // At center the fuller voice relative to threshold is favored.
            // Fade that preference out toward either hard routing limit.
            const float balance = 0.5f * (1.f + c.coupling);
            const float preference = unit(0.5f + excess[1] - excess[0]) - 0.5f;
            hit[1] = random() < balance + (1.f - std::abs(c.coupling)) * preference;
            hit[0] = !hit[1];
        } else if (hit[0] && hit[1] && random() < -c.coupling) {
            const float a = tank[0].energy, b = tank[1].energy;
            hit[random() < a / (a + b) ? 1 : 0] = false;
        } else if (hit[0] != hit[1] && random() < c.coupling) {
            hit[0] = hit[1] = true;
        }
        for (int i = 0; i < 2; ++i) {
            if (!hit[i] || c.velocity <= 0) continue;
            auto& n = notes[i];
            n.level = (0.28f + 0.72f * tank[i].energy) * c.velocity;
            n.tail = c.voice[i].tail;
            n.drain = c.voice[i].discharge * tank[i].energy;
            const float extra = 3 * c.burst * unit(2 * excess[i]);
            n.count = 1 + int(extra) + (random() < extra - int(extra));
        }
        return notes;
    }

    void tick(const Controls& c, double period) {
        const int length = size ? std::min(size, c.length) : c.length;
        position = (position + 1 >= length) ? 0 : position + 1;
        if (!position) {
            loop = std::min(0.001, period * 0.5);
            playback = capture;
            // Shuffle paired steps from a clean copy, preserving both voices'
            // event counts. Returning to center restores the original order.
            for (int i = length - 1; size && c.memory > 0 && i > 0; --i)
                if (random() < c.memory) std::swap(playback[i], playback[int(double(random()) * (i + 1))]);
            if (size) display = playback;
        }
        const bool live = !size || (c.memory < 0 && random() < -c.memory);
        const Step notes = live ? generate(c) : playback[position];
        display[position] = history[head] = notes;
        head = (head + 1) % steps;
        available = std::min(int(steps), available + 1);
        // A lone strike either steals charge or feeds the other voice.
        if (live && !c.split && bool(notes[0].count) != bool(notes[1].count)) {
            const int source = notes[0].count ? 0 : 1;
            auto& other = tank[1 - source];
            other.energy = unit(other.energy + 0.4f * c.coupling * notes[source].drain);
        }
        for (int i = 0; i < 2; ++i) tank[i].begin(notes[i], period);
    }
};

} // namespace DSP
} // namespace Basis
