// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../plugin.hpp"
#include "brand.hpp"

#include <cmath>

namespace Basis {

inline NVGcolor screenBackground() { return nvgRGB(12, 12, 16); }
inline NVGcolor screenGrid() { return nvgRGB(46, 46, 57); }
inline NVGcolor screenField() { return nvgRGB(39, 39, 45); }

inline NVGcolor cyan() { return nvgRGB(23, 232, 237); }
inline NVGcolor pink() { return nvgRGB(255, 106, 170); }
inline NVGcolor stripColor(int index) {
    const NVGcolor colors[] = {nvgRGB(111, 197, 255), pink(), nvgRGB(112, 233, 190),
                               nvgRGB(255, 179, 78), cyan()};
    return colors[index];
}

template <typename Light>
struct RingLight : Light {
    RingLight() {
        this->box.size = {4, 4};
        this->bgColor = nvgRGB(51, 60, 71);
    }
};

struct SignalLight : RingLight<rack::GrayModuleLightWidget> {
    SignalLight() {
        addBaseColor(cyan());
    }
};

// A common 300-degree sweep for the pointer, value arc and Rack's rotary input.
template <int Diameter>
struct Dial : rack::app::Knob {
    NVGcolor color = cyan();

    Dial() {
        box.size = {Diameter, Diameter};
        maxAngle = 0.83f * M_PI;
        minAngle = -maxAngle;
    }

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        auto* pq = getParamQuantity();
        const float angle = minAngle + (maxAngle - minAngle) * (pq ? pq->getScaledValue() : 0.5f);
        const float r = Diameter * 0.5f;
        nvgSave(vg);
        nvgTranslate(vg, r, r);
        nvgBeginPath(vg);
        nvgCircle(vg, 0, 0, r);
        nvgFillColor(vg, nvgRGB(3, 5, 9));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, 0, 0, r * 0.78f);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0, -r, 0, r,
            nvgRGB(57, 57, 65), nvgRGB(22, 22, 26)));
        nvgFill(vg);
        nvgLineCap(vg, NVG_ROUND);
        nvgStrokeWidth(vg, Diameter >= 30 ? 2.f : 1.4f);
        auto arc = [&](float end, NVGcolor stroke) {
            nvgBeginPath(vg);
            nvgArc(vg, 0, 0, r - 1, minAngle - 0.5f * M_PI, end - 0.5f * M_PI, NVG_CW);
            nvgStrokeColor(vg, stroke);
            nvgStroke(vg);
        };
        arc(maxAngle, nvgRGB(94, 94, 105));
        if (angle > minAngle) arc(angle, color);
        nvgRotate(vg, angle);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 0, -r * 0.38f);
        nvgLineTo(vg, 0, -r * 0.73f);
        nvgStrokeColor(vg, nvgRGB(250, 251, 255));
        nvgStroke(vg);
        nvgRestore(vg);
    }
};

// Static artwork is rendered into ThemedPanel's framebuffer.
struct Face {
    NVGcontext* vg;
    NVGcolor paper, ink, accent, mod, surface, line;

    void rect(float x, float y, float w, float h, float radius, NVGcolor color) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, radius);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }

    void group(float x, float y, float w, float h) {
        rect(x, y, w, h, 5, line);
        rect(x + 1, y + 1, w - 2, h - 2, 4, surface);
    }

    void label(float x, float y, const char* text, float size, NVGcolor color) {
        nvgFillColor(vg, color);
        nvgFontSize(vg, size);
        nvgText(vg, x, y, text, nullptr);
    }

    Face(NVGcontext* context, bool dark, float width, const char* name) : vg(context) {
        paper = dark ? nvgRGB(5, 5, 5) : nvgRGB(231, 231, 236);
        ink = dark ? nvgRGB(242, 242, 245) : nvgRGB(16, 16, 18);
        accent = dark ? cyan() : nvgRGB(0, 101, 113);
        mod = dark ? pink() : nvgRGB(150, 26, 94);
        surface = dark ? nvgRGB(24, 24, 28) : nvgRGB(250, 250, 252);
        line = dark ? nvgRGB(61, 61, 69) : nvgRGB(179, 179, 189);
        nvgSave(vg);
        rect(0, 0, width, 380, 4, paper);
        nvgSave(vg);
        nvgTranslate(vg, width / 2 - 48, 366);
        nvgScale(vg, 0.8f, 0.8f);
        nvgFillColor(vg, ink);
        PanelArtwork::brand_icon(vg);
        nvgTranslate(vg, 12.95f, 0.38f);
        PanelArtwork::brand_wordmark(vg);
        nvgRestore(vg);

        auto font = APP->window->loadFont(rack::asset::plugin(pluginInstance, "res/LiberationSans-Bold.ttf"));
        nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgSave(vg);
        nvgTranslate(vg, width / 2, 9);
        nvgTextLetterSpacing(vg, 1.5f);
        label(0, 0, name, 16, ink);

        // The site spectrum runs under the name. Keep the same span at every HP.
        const NVGcolor stops[] = {
            nvgRGB(255, 179, 78), pink(), nvgRGB(170, 135, 255),
            nvgRGB(111, 197, 255), nvgRGB(112, 233, 190), nvgRGB(225, 231, 125)
        };
        for (int i = 0; i < 5; ++i) {
            const float x = 12 * i - 30;
            nvgBeginPath(vg);
            nvgRect(vg, x, 8, 12, 2);
            nvgFillPaint(vg, nvgLinearGradient(vg, x, 8, x + 12, 8, stops[i], stops[i + 1]));
            nvgFill(vg);
        }
        nvgRestore(vg);
        nvgTextLetterSpacing(vg, 0);
    }

    ~Face() { nvgRestore(vg); }

    void cvBank() {
        group(3, 274, 144, 46);
        rect(12, 315, 52, 1, 0, mod);
        rect(86, 315, 52, 1, 0, mod);
        label(75, 315, "CV", 8.5f, mod);
    }
};

} // namespace Basis
