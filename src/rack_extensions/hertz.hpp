// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "panel.hpp"

#include <cmath>

namespace Basis {

struct HertzPanel {
    static rack::Vec drive() { return {22, 43}; }
    static rack::Vec accent() { return {128, 43}; }
    static rack::Vec damp() { return {22, 91}; }
    static rack::Vec strike() { return {128, 91}; }
    static rack::Vec melt() { return {75, 73}; }
    static rack::Vec main(int i) { return {39.f + 72 * i, 157}; }
    static rack::Vec small(int i) { return {28.f + 47 * i, 228}; }
    static rack::Vec port(int i, bool cv) { return {17.f + 29 * i, cv ? 298.f : 340.f}; }
    static rack::Vec radial(int i, float radius) {
        const float angle = (i - 12) * (0.83f * M_PI / 12);
        return melt().plus(rack::Vec(std::sin(angle), -std::cos(angle)).mult(radius));
    }

    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;

        void draw(const DrawArgs& args) override {
            Face face(args.vg, dark, box.size.x, "HERTZ");
            const auto ink = face.ink;
            const auto accent = face.accent;
            const auto paper = face.paper;
            auto* vg = args.vg;
            face.group(3, 21, 144, 102);
            face.group(3, 126, 144, 144);
            face.cvBank();
            face.rect(60, 323, 88, 40, 5, ink);
            nvgBeginPath(vg);
            for (float sign : {-1.f, 1.f}) {
                nvgMoveTo(vg, 75 + sign * 55, 15);
                nvgLineTo(vg, 75 + sign * 47, 7);
                nvgLineTo(vg, 75 + sign * 37, 7);
            }
            nvgStrokeColor(vg, accent);
            nvgStrokeWidth(vg, 2);
            nvgStroke(vg);
            nvgBeginPath(vg);
            for (int i = 0; i <= 24; ++i) {
                auto a = radial(i, 34), b = radial(i, i % 6 ? 36 : 39);
                nvgMoveTo(vg, a.x, a.y);
                nvgLineTo(vg, b.x, b.y);
            }
            nvgStrokeWidth(vg, 1.2f);
            nvgStroke(vg);
            face.label(75, 109, "Melt", 11.5f, ink);
            face.label(main(0).x, 186, "Cutoff", 11.5f, ink);
            face.label(main(1).x, 186, "Resonance", 11.5f, ink);
            const char* trims[] = {"Gain", "FM", "Depth"};
            for (int i = 0; i < 3; ++i)
                face.label(small(i).x, 254, trims[i], 11, ink);
            face.label(drive().x, 64, "Drive", 10, ink);
            face.label(HertzPanel::accent().x, 64, "Accent", 10, ink);
            face.label(damp().x, 112, "Damp", 10, ink);
            face.label(strike().x, 112, "STRIKE", 9, face.mod);
            face.label(75, 28, "ACID", 10, accent);
            const char* cv[] = {"V/OCT", "FM", "RES", "VCA", "MELT"};
            const char* ports[] = {"IN A", "IN B", "LP", "BP", "HP"};
            for (int i = 0; i < 5; ++i) {
                face.label(port(i, true).x, 281, cv[i], 8.f, face.mod);
                face.label(port(i, false).x, 357, ports[i], 10, i < 2 ? ink : paper);
            }
        }
    };
};

}  // namespace Basis
