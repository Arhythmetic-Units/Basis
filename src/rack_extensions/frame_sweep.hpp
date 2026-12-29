// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Basis {

// Audio arrives in blocks. Scroll by frame time, gently correcting drift
// toward a 20 ms reserve so uneven block delivery doesn't move the trace.
struct FrameSweep {
    enum { Rate = 1200 };
    double position = 0;
    double lastTime = -1;

    double advance(uint64_t head, double now) {
        const double dt = now - lastTime;
        lastTime = now;
        const double target = std::max(0., double(head) - 0.020 * Rate);
        const double next = position + dt * Rate;
        if (position > head || dt < 0 || dt > 0.1 || target - next > 0.05 * Rate) {
            position = position > head ? target : std::max(position, target);
        } else {
            const double correction = (target - next) * (1 - std::exp(-dt / 0.25));
            position = std::min(double(head), std::max(position, next + correction));
        }
        return position;
    }
};

// Short histories for moving markers. Read a real sample so a jump or
// phase wrap never draws a marker halfway between unrelated positions.
template <size_t N>
struct MotionHistory {
    enum { Size = 128 };
    using Sample = std::array<float, N>;
    std::atomic<float> values[Size][N]{};
    std::atomic<uint64_t> head{0};
    double elapsed = 0;

    void push(double dt, const Sample& sample) {
        elapsed += dt;
        if (elapsed < 1. / FrameSweep::Rate) return;
        elapsed -= 1. / FrameSweep::Rate;
        const auto n = head.load(std::memory_order_relaxed);
        for (size_t i = 0; i < N; ++i)
            values[n % Size][i].store(sample[i], std::memory_order_relaxed);
        head.store(n + 1, std::memory_order_release);
    }

    Sample read(FrameSweep& sweep, double now) const {
        const auto end = head.load(std::memory_order_acquire);
        const auto cursor = uint64_t(sweep.advance(end, now));
        Sample sample{};
        if (end) {
            const auto slot = (cursor ? cursor - 1 : 0) % Size;
            for (size_t i = 0; i < N; ++i)
                sample[i] = values[slot][i].load(std::memory_order_relaxed);
        }
        return sample;
    }
};

} // namespace Basis
