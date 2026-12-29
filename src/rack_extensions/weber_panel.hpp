// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "panel.hpp"

#include <cmath>

namespace Basis {

struct WeberPanel {
    static rack::Vec transport(int i) { return {25.f + 38.f*i, 116}; }
    static rack::Vec column(int i, float y) { return {33.f + 58.f*i, y}; }
    static rack::Vec utility(int i) { return {28.f + 46.f*i, 278}; }
    static rack::Vec port(int i) { return {18.5f + 29.f*i, 332}; }

    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;

        void draw(const DrawArgs& args) override {
            Face face(args.vg, dark, box.size.x, "WEBER");
            const auto ink = face.ink;
            face.group(4, 21, 232, 120);
            face.group(4, 144, 232, 111);
            face.group(4, 258, 232, 47);
            face.rect(121, 311, 115, 51, 5, ink);
            for (int s : {-1, 1}) {
                for (int i = 0; i < 5; ++i) {
                    float h = 6 - 2 * std::abs(2 - i);
                    face.rect(119 + s * (43 + 4 * i), 11 - h, 2, 2 * h, 1, face.accent);
                }
            }
            const char* controls[] = {"Rec", "Dub", "Play", "Stop", "Loop", "Ping"};
            const char* knobs[] = {"Speed", "Position", "Length", "Drive"};
            const char* cv[] = {"LIN", "POS", "LEN", "DRV"};
            const char* utilities[] = {"Fade", "Wow", "Gain", "V/OCT", "LOOP"};
            const char* ports[] = {"L/M", "R", "TRIG", "PH", "PH", "EOC", "L/M", "R"};
            for (int i = 0; i < 6; ++i)
                face.label(transport(i).x, 132, controls[i], 10, ink);
            for (int i = 0; i < 4; ++i) {
                float x = column(i, 0).x;
                face.label(x, 183, knobs[i], 10.5f, ink);
                face.label(x, 247, cv[i], 9, face.mod);
                face.label(x - 16, 201, "−", 12, face.mod);
                face.label(x + 16, 201, "+", 12, face.mod);
            }
            for (int i = 0; i < 5; ++i)
                face.label(utility(i).x, 296, utilities[i], 10, i == 3 ? face.mod : ink);
            for (int i = 0; i < 8; ++i)
                face.label(port(i).x, 352, ports[i], 9.5f, i < 4 ? ink : face.paper);
        }
    };
};

} // namespace Basis
