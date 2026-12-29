// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "tape.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Basis {

// TRIG measures the distance between tape marks. The motor is independent
// of the ruler, so changing speed still changes pitch and repeat time.
struct TapeClock {
    int elapsed = 0, period = 0;
    bool started = false;
    float hz = 0;

    // Count host samples between edges. Discard the interval on a rate
    // change or after ten seconds without an edge. The first edge launches
    // playback before a second edge establishes the period.
    bool tick(bool enabled, bool edge, float rate) {
        if (!enabled || hz != rate) {
            started = false;
            elapsed = period = 0;
            hz = rate;
        }
        if (!enabled) return edge;
        if (started && ++elapsed > rate * 10) {
            period = 0;
            started = false;
        }
        if (!edge) return false;
        bool launch = !period;
        if (started && elapsed >= 2) period = elapsed;
        started = true;
        elapsed = 0;
        return launch;
    }

    static int division(float length) {
        return std::min(6, int(7 * length));
    }

    int frames(int index, double sourceRate, int count) const {
        const double units[] = {0.125, 0.25, 1./3, 0.5, 1, 2, 4};
        // While snap mode waits for a clock, treat the take as four beats.
        // Short divisions would otherwise loop a few frames at audio rate.
        double beat = period ? period * sourceRate / hz : count * 0.25;
        double n = beat * units[index];
        return int(std::max(1., std::min(double(count), std::round(n))));
    }
};

// Use absolute boundaries so rounding never drops the tail of an odd-sized take.
struct TapeSlices {
    int division = -1, index = 0, offset = 0, total = 1;
    bool started = false;

    static int count(int d) {
        const int sizes[] = {32, 16, 12, 8, 6, 4, 2};
        return sizes[d];
    }

    void select(float position, float length, int frames, bool advance, bool latch) {
        int d = TapeClock::division(length);
        total = std::min(frames, count(d));
        offset = advance && started && d == division ? (offset + 1) % total : 0;
        started = latch;
        division = d;
        index = (std::min(total-1, int(position * total)) + offset) % total;
    }

    int boundary(int i, int frames) const {
        return int(int64_t(i) * frames / total);
    }
};

// Each track has its own interval and destination. The changing quantity
// is a trim in knob units, upstream of external performance CV.
struct TapeMotion {
    struct Track {
        float from = 0, to = 0, progress = 1, step = 0, turn = 0;
    } tracks[4];
    uint32_t state = 0x71a93c5u;
    bool newTurn = true;

    float pick() {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) * (1.f / 8388608.f) - 1;
    }

    float advance(int i, float depth, float dt) {
        auto& t = tracks[i];
        if (newTurn) t.turn = pick();
        if (t.progress >= 1) {
            t.from = t.to;
            t.to = pick();
            t.progress = 0;
            t.step = dt / (1.8f + 1.1f * pick());
        }
        t.progress = std::min(1.f, t.progress + t.step);
        float u = t.progress;
        float slow = t.from + (t.to-t.from) * u*u*(3-2*u);
        const float walk[] = {0.08f, 0.25f, 0.06f, 0.3f};
        const float jump[] = {0.25f, 1.f, 0.25f, 1.f};
        return depth < 0 ? -depth * slow * walk[i] : depth * t.turn * jump[i];
    }
};

// A splice never advances the transport. Continue the previous trajectory
// until its trim edge, then retrace the last stretch inside the old window.
// A stereo slope check leaves clean, already periodic seams alone.
struct TapeSplice {
    int first = 0, limit = 0, remaining = 0, total = 0;
    double coordinate = 0, stride = 0;

    void begin(int a, int b, double x, double step, double samples) {
        remaining = 0;
        if (samples < 2 || b-a < 2 || !step) return;
        first = a;
        limit = b;
        coordinate = x;
        stride = step;
        remaining = total = int(std::min(samples, (b-a) * 0.25 / std::abs(step)));
        if (remaining < 2) remaining = 0;
    }

    template<class Source>
    StereoFrame mix(const Varispeed& reader, const Source& source, StereoFrame next) {
        if (!remaining) return next;
        double edge = limit - 1;
        if (coordinate > edge || coordinate < first) {
            coordinate = std::min(edge, std::max(double(first), coordinate));
            stride = -stride;
        }
        auto tail = reader.read(source, first, limit, false, coordinate, stride);
        coordinate += stride;
        float t = float(--remaining) / total;
        float old = t*t*(3-2*t);
        return {next.left + old*(tail.left-next.left), next.right + old*(tail.right-next.right)};
    }

    // Manual trim assist searches a small neighborhood on the UI thread.
    // Compare the stereo seam's slope to its neighbors. The two edges move
    // together so the pitch of a microloop cannot change.
    template<class Source>
    static int align(const Source& source, int count, int start, int span, int radius) {
        if (span < 4) return start;
        double best = 1e100;
        int result = start;
        for (int i = std::max(0, start-radius); i <= std::min(start+radius, count-span); ++i) {
            double cost = std::abs(i-start)*1e-9;
            for (unsigned c = 0; c < source.channels; ++c) {
                auto x = [&](int j) -> float { return source.pcm[j*source.channels+c]; };
                int end = i+span-1;
                double join = x(i)-x(end);
                double a = join - (x(end)-x(end-1));
                double b = join - (x(i+1)-x(i));
                cost += a*a + b*b;
            }
            if (cost < best) {
                best = cost;
                result = i;
            }
        }
        return result;
    }

    template<class Source>
    static bool matched(const Source& source, int first, int limit) {
        if (limit-first < 4) return false;
        for (unsigned c = 0; c < source.channels; ++c) {
            auto x = [&](int i) -> float { return source.pcm[i*source.channels+c]; };
            float before = x(limit-1) - x(limit-2);
            float across = x(first) - x(limit-1);
            float after = x(first+1) - x(first);
            float tolerance = 0.0001f + 0.1f * std::abs(across);
            if (std::abs(across-before) > tolerance || std::abs(across-after) > tolerance) return false;
        }
        return true;
    }
};

} // namespace Basis
