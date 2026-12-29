// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "varispeed.hpp"
#include "../dep/dr_wav.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>

namespace Basis {

// The audio thread is the sole writer. Rack can save the patch concurrently.
// Publish a frame count only after both channels and the peak are ready.
struct Reel {
    enum { channels = 2, capacity = 2880000, block = 256 };
    // Keep storage stationary. Capturing the rolling input only changes
    // the origin of the logical tape, including for playback and WAV export.
    struct Storage {
        std::unique_ptr<std::atomic<float>[]> data{new std::atomic<float>[capacity * 2]};
        std::atomic<int> origin{0};
        int physical(int frame) const {
            int p = origin.load(std::memory_order_relaxed) + frame;
            return p < capacity ? p : p-capacity;
        }
        std::atomic<float>& operator[](int i) const {
            return data[2*physical(i/2) + (i&1)];
        }
    } pcm;
    std::atomic<float> peaks[capacity / block];
    std::atomic<int> frames{0}, rate{48000};
    std::atomic<unsigned> revision{0};

    Reel() {
        for (auto& peak : peaks) peak = 0;
    }

    void begin(int hz) {
        frames = 0;
        pcm.origin = 0;
        rate = hz;
        ++revision;
    }

    // Retrospective capture runs on the spare reel. Never copy a take in process().
    int next = 0, available = 0;
    void roll(float l, float r, int hz) {
        if (rate != hz || !available) {
            begin(hz);
            next = available = 0;
        }
        write(next, l, r, false);
        if (++next == capacity) next = 0;
        if (available < capacity) ++available;
    }

    void keep(int length) {
        length = std::min(length, available);
        pcm.origin = (next + capacity - length) % capacity;
        frames = length;
        ++revision;
        available = 0;
    }

    StereoFrame layer(int i, StereoFrame in, float retention) const {
        return {in.left + retention*pcm[2*i], in.right + retention*pcm[2*i+1]};
    }

    void write(int i, float l, float r, bool overwrite) {
        pcm[2*i] = std::max(-2.f, std::min(2.f, l));
        pcm[2*i+1] = std::max(-2.f, std::min(2.f, r));
        int physical = pcm.physical(i);
        auto& peak = peaks[physical / block];
        float previous = physical % block && i ? peak.load() : 0;
        peak = std::max(previous, std::max(std::abs(l), std::abs(r)));
        if (!overwrite) frames = i + 1;
    }

    bool save(const std::string& path) const {
        drwav_data_format format = {drwav_container_riff, DR_WAVE_FORMAT_IEEE_FLOAT,
                                     2, unsigned(rate.load()), 32};
        drwav file;
        int count = frames.load();
        if (!count || !drwav_init_file_write(&file, path.c_str(), &format, nullptr)) return false;
        float buffer[2048];
        bool ok = true;
        for (int i = 0; i < count && ok; i += 1024) {
            int n = std::min(1024, count - i);
            for (int j = 0; j < 2*n; ++j) buffer[j] = pcm[2*i+j];
            ok = drwav_write_pcm_frames(&file, n, buffer) == unsigned(n);
        }
        return drwav_uninit(&file) == DRWAV_SUCCESS && ok;
    }

    bool load(const std::string& path) {
        drwav file;
        if (!drwav_init_file(&file, path.c_str(), nullptr)) return false;
        bool ok = file.channels == 2 && file.sampleRate && file.totalPCMFrameCount > 0
            && file.totalPCMFrameCount <= capacity;
        if (ok) {
            begin(file.sampleRate);
            float buffer[2048];
            while (auto n = drwav_read_pcm_frames_f32(&file, 1024, buffer))
                for (unsigned i = 0; i < n; ++i) write(frames, buffer[2*i], buffer[2*i+1], false);
            ok = unsigned(frames.load()) == file.totalPCMFrameCount;
        }
        drwav_uninit(&file);
        return ok;
    }
};

// Retain at most 2 ms at 192 kHz. On early punch-out, taper only the
// frames already written back to the previous pass. Never touch the suffix.
struct PunchOut {
    enum { capacity = 384 };
    StereoFrame original[capacity]{};

    void remember(const Reel& reel, int i) {
        original[i % capacity] = {reel.pcm[2*i], reel.pcm[2*i+1]};
    }

    void finish(Reel& reel, int head, float fadeMs) {
        if (head >= reel.frames || fadeMs <= 0) return;
        int frames = std::min(head, std::min(int(capacity), int(reel.rate * 0.001f * std::min(2.f, fadeMs))));
        for (int i = head - frames; i < head; ++i) {
            float t = float(head-1-i) / frames;
            float wet = t*t*(3-2*t);
            auto dry = original[i % capacity];
            reel.write(i, dry.left + wet * (reel.pcm[2*i] - dry.left),
                          dry.right + wet * (reel.pcm[2*i+1] - dry.right), true);
        }
    }
};

enum TapeStock { Studio, ReelToReel, Cassette, Dictaphone };

struct TapeTone {
    double phase = 0;
    struct Channel {
        float low = 0, bass = 0, sub = 0;
        float previous = 0, root = 1, last = 0, older = 0;
        float process(float x, float drive, float cutoff, float bump, float color) {
            low += cutoff * (x - low);
            bass += bump * (x - bass);
            sub += 0.25f * bump * (x - sub);
            float hot = 1 + (5 + color*2) * drive;
            float input = hot * (low + (0.6f+color*0.35f) * (bass - sub) - color*sub);
            // Average the soft clipper x/sqrt(1+x²) over the line between
            // samples. Rationalizing the integral avoids dividing by tiny steps.
            float nextRoot = std::sqrt(1 + input * input);
            float wet = (input + previous) / (root + nextRoot);
            previous = input;
            root = nextRoot;
            // Roll off the top octave as the head is driven harder.
            float filtered = (older + 2 * last + wet) * 0.25f;
            older = last;
            last = wet;
            float output = wet + drive * drive * (filtered - wet);
            float makeup = 1 / std::sqrt(1 + 3 * drive);
            return x + drive * (makeup * output - x);
        }
    } left, right;

    double motion(float dt, float amount, int stock = Studio) {
        const float instability[] = {1, 1.15f, 1.7f, 2.6f};
        amount *= instability[stock];
        if (!amount) return 1;
        phase += dt * 6.283185307179586;
        if (phase >= 62.83185307179586) phase -= 62.83185307179586;
        return 1 + amount * (0.022 * std::sin(0.7*phase + 0.55*std::sin(0.2*phase))
            + 0.004 * std::sin(6.3*phase + 0.8*std::sin(0.9*phase)) + 0.002 * std::sin(11.1*phase));
    }

    StereoFrame process(StereoFrame x, float drive, float speed, float dt, int stock = Studio) {
        const float character[] = {0, 0.18f, 0.36f, 0.65f};
        drive += (1-drive)*character[stock];
        if (!drive) return x;
        const float bandwidth[] = {15000, 12300, 7200, 2900};
        const float bass[] = {120, 92, 160, 640};
        const float color[] = {0, 0.12f, 0.38f, 1};
        float cutoff = 1 - std::exp(-6.2831853f * (500 + bandwidth[stock] * std::min(1.f, std::abs(speed))) * dt);
        float bump = 1 - std::exp(-6.2831853f * bass[stock] * dt);
        return {left.process(x.left, drive, cutoff, bump, color[stock]), right.process(x.right, drive, cutoff, bump, color[stock])};
    }
};

// The record amplifier acts on the sum, so the stock is printed again
// each time the tape comes around. Studio is a unity path at zero Drive.
struct RecordAmp {
    StereoFrame low{}, bass{};
    StereoFrame print(StereoFrame in, int stock, float drive, float dt) {
        if (stock == Studio && !drive) return in;
        const float bandwidth[] = {19000, 14800, 8400, 3300};
        const float rumble[] = {5, 24, 55, 275};
        const float bias[] = {0, 0.5f, 0.9f, 1.45f};
        float top = 1 - std::exp(-6.2831853f * bandwidth[stock] * dt);
        float bottom = 1 - std::exp(-6.2831853f * rumble[stock] * dt);
        float k = bias[stock] + drive * 2;
        auto channel = [&](float x, float& highCut, float& lowCut) {
            highCut += top * (x-highCut);
            lowCut += bottom * (highCut-lowCut);
            float v = highCut-lowCut;
            return v / std::sqrt(1 + k*k*v*v);
        };
        return {channel(in.left, low.left, bass.left), channel(in.right, low.right, bass.right)};
    }
};

// Length covers sixteen octaves. Reserve the minimum for a single frame.
inline float windowSize(float knob) {
    return (std::exp2(16.f * knob) - 1) / 65535.f;
}
inline float lengthKnob(float fraction) {
    return std::log2(1 + 65535.f * fraction) / 16;
}

} // namespace Basis
