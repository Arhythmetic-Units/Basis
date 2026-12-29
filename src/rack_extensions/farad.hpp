// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "panel.hpp"
#include "frame_sweep.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace Basis {

struct FaradPanel {
    static rack::Vec main(int i) { return {30.f + 50 * i, 121}; }
    static rack::Vec trim(int i) { return {24.f + 39 * i, 185}; }
    static rack::Vec charge() { return {181, 183}; }
    static rack::Vec port(int i, bool cv) { return {18.f + 29 * i, cv ? 298.f : 340.f}; }
    static rack::Vec mode() { return {24, 245}; }
    static rack::Vec button() { return {183, 242}; }
    static rack::Vec select(int i) { return {60.f + 31 * i, 240}; }

    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;

        void draw(const DrawArgs& args) override {
            Face f(args.vg, dark, box.size.x, "FARAD");
            f.rect(3, 21, 204, 70, 5, screenBackground());
            const auto grid = nvgRGB(35, 47, 61);
            for (int i = 0; i <= 8; ++i) f.rect(10 + 23.5f * i, 39, 0.6f, 44, 0, grid);
            for (int i = 0; i <= 4; ++i) f.rect(10, 39 + 11 * i, 188, 0.6f, 0, grid);
            f.label(25, 30, "BASE", 8.5f, nvgRGB(166, 181, 203));
            f.label(58, 30, "ENV", 8.5f, cyan());
            f.label(85, 30, "LAG", 8.5f, pink());
            f.label(124, 30, "CHARGE", 8.5f, stripColor(3));
            f.rect(149, 27, 50, 6, 2, grid);
            f.group(3, 94, 204, 64);
            f.group(3, 161, 204, 110);
            f.rect(9, 219, 192, 1, 0, f.line);
            f.group(3, 274, 204, 46);
            f.rect(12, 315, 82, 1, 0, f.mod);
            f.rect(116, 315, 82, 1, 0, f.mod);
            f.label(105, 315, "CV", 8.5f, f.mod);
            f.rect(61, 323, 146, 40, 5, f.ink);
            const char* stages[] = {"Attack", "Decay", "Sustain", "Release"};
            const char* trims[] = {"Rise", "Time", "Fall", "Velocity"};
            const char* modes[] = {"ADSR", "AD", "Loop", "Gated"};
            for (int i = 0; i < 4; ++i) {
                f.label(main(i).x, 149, stages[i], 10.5f, f.ink);
                f.label(trim(i).x, 209, trims[i], 10, f.ink);
                f.label(select(i).x, 254, modes[i], 9, f.ink);
            }
            f.label(charge().x, 211, "Charge", 10.5f, f.accent);
            f.label(mode().x, 264, "Mode", 9, f.ink);
            f.label(button().x, 262, "Fire", 9, f.ink);
            const char* cv[] = {"A", "D", "S", "R", "TIME", "VEL", "CHG"};
            const char* ports[] = {"GATE", "TRIG", "ENV", "LAG", "DIFF", "±5", "EOC"};
            for (int i = 0; i < 7; ++i) {
                f.label(port(i, true).x, 281, cv[i], 9, f.mod);
                f.label(port(i, false).x, 357, ports[i], 9, i < 2 ? f.ink : f.paper);
            }
        }
    };
};

// Publish each complete column in one atomic write. The audio thread never
// waits for a frame, including when the module is offscreen.
struct FaradHistory {
    // Keep the original 150 px/s sweep. A whole number of dash periods
    // in the ring keeps the reference aligned to the signal across wraps.
    enum { Scale = 8, Dash = 5 * Scale, Rate = FrameSweep::Rate, Size = 205 * Scale, Visible = 188 * Scale + 1 };
    std::atomic<unsigned> columns[Size]{};
    std::atomic<uint64_t> head{0};
    double elapsed = 0;

    void push(double dt, double base, double env, double lag, double charge) {
        elapsed += dt;
        if (elapsed < 1. / Rate) return;
        elapsed -= 1. / Rate;
        const auto i = head.load(std::memory_order_relaxed);
        columns[i % Size].store(unsigned(255 * base) | (unsigned(255 * env) << 8)
            | (unsigned(255 * lag) << 16) | (unsigned(255 * charge) << 24), std::memory_order_relaxed);
        head.store(i + 1, std::memory_order_release);
    }
};

struct FaradScope : rack::widget::TransparentWidget {
    FaradHistory* history;
    FrameSweep sweep;
    explicit FaradScope(FaradHistory* h) : history(h) { box.size = {210, 92}; }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        constexpr int size = FaradHistory::Visible;
        constexpr int scale = FaradHistory::Scale;
        unsigned data[size];
        const double cursor = history ? sweep.advance(history->head.load(std::memory_order_acquire),
            APP->window->getFrameTime()) : 0;
        const auto end = uint64_t(std::ceil(cursor));
        const float offset = (end - cursor) / scale;
        const int first = int(end % FaradHistory::Size) + FaradHistory::Size - size;
        for (int i = 0; i < size; ++i) {
            if (history) {
                data[i] = history->columns[(first + i) % FaradHistory::Size].load(std::memory_order_relaxed);
            } else {
                // Static example in the module browser.
                const float x = (i % (64 * scale)) / float(scale);
                const float env = std::min(x / 12.f, (64 - x) / 52.f);
                const float lag = std::min(x / 24.f, (76 - x) / 65.f);
                data[i] = unsigned(255 * std::min(x / 5.f, (64 - x) / 60.f))
                    | (unsigned(255 * env) << 8) | (unsigned(255 * lag) << 16) | (162u << 24);
            }
        }
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 149, 27, 50.f * (data[size - 1] >> 24) / 255, 6, 2);
        nvgFillColor(vg, stripColor(3));
        nvgFill(vg);
        const NVGcolor colors[] = {nvgRGB(166, 181, 203), cyan(), pink()};
        for (int j : {0, 2, 1}) {
            nvgBeginPath(vg);
            for (int i = 0; i < size; ++i) {
                const float y = 83 - 44.f * ((data[i] >> (8 * j)) & 255) / 255;
                const float x = 10 + offset + i / float(scale);
                const int dash = (first + i) % FaradHistory::Dash;
                if (!i || (!j && !dash)) nvgMoveTo(vg, x, y);
                else if (j || dash <= 2 * scale) nvgLineTo(vg, x, y);
            }
            nvgStrokeColor(vg, colors[j]);
            nvgStrokeWidth(vg, j ? 1.5f : 1.f);
            nvgStroke(vg);
        }
        nvgRestore(vg);
    }
};

} // namespace Basis
