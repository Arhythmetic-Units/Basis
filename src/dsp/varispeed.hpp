// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "sample.hpp"

#include <algorithm>
#include <cmath>

namespace Basis {

struct StereoFrame {
    float left, right;
};

// One symmetric kernel at the live source coordinate, including at turns.
// Construct the shared half-table before any audio callbacks.
class Varispeed {
    static constexpr int lobes = 16;
    static constexpr int resolution = 256;
    static constexpr int tableSize = lobes * resolution;
    float sinc[tableSize + 1] = {};
    float window[tableSize + 1] = {};

    static double lookup(const float* table, double x) {
        int i = int(x);
        return table[i] + (x - i) * (table[i + 1] - table[i]);
    }

public:
    Varispeed() {
        sinc[0] = window[0] = 1;
        for (int i = 1; i < tableSize; ++i) {
            double x = 3.141592653589793 * i / resolution;
            window[i] = 0.42 + 0.5 * std::cos(x / lobes) + 0.08 * std::cos(2*x / lobes);
            sinc[i] = std::sin(x) / x;
        }
    }

    // Read a nonempty [first, limit) interval in source frames. pos is a
    // fractional frame and step is signed source frames per output sample.
    template <typename Source>
    StereoFrame read(const Source& sample, int first, int limit, bool loop,
                     double pos, double step) const {
        const int span = limit - first;
        const int stride = sample.channels;
        auto frame = [&](int i) {
            return StereoFrame{sample.pcm[i * stride], sample.pcm[i * stride + stride - 1]};
        };
        const int center = int(std::floor(pos));
        const double fraction = pos - center;
        const double ratio = std::abs(step);
        if (span == 1) return frame(first);
        if (ratio <= 1 && fraction == 0 && center >= first && center < limit)
            return frame(center);

        // Widen the filter for downsampling. Bound work at extreme pitch CV.
        // Ease in a transition band above unity to keep native reads exact.
        const double guard = std::min(0.1, std::max(0., ratio - 1));
        const double cutoff = (1 - guard) / std::max(1., ratio);
        // Keep the Blackman window complete even when support is capped.
        const double windowScale = std::max(cutoff, lobes / 128.);
        const int radius = int(std::min(128., std::ceil(lobes / cutoff)));
        int index = center - radius + 1;
        if (loop && index < first)
            index = limit - 1 - (first - 1 - index) % span;
        double left = 0, right = 0, sum = 0;
        for (int k = 1 - radius; k <= radius; ++k) {
            double x = std::abs(k - fraction) * resolution;
            if (x * windowScale < tableSize) {
                double weight = lookup(sinc, x * cutoff) * lookup(window, x * windowScale);
                // Extend one-shot endpoints, never neighboring untrimmed audio.
                auto s = frame(loop ? index : std::max(first, std::min(limit - 1, index)));
                left += weight * s.left;
                right += weight * s.right;
                sum += weight;
            }
            if (++index == limit && loop) index = first;
        }
        return {float(left / sum), float(right / sum)};
    }
};

} // namespace Basis
