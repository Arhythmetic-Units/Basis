// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../plugin.hpp"
#include "brand.hpp"

#include <cmath>

namespace Basis {

inline NVGcolor cyan() { return nvgRGB(23, 232, 237); }
inline NVGcolor pink() { return nvgRGB(255, 115, 194); }
inline NVGcolor stripColor(int index) {
    const NVGcolor colors[] = {nvgRGB(108, 179, 255), pink(), nvgRGB(122, 221, 147),
                               nvgRGB(255, 187, 90), cyan()};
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
            nvgRGB(52, 56, 70), nvgRGB(22, 23, 31)));
        nvgFill(vg);
        nvgLineCap(vg, NVG_ROUND);
        nvgStrokeWidth(vg, Diameter >= 30 ? 2.f : 1.4f);
        auto arc = [&](float end, NVGcolor stroke) {
            nvgBeginPath(vg);
            nvgArc(vg, 0, 0, r - 1, minAngle - 0.5f * M_PI, end - 0.5f * M_PI, NVG_CW);
            nvgStrokeColor(vg, stroke);
            nvgStroke(vg);
        };
        arc(maxAngle, nvgRGB(82, 89, 105));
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
        paper = dark ? nvgRGB(5, 6, 9) : nvgRGB(226, 230, 236);
        ink = dark ? nvgRGB(244, 246, 250) : nvgRGB(17, 20, 28);
        accent = dark ? cyan() : nvgRGB(0, 101, 113);
        mod = dark ? pink() : nvgRGB(150, 26, 94);
        surface = dark ? nvgRGB(18, 20, 27) : nvgRGB(247, 248, 251);
        line = dark ? nvgRGB(52, 56, 68) : nvgRGB(181, 189, 200);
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
        nvgTextLetterSpacing(vg, 1);
        nvgSave(vg);
        nvgTranslate(vg, width / 2, 11);
        nvgScale(vg, 1.15f, 1);
        label(0, 0, name, 16, ink);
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
