// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "panel.hpp"

#include <algorithm>
#include <cmath>

namespace Basis {

struct Kirchhoff {
    static float center(int i) { return 40.f + 76.f * (i == 4 ? 5 : i); }
    static constexpr float bus = 344;
    static rack::Vec pair(int i, int side, float y) {
        return {center(i) + (side ? 17.f : -17.f), y};
    }
    static rack::Vec fader(int i) { return {center(i) - 18, 222}; }

    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;
        void draw(const DrawArgs& args) override {
            Face face(args.vg, dark, box.size.x, "KIRCHHOFF");
            const auto ink = face.ink;
            const auto accent = face.accent;
            const auto paper = face.paper;
            // Four traces meet at each junction beside the title.
            for (float x : {167.f, 298.f}) {
                float start = x < 232 ? 19 : x;
                face.rect(start, 11.5, 148, 1, 0, accent);
                face.rect(x - 1, 6, 2, 12, 1, accent);
                face.rect(x - 3, 9, 6, 6, 3, accent);
            }
            const char* channels[] = {"1", "2", "3", "4"};
            for (int i = 0; i < 5; ++i) {
                float x = center(i);
                face.group(x - 36, 21, 73, 340);
                auto channel = stripColor(i);
                face.rect(x - 30, 21, 60, 2, 1, channel);
                for (int j = -4; j <= 4; ++j)
                    face.rect(fader(i).x + 11, 221.5f + j * 8, j ? 4 : 8, 1, 0, j ? ink : accent);
                if (i == 4) break;
                face.label(x - 17, 29, "L/M", 10, ink);
                face.label(x + 17, 29, "R", 10, ink);
                face.rect(x - 7, 41, 14, 15, 4, channel);
                face.label(x, 48, channels[i], 12, nvgRGB(10,12,16));
                face.label(x - 28, 91, "L", 10, ink);
                face.label(x + 28, 91, "R", 10, ink);
                face.label(x, 116, "Pan", 11, ink);
                face.label(x - 17, 165, "Width", 10.5, ink);
                face.label(x + 17, 165, "Send", 10.5, ink);
                face.label(x + 23, 185, "SOLO", 9.5, ink);
                face.label(x + 23, 228, "MUTE", 9.5, ink);
                face.rect(x - 33, 269, 23, 1, 0, face.mod);
                face.rect(x + 10, 269, 23, 1, 0, face.mod);
                face.label(x, 269, "CV", 9, face.mod);
                face.label(x - 17, 283, "PAN", 9.5, face.mod);
                face.label(x + 17, 283, "LEVEL", 9.5, face.mod);
                face.label(x - 17, 325, "WIDTH", 9.5, face.mod);
                face.label(x + 17, 325, "SEND", 9.5, face.mod);
            }
            face.group(bus - 36, 21, 73, 340);
            face.rect(bus - 30, 21, 60, 2, 1, accent);
            face.label(bus, 34, "MIX BUS", 12, accent);
            face.label(bus, 116, "Drive", 11, ink);
            face.label(bus, 165, "Crosstalk", 11, ink);
            face.label(bus, 221, "Glue", 11, ink);
            face.label(bus, 239, "CORRELATION", 9, ink);
            face.label(bus - 25, 263, "-1", 9, ink);
            face.label(bus, 263, "0", 9, ink);
            face.label(bus + 25, 263, "+1", 9, ink);
            face.label(bus - 17, 283, "DRIVE", 9.5, face.mod);
            face.label(bus + 17, 283, "XTALK", 9.5, face.mod);
            face.label(bus, 325, "GLUE", 9.5, face.mod);
            const float x = center(4);
            face.rect(x - 34, 24, 68, 42, 5, ink);
            face.label(x, 30, "L   SEND   R", 10, paper);
            face.label(x, 80, "L  RETURN  R", 10, ink);
            face.label(x, 165, "Return", 11, ink);
            face.label(x + 12, 181, "L", 9, ink);
            face.label(x + 24, 181, "R", 9, ink);
            face.label(x, 272, "MASTER", 11, accent);
            face.rect(x - 34, 292, 68, 66, 5, ink);
            face.label(x, 305, "MAIN", 12, paper);
            face.label(x - 17, 348, "L", 10, paper);
            face.label(x + 17, 348, "R", 10, paper);
        }
    };
};

template<int Size>
struct MixDial : Dial<Size> {
    rack::engine::Light* position = nullptr;
    rack::engine::Input* cv = nullptr;
    void drawLayer(const rack::widget::Widget::DrawArgs& args, int layer) override {
        if (layer != 1 || !cv || !cv->isConnected()) return;
        float a = this->minAngle + (this->maxAngle - this->minAngle) * position->getBrightness();
        float r = Size * 0.5f;
        auto* vg = args.vg;
        nvgBeginPath(vg);
        nvgCircle(vg, r + (r - 1) * std::sin(a), r - (r - 1) * std::cos(a), 2.3f);
        nvgFillColor(vg, pink());
        nvgFill(vg);
        nvgStrokeColor(vg, nvgRGB(12, 9, 18));
        nvgStrokeWidth(vg, 0.8f);
        nvgStroke(vg);
    }
};

struct BusDisplay : rack::widget::TransparentWidget {
    rack::engine::Light* peaks = nullptr;
    rack::engine::Light* correlation = nullptr;

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        nvgLineCap(vg, NVG_ROUND);
        nvgStrokeWidth(vg, 4);
        for (int i = 0; i < 4; ++i) {
            float start = (i - 2) * M_PI_2 + 0.12f;
            float level = peaks ? peaks[i].getBrightness() : 0;
            float fraction = rack::clamp(1.f + 0.5f * std::log10(std::max(level, 0.001f)), 0.f, 1.f);
            auto arc = [&](float amount, NVGcolor color) {
                nvgBeginPath(vg);
                nvgArc(vg, 32, 32, 27, start, start + amount * (M_PI_2 - 0.24f), NVG_CW);
                nvgStrokeColor(vg, color);
                nvgStroke(vg);
            };
            arc(1, nvgRGB(55, 63, 76));
            if (fraction > 0) arc(fraction, stripColor(i));
        }
        float value = correlation ? correlation->getBrightness() : 0.5f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 2, 200, 60, 10, 4);
        nvgFillColor(vg, nvgRGB(9, 13, 19));
        nvgFill(vg);
        for (int i = 0; i <= 16; ++i) {
            NVGcolor color = i < 8 ? nvgRGB(255, 149, 80) : cyan();
            nvgBeginPath(vg);
            nvgRect(vg, 5 + 3.25f * i, 202, 2, 6);
            nvgFillColor(vg, i == int(std::round(value * 16)) ? color : nvgTransRGBA(color, 60));
            nvgFill(vg);
        }
    }
};

struct MixFader : rack::app::SliderKnob {
    rack::engine::Light* position = nullptr;
    NVGcolor color = cyan();
    MixFader() {
        box.size = {22, 80};
        speed = 2;
    }
    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        auto* pq = getParamQuantity();
        const float y = 72 - 64 * (pq ? pq->getScaledValue() : 0.5f);
        auto rect = [&](float x, float top, float w, float h, float r, NVGcolor color) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, top, w, h, r);
            nvgFillColor(vg, color);
            nvgFill(vg);
        };
        rect(8, 4, 6, 72, 3, nvgRGB(85,85,85));
        rect(9, 5, 4, 70, 2, nvgRGB(8,8,8));
        const float effective = position ? position->getBrightness() : (72 - y) / 64;
        if (effective > 0) rect(9, 72 - 64 * effective, 4, 64 * effective, 2, color);
        rect(1, y - 5, 20, 14, 3, nvgRGBA(0,0,0,80));
        rect(1, y - 7, 20, 14, 3, nvgRGB(8,8,8));
        rect(2, y - 6, 18, 12, 2, nvgRGB(62,62,62));
        rect(2, y - 6, 18, 2, 1, nvgRGB(130,130,130));
        rect(2, y - 1, 18, 2, 0, nvgRGB(255,255,255));
    }
};

struct PeakMeter : rack::widget::TransparentWidget {
    rack::engine::Light* peak;
    rack::engine::Light* hold;
    PeakMeter(rack::Vec center, rack::engine::Light* light, rack::engine::Light* held) : peak(light), hold(held) {
        box.size = {9, 68};
        box.pos = center.minus(box.size.div(2));
    }
    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, 0, 0, 9, 68, 2);
        nvgFillColor(args.vg, nvgRGB(8,12,14));
        nvgFill(args.vg);
    }
    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        const float db = peak ? 20 * std::log10(std::max(peak->getBrightness(), 1e-5f)) : -100;
        const float heldDb = hold ? 20 * std::log10(std::max(hold->getBrightness(), 1e-5f)) : -100;
        const int marker = std::min(15, int(std::floor(heldDb / 3)) + 13);
        for (int i = 0; i < 16; ++i) {
            auto color = i >= 14 ? nvgRGB(255,76,50) :
                         i >= 12 ? nvgRGB(255,196,50) : nvgRGB(70,231,158);
            nvgBeginPath(args.vg);
            nvgRect(args.vg, 1.5, 63 - i * 4, 6, 3);
            nvgFillColor(args.vg, db >= 3 * (i - 13) ? color : nvgTransRGBA(color, 45));
            nvgFill(args.vg);
            if (i == marker) {
                nvgBeginPath(args.vg);
                nvgRect(args.vg, 1, 63 - i * 4, 7, 1);
                nvgFillColor(args.vg, nvgRGB(255,255,255));
                nvgFill(args.vg);
            }
        }
    }
};
}  // namespace Basis
