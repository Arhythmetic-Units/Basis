// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "style.hpp"

#include <algorithm>
#include <cmath>

namespace Basis {

// Centers in Rack pixels, shared by the controls, meters and legends.
struct Layout {
    static rack::Vec mainKnob(int i) { return {39.f + 72.f * (i % 2), 55.f + 75.f * (i / 2)}; }
    static rack::Vec smallKnob(int i) { return {28.f + 47.f * i, 198.f}; }
    static rack::Vec toggle(int i) { return {21.f + 36.f * i, 251.f}; }
    static rack::Vec cv(int i) { return {21.f + 36.f * i, 298.f}; }
    static rack::Vec extraKnob(int i) {
        if (i < 4) return {189.f + 72.f * (i % 2), 54.f + 75.f * (i / 2)};
        return {171.f + 36.f * (i - 4), 198.f};
    }
    static rack::Vec extraCv(int i) { return {171.f + 36.f * (i % 4), 298.f + 42.f * (i / 4)}; }
    static rack::Vec port(int i) { return {21.f + 36.f * i, 340.f}; }
};

struct Pascal {
    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;

        void draw(const DrawArgs& args) override {
            Face face(args.vg, dark, box.size.x, "PASCAL");
            const auto ink = face.ink;
            const auto accent = face.accent;
            const auto paper = face.paper;
            for (float x : {97.f, 203.f}) {
                for (int i = 0; i < 3; ++i) {
                    float h = 2 + 1.5f * i;
                    face.rect(x + (x < 150 ? 4 : -4) * i - 1, 11 - h, 2, 2 * h, 1, accent);
                }
            }
            face.group(3, 21, 144, 147);
            face.group(3, 171, 144, 100);
            face.rect(9, 229, 132, 1, 0, face.line);
            face.cvBank();
            face.group(153, 21, 144, 147);
            face.group(153, 171, 144, 100);
            face.rect(154, 228, 142, 42, 4, nvgRGB(7, 13, 21));
            for (int i = 0; i < 4; ++i) {
                const float x = Layout::extraKnob(4 + i).x;
                face.rect(x - 13, 242.5f, 26, 1, 0, nvgRGB(153, 174, 193));
                for (int j = 1; j <= 6; ++j) {
                    face.rect(x - 10, 242.5f - 2*j, 20, 1.25f, 0, nvgRGB(18, 53, 60));
                    face.rect(x - 10, 242.5f + 2*j, 20, 1.25f, 0, nvgRGB(54, 40, 30));
                }
            }
            face.group(153, 274, 144, 89);
            face.rect(162, 315, 52, 1, 0, face.mod);
            face.rect(236, 315, 52, 1, 0, face.mod);
            face.label(225, 315, "CV", 8.5f, face.mod);
            const char* extra[] = {"Side HP", "Gap", "Drive", "Tone", "Bands", "Low", "Mid", "High"};
            const char* extraCv[] = {"HP", "GAP", "DRIVE", "TONE", "BANDS", "LOW", "MID", "HIGH"};
            const char* meter[] = {"Full", "Low", "Mid", "High"};
            for (int i = 0; i < 8; ++i) {
                const auto c = Layout::extraKnob(i);
                face.label(c.x, c.y + (i < 4 ? 31 : 22), extra[i], i < 4 ? 11.5f : 11.f, ink);
                const auto jack = Layout::extraCv(i);
                face.label(jack.x, jack.y + (i < 4 ? -17 : 17), extraCv[i], 9.5f, face.mod);
                if (i >= 4) face.label(c.x, 262, meter[i - 4], 9.5f, nvgRGB(217, 229, 242));
            }
            face.rect(76, 323, 71, 40, 5, ink);
            const char* knobs[] = {"Threshold", "Makeup", "Input Gain", "Mix"};
            const char* small[] = {"Attack", "Release", "Ratio"};
            const char* upper[] = {"Auto", "Soft", "Up", "Expand"};
            const char* lower[] = {"Manual", "Hard", "Down", "Comp"};
            const char* cv[] = {"THR", "RATIO", "GAIN", "MIX"};
            const char* ports[] = {"IN", "SIDE", "ENV", "OUT"};
            for (int i = 0; i < 3; ++i)
                face.label(Layout::smallKnob(i).x, 220, small[i], 11, ink);
            for (int i = 0; i < 4; ++i) {
                auto c = Layout::mainKnob(i);
                face.label(c.x, c.y + 28, knobs[i], 11.5f, ink);
                float x = Layout::toggle(i).x;
                face.label(x, 236, upper[i], 9.5f, ink);
                face.label(x, 265, lower[i], 9.5f, ink);
                face.label(Layout::cv(i).x, 281, cv[i], 9.5f, face.mod);
                face.label(Layout::port(i).x, 357, ports[i], 10, i < 2 ? ink : paper);
            }
        }
    };

};

// The knob pointer stays at the manual setting. The outer scale follows CV.
struct PascalDisplay : rack::widget::TransparentWidget {
    rack::engine::Light* meters;
    rack::engine::Light* positions;

    PascalDisplay(rack::engine::Light* meters, rack::engine::Light* positions)
        : meters(meters), positions(positions) {
        box.size = {300, 380};
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        nvgSave(vg);
        const bool dark = rack::settings::preferDarkPanels;
        const auto idle = dark ? nvgRGB(65, 76, 91) : nvgRGB(165, 179, 191);
        const auto active = dark ? cyan() : nvgRGB(0, 136, 154);
        const auto mod = dark ? pink() : nvgRGB(190, 28, 115);
        for (int i = 0; i < 8; ++i) {
            const bool patched = positions && positions[i + 8].getBrightness() > 0.f;
            if (i >= 4 && !patched) continue;
            const auto c = Layout::extraKnob(i);
            const float value = positions ? positions[i].getBrightness() : 0.5f;
            nvgSave(vg);
            nvgTranslate(vg, c.x, c.y);
            const float sweep = 0.83f * M_PI;
            if (i < 4) {
                nvgLineCap(vg, NVG_ROUND);
                nvgStrokeWidth(vg, 2.f);
                for (int tick = 0; tick <= 20; ++tick) {
                    const float t = tick / 20.f;
                    const float start = i == 3 ? 0.5f : 0.f;
                    const bool lit = t >= std::min(start, value) && t <= std::max(start, value);
                    const float angle = (2.f * t - 1.f) * sweep;
                    nvgBeginPath(vg);
                    nvgMoveTo(vg, 25 * std::sin(angle), -25 * std::cos(angle));
                    const float end = tick == 0 || tick == 20 || tick % 5 ? 27.f : 29.f;
                    nvgLineTo(vg, end * std::sin(angle), -end * std::cos(angle));
                    nvgStrokeColor(vg, lit ? (patched ? mod : active) : idle);
                    nvgStroke(vg);
                }
            }
            if (patched) {
                nvgRotate(vg, (2.f * value - 1.f) * sweep);
                nvgBeginPath(vg);
                nvgCircle(vg, 0, i < 4 ? -26.f : -16.f, 2.1f);
                nvgFillColor(vg, mod);
                nvgFill(vg);
            }
            nvgRestore(vg);
        }
        // Signed gain, six 2 dB segments on either side of unity.
        const float example[] = {-0.5f, -0.83f, 0.67f, 0.33f};
        for (int i = 0; i < 4; ++i) {
            const float x = Layout::extraKnob(4 + i).x;
            for (int sign : {-1, 1}) {
                const float level = meters ? meters[2*i + (sign > 0)].getBrightness() : sign * example[i];
                if (level <= 0.f) continue;
                const auto color = sign > 0 ? cyan() : nvgRGB(255, 169, 65);
                for (int j = 0; j < 6; ++j) {
                    const float brightness = rack::math::clamp(6 * level - j, 0.f, 1.f);
                    if (brightness == 0.f) break;
                    nvgBeginPath(vg);
                    nvgRect(vg, x - 10, 242.5f - sign * 2 * (j + 1), 20, 1.25f);
                    nvgFillColor(vg, nvgTransRGBAf(color, brightness));
                    nvgFill(vg);
                }
            }
        }
        nvgRestore(vg);
    }
};

template <typename Design>
struct ThemedPanel : rack::widget::FramebufferWidget {
    typename Design::Artwork* artwork = new typename Design::Artwork;

    explicit ThemedPanel(float width = 150) {
        box.size = {width, 380};
        artwork->box.size = box.size;
        addChild(artwork);
        auto* border = new rack::app::PanelBorder;
        border->box.size = box.size;
        addChild(border);
    }

    void step() override {
        const bool dark = rack::settings::preferDarkPanels;
        const float scale = APP->window->pixelRatio < 2.f ? 2.f : 1.f;
        if (dark != artwork->dark || oversample != scale) {
            artwork->dark = dark;
            oversample = scale;
            setDirty();
        }
        rack::widget::FramebufferWidget::step();
    }
};

using Panel = ThemedPanel<Pascal>;

}  // namespace Basis
