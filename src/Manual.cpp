// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rack_extensions/panel.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace {

struct Manual : rack::Module {
    Manual() { config(0, 0, 0); }
};

// Shared layout in Rack pixels. Only ThemedPanel's cache refresh draws the guide.
struct Guide : Basis::Face {
    static constexpr float width = 540;
    const NVGcolor muted, amber;

    Guide(NVGcontext* context, bool dark, const char* title, const char* heading)
        : Face(context, dark, width, title),
          muted(dark ? nvgRGB(185, 195, 210) : nvgRGB(72, 82, 97)),
          amber(dark ? nvgRGB(255, 187, 90) : nvgRGB(153, 80, 0)) {
        nvgLineCap(vg, NVG_ROUND);
        nvgLineJoin(vg, NVG_ROUND);
        for (int sign : {-1, 1}) {
            stroke({{270.f + sign * 149, 11}, {270.f + sign * 243, 11}}, accent);
            for (int i = -2; i <= 2; ++i) {
                float x = 270 + sign * (135 + 4 * i);
                float h = 5 - 2 * std::abs(i);
                stroke({{x, 11 - h}, {x, 11 + h}}, accent);
            }
        }
        group(4, 22, 148, 282);
        group(157, 22, 226, 282);
        group(388, 22, 148, 282);
        label(270, 36, heading, 11, accent);
        rect(168, 48, 204, 1, 0, line);
    }

    void stroke(std::initializer_list<rack::Vec> points, NVGcolor color, float weight = 1.5f) {
        nvgBeginPath(vg);
        auto it = points.begin();
        nvgMoveTo(vg, it->x, it->y);
        while (++it != points.end()) nvgLineTo(vg, it->x, it->y);
        nvgStrokeColor(vg, color);
        nvgStrokeWidth(vg, weight);
        nvgStroke(vg);
    }

    void dot(float x, float y, float r, NVGcolor color) {
        nvgBeginPath(vg);
        nvgCircle(vg, x, y, r);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }

    void arrow(float x, float y, float u, float v, NVGcolor color) {
        stroke({{x, y}, {u, v}}, color, 1.25f);
        const auto dir = rack::Vec(u - x, v - y).normalize();
        const auto tip = rack::Vec(u, v);
        const auto base = tip.minus(dir.mult(3));
        const rack::Vec wing(-dir.y * 2, dir.x * 2);
        stroke({base.plus(wing), tip, base.minus(wing)}, color, 1.25f);
    }

    // Side illustrations use a local 110 by 28 drawing area.
    template <typename Draw>
    void example(int index, const char* title, const char* first, const char* second, Draw draw) {
        nvgSave(vg);
        nvgTranslate(vg, index < 3 ? 23 : 407, 50 + 94 * (index % 3));
        if (index % 3) rect(-8, -28, 126, 1, 0, line);
        label(55, -13, title, 10, ink);
        label(55, 39, first, 9, muted);
        label(55, 50, second, 9, muted);
        draw();
        nvgRestore(vg);
    }

    void grid() {
        for (int i = 0; i <= 4; ++i) rect(i * 27.5f, 0, .6f, 28, 0, line);
        for (int i : {14, 28}) rect(0, i, 110, .7f, 0, line);
    }

    template <typename Curve>
    void plot(NVGcolor color, Curve curve) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, 0, 28 - 27 * curve(0.f));
        for (int i = 1; i <= 110; ++i) nvgLineTo(vg, i, 28 - 27 * curve(i / 110.f));
        nvgStrokeWidth(vg, 1.35f);
        nvgStrokeColor(vg, color);
        nvgStroke(vg);
    }

    void dial(float x, float y, float value, const char* caption, float r = 14) {
        dot(x, y, r, paper);
        nvgSave(vg);
        nvgTranslate(vg, x, y);
        const float sweep = .83f * M_PI;
        const float angle = (2 * value - 1) * sweep;
        for (float end : {sweep, angle}) {
            nvgBeginPath(vg);
            nvgArc(vg, 0, 0, r, -sweep - M_PI_2, end - M_PI_2, NVG_CW);
            nvgStrokeWidth(vg, 1.6f);
            nvgStrokeColor(vg, end == sweep ? line : accent);
            nvgStroke(vg);
        }
        nvgRotate(vg, angle);
        stroke({{0, -.35f * r}, {0, -.75f * r}}, ink);
        nvgRestore(vg);
        label(x, y + r + 9, caption, 9, ink);
    }

    void flow(float y, std::initializer_list<const char*> stages) {
        const float step = 217.f / stages.size();
        float x = 168;
        for (auto text : stages) {
            if (x > 168) arrow(x - 10, y, x - 3, y, accent);
            rect(x, y - 10, step - 13, 20, 3, paper);
            label(x + (step - 13) / 2, y, text, 8.5f, ink);
            x += step;
        }
    }

    void tip(const char* text) {
        label(270, 292, text, 9, accent);
    }

    struct Scale { const char* jack; const char* response; };

    void voltageControl(std::initializer_list<Scale> scales) {
        group(4, 309, 532, 53);
        label(270, 319, "VOLTAGE CONTROL", 9, mod);
        const float step = 528.f / scales.size();
        float x = 6;
        for (auto scale : scales) {
            if (x > 6) rect(x, 328, 1, 27, 0, line);
            label(x + step / 2, 333, scale.jack, 9, mod);
            label(x + step / 2, 349, scale.response, 9, ink);
            x += step;
        }
    }
};

struct PascalGuide : Guide {
    PascalGuide(NVGcontext* vg, bool dark)
        : Guide(vg, dark, "PASCAL / PANEL GUIDE", "HARD KNEE    /    4:1") {
        const char* modes[] = {"Comp Down", "Comp Up", "Expand Down", "Expand Up"};
        // Both axes span -24 to 0 dB. The knee is at -12 dB.
        const rack::Vec starts[] = {{0, 52}, {0, 32.5}, {27, 52}, {0, 52}};
        const rack::Vec ends[] = {{72, 19.5}, {72, 0}, {72, 0}, {45, 0}};
        for (int i = 0; i < 4; ++i) {
            nvgSave(vg);
            nvgTranslate(vg, 184 + 104 * (i % 2), 79 + 94 * (i / 2));
            label(36, -9, modes[i], 9.5f, ink);
            rect(-1, -1, 74, 54, 1, line);
            rect(0, 0, 72, 52, 0, paper);
            rect(36, 0, .8f, 52, 0, line);
            rect(0, 26, 72, .8f, 0, line);
            for (int j = 0; j < 12; ++j) {
                float x = j * 6, y = 52 - x * 52 / 72;
                stroke({{x, y}, {x + 3, y - 2.17f}}, muted, .8f);
            }
            stroke({starts[i], {36, 26}, ends[i]}, accent, 2);
            dot(36, 26, 2, mod);
            const char* ticks[] = {"-24", "-12", "0"};
            for (int j = 0; j < 3; ++j) {
                label(36 * j, 60, ticks[j], 7.5f, muted);
                label(-10, 52 - 26 * j, ticks[j], 7.5f, muted);
            }
            nvgRestore(vg);
        }
        label(270, 253, "Input dB across   /   Output dB up", 9.5f, ink);
        dot(179, 272, 2, mod);
        label(223, 272, "Threshold -12 dB", 9, ink);
        label(326, 272, "Dashed = unity", 9, muted);
        tip("Right-click to choose a band for ENV.");
        example(0, "ATTACK", "Slower attack lets more", "of the first hit through.", [&] {
            grid();
            for (float rate : {25.f, 4.f})
                plot(rate == 4 ? accent : muted, [rate](float x) {
                    return .12f + .88f * std::exp(-rate * std::max(0.f, x - .1f));
                });
        });
        example(1, "RELEASE", "Shorten release if the next", "hit sounds too quiet.", [&] {
            grid();
            plot(muted, [](float x) { return 1 - .9f * std::exp(-1.6f * x); });
            plot(accent, [](float x) { return 1 - .9f * std::exp(-7 * x); });
        });
        example(2, "SIDE HP", "Filter bass out of the detector.", "The audio keeps its low end.", [&] {
            grid();
            plot(mod, [](float x) { return .95f / (1 + std::exp(-15 * (x - .45f))); });
        });
        example(3, "BANDS", "Blend full-band processing", "with three separate envelopes.", [&] {
            grid();
            auto low = [](float x) { return 1 / (1 + std::exp(25 * (x - .33f))); };
            plot(accent, low);
            plot(mod, [&](float x) { return 1 - low(x) - low(1 - x); });
            plot(amber, [&](float x) { return low(1 - x); });
            label(14, 19, "150 Hz", 7.5f, ink);
            label(96, 19, "2.5 kHz", 7.5f, ink);
        });
        example(4, "GAIN CHANGE", "Each segment is 2 dB.", "Cyan boosts and amber cuts.", [&] {
            rect(0, 14, 110, 1, 0, muted);
            float x = 5;
            for (int n : {3, -4, 1, -2}) {
                for (int j = 0; j < std::abs(n); ++j)
                    rect(x, n > 0 ? 11 - 3*j : 16 + 3*j, 18, 2, 0, n > 0 ? accent : amber);
                x += 27.5f;
            }
        });
        example(5, "ENV   /   GAIN CHANGE", "6 dB sends 5 V. 12 dB sends 10 V.", "Boost and cut both raise ENV.", [&] {
            grid();
            stroke({{0, 28}, {82, 1}, {110, 1}}, mod);
            dot(41, 14.5f, 2, mod);
        });
        voltageControl({{"THR", "4 dB / V"}, {"RATIO", "0.8 / V"}, {"HP", "50 Hz / V"},
                        {"BANDS", "10 pts / V"}, {"LOW / MID / HIGH", "2.4 dB / V"}});
    }
};

struct HertzGuide : Guide {
    HertzGuide(NVGcontext* vg, bool dark)
        : Guide(vg, dark, "HERTZ / PANEL GUIDE", "ACID BASS") {
        flow(74, {"IN A x Gain", "+ IN B", "VCA"});
        arrow(342, 102, 342, 88, mod);
        label(290, 95, "0-10 V decay", 9, mod);
        dial(198, 136, .35f, "Drive 35%");
        dial(270, 136, .6f, "Melt 60%", 21);
        dial(342, 136, .5f, "Accent 50%");
        for (int i = -10; i <= 10; ++i)
            dot(270 + 26 * std::sin(i * .26f), 136 - 26 * std::cos(i * .26f), 1.4f, i <= 2 ? accent : line);
        dial(228, 208, .414f, "Cutoff 350 Hz", 19);
        dial(312, 208, .8f, "Resonance 80%", 19);
        rect(168, 252, 204, 1, 0, line);
        tip("Mono STRIKE can rotate 2 or 4 ringing voices.");
        flow(271, {"Ladder", "Drive", "LP / BP / HP"});
        example(0, "DRIVE", "Rounds peaks on LP, BP and HP.", "Use Damp to tame loud rings.", [&] {
            grid();
            auto wave = [](float x) { return std::sin(x * 4 * M_PI); };
            plot(muted, [&](float x) { return .5 + .48 * wave(x); });
            plot(accent, [&](float x) { return .5 + .48 * std::tanh(3 * wave(x)); });
        });
        example(1, "ACCENT", "A sudden rise at the VCA", "briefly opens the filter.", [&] {
            grid();
            for (int k : {6, 12})
                plot(k == 6 ? mod : accent, [k](float x) { return x < .1f ? 0.f : std::exp(-k * (x - .1f)); });
        });
        example(2, "MELT", "Loud attacks lift cutoff.", "Held notes pull it lower.", [&] {
            grid();
            plot(accent, [](float x) { return x < .1f ? .5f : .1f + .9f * std::exp(-6 * (x - .1f)); });
        });
        // Schematic frequency responses, with cutoff marked in pink.
        const char* bands[] = {"LP   /   LOW-PASS", "BP   /   BAND-PASS", "HP   /   HIGH-PASS"};
        const char* first[] = {"Keep the bass and roll off", "Sweep the peak through", "Raise cutoff to isolate"};
        const char* second[] = {"highs at 18 dB per octave.", "a noise source.", "the hats in a drum loop."};
        for (int i = 0; i < 3; ++i) {
            example(i + 3, bands[i], first[i], second[i], [&] {
                grid();
                rect(55, 0, .8f, 28, 0, mod);
                plot(accent, [i](float x) {
                    float d = x - .5f;
                    float peak = std::exp(-100 * d * d);
                    if (i == 1) return .95f * peak;
                    return .46f / (1 + std::exp((i ? -18 : 18) * d)) + .68f * peak;
                });
            });
        }
        voltageControl({{"V/OCT", "+1 V doubles Hz"}, {"FM at +50%", "+2 V doubles Hz"}, {"RES", "+10 pts / V"},
                        {"VCA", "5 V = half level"}, {"MELT at full depth", "+10 pts / V"}});
    }
};

struct WeberGuide : Guide {
    void tape(float x, float y, float span, float height) {
        for (int i = 0; i < span; i += 2) {
            float t = i / span;
            float h = height * (.09f + .91f * std::exp(-6 * std::fmod(t * 5, 1.f)))
                    * (.57f + .43f * std::abs(std::cos(i * 1.37f)));
            stroke({{x + i, y - h}, {x + i, y + h}}, t >= .2f && t < .8f ? accent : muted, 1.2f);
        }
    }

    WeberGuide(NVGcontext* vg, bool dark)
        : Guide(vg, dark, "WEBER / PANEL GUIDE", "LOOP WINDOW") {
        rect(168, 67, 204, 78, 3, paper);
        label(270, 78, "Drag inside to move", 9, ink);
        tape(175, 105, 190, 18);
        for (float x : {213.f, 327.f}) {
            rect(x - .75f, 88, 1.5f, 37, 0, mod);
            rect(x - 3, 87, 6, 3, 0, mod);
        }
        rect(274, 89, 1, 35, 0, ink);
        arrow(216, 132, 324, 132, accent);
        label(197, 132, "IN", 8, mod);
        label(344, 132, "END", 8, mod);
        label(270, 157, "Drag an edge to trim the selection.", 9, muted);
        dial(201, 200, .25f, "-2x");
        dial(270, 200, .5f, "Pause");
        dial(339, 200, .75f, "+2x");
        arrow(244, 200, 225, 200, accent);
        arrow(296, 200, 314, 200, accent);
        rect(168, 247, 204, 1, 0, line);
        label(270, 259, "500 ms at double speed takes 250 ms.", 10, ink);
        label(270, 276, "Click Free to select or step through slices.", 9, muted);
        tip("TRIG picks a slice. Length sets the count.");
        example(0, "ROLLING CAPTURE", "Choose 2, 4, 8 or 16 s on the", "display. Press Rec to keep it.", [&] {
            tape(0, 13, 110, 13);
            rect(0, 27, 110, 1, 0, mod);
        });
        example(1, "DUB   /   RETENTION", "At 95%, each pass keeps", "95% of the previous layer.", [&] {
            float h = 26;
            for (int i = 0; i < 16; ++i) {
                rect(i * 7, 28 - h, 4, h, 2, accent);
                h *= .95f;
            }
        });
        example(2, "PING + LOOP", "Reverse at each edge.", "Fade skips these turns.", [&] {
            stroke({{0, 27}, {27, 2}, {55, 27}, {83, 2}, {110, 27}}, accent);
            for (float x : {27.f, 55.f, 83.f}) dot(x, x == 55 ? 27 : 2, 2, mod);
        });
        example(3, "CLOCK LENGTH", "Select Clock. Two TRIG pulses", "set the interval for Length.", [&] {
            stroke({{0, 15}, {7, 15}, {7, 1}, {11, 1}, {11, 15}, {95, 15}, {95, 1},
                    {99, 1}, {99, 15}, {110, 15}}, mod);
            arrow(7, 24, 51, 24, accent);
            label(78, 24, "1/2 clock", 8, ink);
        });
        example(4, "MOTION   /   RUN", "Turn depth left for drift or", "right for a new offset per pass.", [&] {
            nvgScale(vg, .44f, 1);
            plot(mod, [](float x) { return .5 + .3 * std::sin(x * 4 * M_PI) + .08 * std::cos(x * 18); });
            nvgScale(vg, 1 / .44f, 1);
            stroke({{60, 14}, {72, 14}, {72, 3}, {85, 3}, {85, 24}, {98, 24}, {98, 9}, {110, 9}}, mod);
        });
        example(5, "END OF CYCLE", "Wraps, turns and natural ends", "send a 1 ms pulse at 10 V.", [&] {
            stroke({{0, 27}, {26, 27}, {26, 2}, {30, 2}, {30, 27}, {80, 27}, {80, 2},
                    {84, 2}, {84, 27}, {110, 27}}, mod);
        });
        voltageControl({{"V/OCT", "+1 V doubles speed"}, {"LIN at full depth", "+1x per volt"},
                        {"POS / LEN / DRV", "10% / V at full depth"}, {"PH IN", "0-10 V scans window"}});
    }
};

struct KirchhoffGuide : Guide {
    KirchhoffGuide(NVGcontext* vg, bool dark)
        : Guide(vg, dark, "KIRCHHOFF / PANEL GUIDE", "POST-FADER SEND") {
        const NVGcolor colors[] = {dark ? Basis::stripColor(0) : nvgRGB(36, 92, 170), mod,
                                   dark ? Basis::stripColor(2) : nvgRGB(23, 116, 69), amber};
        const float levels[] = {108, 118, 105, 114};
        stroke({{192, 144}, {348, 144}}, muted, 1);
        stroke({{204, 157}, {360, 157}}, muted, 1);
        for (int i = 0; i < 4; ++i) {
            const float x = 192 + 52 * i;
            const auto c = colors[i];
            dot(x, 82, 8, c);
            const char* numbers[] = {"1", "2", "3", "4"};
            label(x, 82, numbers[i], 10, paper);
            rect(x - 1.5f, 95, 3, 40, 1, line);
            rect(x - 1.5f, levels[i], 3, 135 - levels[i], 1, c);
            rect(x - 8, levels[i] - 4, 16, 8, 1, ink);
            rect(x - 7, levels[i], 14, 1, 0, paper);
            stroke({{x, 135}, {x, 144}}, c, 1);
            stroke({{x, 138}, {x + 12, 138}, {x + 12, 157}}, c, 1);
            dot(x, 144, 2, c);
            dot(x + 12, 157, 2, c);
        }
        arrow(192, 147, 192, 165, accent);
        arrow(348, 158, 348, 165, accent);
        label(192, 174, "Dry mix", 10, ink);
        label(348, 174, "Send L/R", 10, ink);
        arrow(348, 182, 348, 190, accent);
        rect(320, 192, 56, 19, 3, paper);
        label(348, 201, "Reverb", 9, ink);
        arrow(348, 213, 348, 223, accent);
        label(348, 231, "Return", 10, ink);
        stroke({{192, 183}, {192, 231}, {260, 231}}, accent);
        arrow(324, 231, 280, 231, accent);
        dot(270, 231, 8, accent);
        label(270, 231, "+", 12, paper);
        arrow(270, 241, 270, 249, accent);
        flow(262, {"Glue", "Drive", "Master", "Main"});
        tip("Right-click for pre-fader sends per channel.");
        example(0, "MONO INPUT", "L/M feeds both sides until", "a cable connects to R.", [&] {
            label(14, 14, "L/M", 9, ink);
            stroke({{28, 14}, {55, 14}, {55, 5}, {81, 5}}, accent);
            stroke({{55, 14}, {55, 24}, {81, 24}}, accent);
            dot(55, 14, 2, accent);
            label(94, 5, "L", 9, ink);
            label(94, 24, "R", 9, ink);
        });
        example(1, "PAN", "Halfway right halves the left", "voltage and keeps R at unity.", [&] {
            for (int i = 0; i < 2; ++i) {
                float y = 6 + i * 16;
                label(8, y, i ? "R" : "L", 9, ink);
                rect(19, y - 2, 84, 4, 2, line);
                rect(19, y - 2, i ? 84 : 42, 4, 2, colors[i]);
            }
        });
        example(2, "WIDTH", "Delay R by up to 40 ms.", "Check the result in mono.", [&] {
            stroke({{0, 12}, {10, 12}, {10, 1}, {14, 12}, {110, 12}}, accent);
            stroke({{0, 28}, {35, 28}, {35, 17}, {39, 28}, {110, 28}}, accent);
            label(70, 5, "L", 8, ink);
            label(70, 21, "R +10 ms", 8, ink);
        });
        example(3, "PEAK METERS", "3 dB per segment. The upper", "yellow segment marks 5 V.", [&] {
            for (int i = 0; i < 16; ++i)
                rect(7 * i, 6, 5, 18, 2, i < 12 ? colors[2] : i < 14 ? amber : nvgRGB(237, 87, 87));
            rect(93, 2, 1, 25, 0, ink);
        });
        example(4, "CORRELATION", "Near -1, the channels can", "cancel when summed to mono.", [&] {
            for (int i = 0; i < 29; ++i) rect(2 + i * 3.75f, 1, 2, 10, 1, i < 14 ? amber : accent);
            label(6, 22, "-1", 9, ink);
            label(55, 22, "0", 9, ink);
            label(104, 22, "+1", 9, ink);
        });
        example(5, "GLUE", "The louder side controls both.", "10 ms attack, 200 ms release.", [&] {
            grid();
            stroke({{0, 28}, {110, 2}}, muted, 1);
            stroke({{0, 28}, {55, 15}, {110, 8.5f}}, accent);
            dot(55, 15, 2, mod);
        });
        voltageControl({{"PAN", "+/-10 V from center"}, {"LEVEL / 5 V", "Linear 50% / Equal power 71%"},
                        {"WIDTH / SEND", "5 V halves the setting"},
                        {"DRIVE / XTALK / GLUE", "+10 pts per volt"}});
    }
};

// Two aligned traces share an axis so offsets and level changes are visible.
struct SignalGuide : Guide {
    using Guide::Guide;

    template <typename A, typename B>
    void traces(const char* top, A a, const char* bottom, B b) {
        for (int i = 0; i < 2; ++i) {
            label(270, 66 + 97*i, i ? bottom : top, 10, i ? mod : accent);
            nvgSave(vg);
            nvgTranslate(vg, 176, 79 + 97*i);
            nvgScale(vg, 188.f/110, 2);
            grid();
            if (i) plot(mod, b);
            else plot(accent, a);
            nvgRestore(vg);
        }
    }

    template <typename F>
    void graph(int i, const char* title, const char* first, const char* second, F f) {
        example(i, title, first, second, [&] { grid(); plot(accent, f); });
    }

    static float ramp(float x) { return x - std::floor(x); }
    static float triangle(float x) { return 1 - std::abs(2*ramp(x) - 1); }
    static float sine(float x) { return .5f - .5f*std::cos(2*M_PI*x); }
};

struct AmpereGuide : SignalGuide {
    AmpereGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "AMPERE / PANEL GUIDE", "LOCK    /    LINK 25%") {
        traces("A    /    RISE = FALL", [](float x) { return triangle(2*x); },
               "B    /    ONE QUARTER TURN LATE", [](float x) { return triangle(2*x-.25f); });
        label(270, 250, "A sets the period for both channels.", 10, ink);
        flow(272, {"A VS B", "CROSS", "TRIGGER"});
        tip("Both Cycle switches start on. FRZ holds a voice.");
        graph(0, "FREE", "Link scales both times.", "Noon keeps the dial values.", [](float x) { return triangle(x); });
        graph(1, "RELAY", "At noon, A starts B", "when A reaches its peak.", [](float x) { return x < .5f ? 0.f : triangle(2*x); });
        graph(2, "GRAVITY", "Left repels. Right attracts.", "Mass slows each spring.", [](float x) { return .6f*(1-std::exp(-5*x)*std::cos(20*x)); });
        graph(3, "COUPLE", "Positive B speeds up A", "with Depth above zero.", [](float x) { return triangle(x+2*x*x); });
        graph(4, "STEPS", "Turn Shape away from noon", "for fewer levels.", [](float x) { return std::round(4*triangle(x))*.25f; });
        example(5, "DERIVED OUTPUTS", "MEAN halves the sum.", "DIFF subtracts B from A.", [&] {
            label(55, 5, "A = 8 V    B = 4 V", 10, ink);
            label(55, 22, "MEAN 6 V    DIFF 4 V", 10, accent);
        });
        voltageControl({{"TIME / +100% DEPTH", "+1 V doubles time"}, {"LINK", "+10 pts per volt"}, {"EOC / CROSS", "10 V for 1 ms"}});
    }
};

struct FaradGuide : SignalGuide {
    FaradGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "FARAD / PANEL GUIDE", "ADSR    /    HELD NOTE") {
        traces("GATE", [](float x) { return x >= .1f && x < .7f ? 1.f : 0.f; },
               "ENV    /    SUSTAIN 60%", [](float x) {
                   if (x < .1f) return 0.f;
                   if (x < .25f) return (x-.1f)/.15f;
                   if (x < .45f) return 1.5f-2*x;
                   return std::min(.6f, 2*(1-x));
               });
        label(270, 250, "Gate low starts release at the current level.", 10, ink);
        flow(272, {"ATTACK", "DECAY", "HOLD", "RELEASE"});
        tip("Starts in Loop. Choose ADSR for held notes.");
        graph(0, "AD", "Each edge plays both stages.", "Short gates reach the peak.", [](float x) { return x < .8f ? triangle(x/.8f) : 0.f; });
        graph(1, "LOOP", "AD repeats on its own.", "250 ms per stage gives 2 Hz.", [](float x) { return triangle(2*x); });
        graph(2, "GATED", "Sustain sets the floor.", "Gate low ends the loop.", [](float x) { return x < .8f ? .3f+.7f*triangle(2.5f*x) : 1.5f*(1-x); });
        graph(3, "VELOCITY", "Right accents strong notes.", "Left accents soft notes.", [](float x) { return (.4f+.3f*std::floor(3*x))*triangle(3*x); });
        graph(4, "CHARGE", "Fast notes store charge.", "Attack and decay lengthen.", [](float x) { return x < .35f ? triangle(x/.35f) : triangle((x-.35f)/.65f); });
        example(5, "LAG", "Pink trails ENV.", "DIFF is ENV minus LAG.", [&] {
            grid();
            plot(accent, triangle);
            plot(mod, [](float x) { return .8f*triangle(std::max(0.f,x-.1f)); });
        });
        voltageControl({{"A / D / R / TIME", "+1 V doubles time"}, {"S / CHG", "+10 pts per volt"}, {"VEL", "0 to 10 V per strike"}});
    }
};

struct RadianGuide : SignalGuide {
    RadianGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "RADIAN / PANEL GUIDE", "QUADRATURE    /    SPREAD 90°") {
        traces("A    /    CLASSIC SINE", sine, "C    /    HALF A TURN AHEAD", [](float x) { return sine(x+.5f); });
        label(270, 250, "Patch A and C to opposing pan controls.", 10, ink);
        flow(272, {"PHASE", "SPREAD", "WARP", "A - D"});
        tip("Matching phases share a multicolor dot.");
        graph(0, "PH IN", "10 V spans one cycle.", "Overrides CLK and Rate.", [](float x) { return ramp(2*x); });
        graph(1, "WINDOW", "Skew sets the active width.", "Full Shape makes a gate.",
              [](float x) { return x < .5f ? sine(2*x) : 0.f; });
        graph(2, "CLASSIC   /   SHAPE", "Sine to triangle to pulse.", "Skew moves the peak.", triangle);
        example(3, "ORBIT", "Drift changes the spacing.", "RST clears the drift.", [&] {
            plot(accent, sine);
            plot(mod, [](float x) { return sine(1.25f*x); });
        });
        graph(4, "WARP", "Bend twice per turn.", "PH stays linear.", [](float x) { return sine(x+.22f*std::sin(4*M_PI*x)); });
        graph(5, "RANDOM", "16 seeds, eight values each.", "Full Shape holds each step.", [](float x) { return ramp(.3f+.61f*std::floor(8*x)); });
        voltageControl({{"V/OCT", "+1 V doubles rate"}, {"SPRD", "+36° per volt"}, {"ORBIT / WARP", "±5 V from center"}, {"A - D", "±5 V or 0 to 10 V"}});
    }
};

struct CoulombGuide : SignalGuide {
    CoulombGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "COULOMB / PANEL GUIDE", "BURST    /    ONE STEP") {
        traces("STR    /    FOUR STRIKES", [](float x) {
            return ramp(4*x) < .06f && x < 1 ? std::pow(.78f,std::floor(4*x)) : 0.f;
        }, "GATE    /    FIXED HEIGHT", [](float x) {
            const float level = std::pow(.78f, std::floor(4*x));
            return ramp(4*x) < .5f*(.55f + .45f*level) && x < 1 ? 1.f : 0.f;
        });
        label(270, 250, "Tail adjusts gate width and envelope decay.", 10, ink);
        flow(272, {"CHARGE", "THRESH", "STRIKE", "DRAIN"});
        tip("LIVE or LOOP shows the active step count.");
        graph(0, "RATE", "Rate fills each reservoir.", "Leak drains both over time.", [](float x) { return 1-std::exp(-3*x); });
        example(1, "SPLIT   /   RIGHT-CLICK", "One voice per live step.", "Couple left for A, right for B.", [&] {
            for (int i = 0; i < 8; ++i) {
                const bool b = i == 2 || i == 4 || i >= 6;
                rect(14*i, b ? 16 : 1, 8, 11, 1, b ? mod : accent);
            }
        });
        example(2, "COUPLE", "Full left allows one winner.", "Full right pairs the hits.", [&] {
            for (int i=0; i<8; ++i) {
                if (i%2 == 0) rect(14*i, 1, 8, 11, 1, accent);
                if (i < 4 ? i%2 == 1 : i%2 == 0) rect(14*i, 16, 8, 11, 1, mod);
            }
        });
        graph(3, "EXC A / B", "Audio or CV adds charge.", "Both signs contribute.", [](float x) { return std::abs(std::sin(4*M_PI*x)); });
        example(4, "TAKE", "Loop the last 1 to 32 steps.", "Press again to go live.", [&] {
            for (int i=0; i<8; ++i) rect(14*i, 5+i%3*5, 9, 22-i%3*5, 1, i<4 ? muted : accent);
        });
        example(5, "MEMORY", "Left mixes in live steps.", "Right shuffles paired steps.", [&] {
            dial(55, 10, .5f, "REPLAY", 9);
        });
        voltageControl({{"RATE / TAIL / BST", "+10 pts per volt"}, {"LINK / MEM", "+20 pts per volt"}, {"VEL IN", "0 to 10 V live"}});
    }
};

struct VoltGuide : SignalGuide {
    VoltGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "VOLT / PANEL GUIDE", "LEARN    /    RANGE MAPPING") {
        traces("INPUT    /    2 TO 6 V", [](float x) { return .2f+.4f*triangle(2*x); },
               "OUTPUT    /    0 TO 10 V", [](float x) { return triangle(2*x); });
        label(270, 250, "Hold Learn for a full cycle. Release to apply.", 10, ink);
        flow(272, {"SCALE", "BIAS", "CURVE", "FOLD", "STEPS"});
        tip("Pitch after Steps snaps both rows to a scale.");
        graph(0, "SCALE", "Negative gain inverts.", "Shown at -1 in bipolar mode.", [](float x) { return 1-x; });
        example(1, "DIATONIC THIRDS", "Load the preset. Patch A only.", "B plays two scale steps higher.", [&] {
            grid();
            const int semitones[] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16};
            plot(accent, [&](float x) { return semitones[int(7*x)] / 16.f; });
            plot(mod, [&](float x) { return semitones[int(7*x) + 2] / 16.f; });
        });
        graph(2, "CURVE", "Turn right to reduce", "small voltages toward zero.", [](float x) { return x*x; });
        graph(3, "FOLD", "Drive past the boundaries", "to reflect the signal.", [](float x) { return triangle(2.5f*x-1); });
        graph(4, "STEPS", "10 gives whole volts.", "120 gives semitones.", [](float x) { return std::round(10*x)/10; });
        example(5, "MATH", "Operation blends neighbors.", "DIFF always sends A minus B.", [&] {
            label(55, 5, "A = 6 V    B = 2 V", 10, ink);
            label(55, 22, "SUM 8 V    MEAN 4 V", 10, accent);
        });
        voltageControl({{"CV / FULL DEPTH", "1 position per volt"}, {"LEARN", "10 mV minimum span"}, {"TARGET", "±5 V or 0 to 10 V"}});
    }
};

struct HenryGuide : SignalGuide {
    HenryGuide(NVGcontext* vg, bool dark)
        : SignalGuide(vg, dark, "HENRY / PANEL GUIDE", "RATIO    /    1:2") {
        traces("A    /    ROOT", sine, "B    /    ONE OCTAVE UP", [](float x) { return sine(2*x); });
        label(270, 250, "Right-click Henry for DIFF and FIELD.", 9.5f, ink);
        flow(272, {"A + B", "RING MIX", "MAIN"});
        tip("Click the ratio for Free tuning and pulling.");
        graph(0, "COUPLE", "Each field bends the other", "phase. Left reverses the link.",
            [](float x) { return sine(x + .12f*std::sin(4*M_PI*x)); });
        graph(1, "BIAS", "Widen opposite halves", "to add even harmonics.",
            [](float x) { float y = sine(x); return y + 1.95f*y*(1-y); });
        graph(2, "DRIVE", "Push each winding", "from round to square.",
            [](float x) { return .5f+.5f*std::tanh(8*(sine(x)-.5f)); });
        graph(3, "EDGE", "Hear short pulses as", "magnetization changes.",
            [](float x) { return .5f+.5f*std::sin(2*M_PI*x)*std::pow(std::abs(std::sin(2*M_PI*x)), 6); });
        graph(4, "MEMORY / DAMP", "Memory delays reversals.", "Damp softens the edges.",
            [](float x) { return rack::clamp(1.8f*sine(x-.1f)-.4f, 0.f, 1.f); });
        graph(5, "RING", "A times B on MAIN. RING IN", "replaces B in the product.",
            [](float x) { return .5f+2*(sine(x)-.5f)*(sine(2*x)-.5f); });
        voltageControl({{"V/OCT", "+1 V doubles Hz"}, {"FM", "+5 V doubles Hz"}, {"FIXED RATIO", "1 step per volt"}, {"COUPLE - DAMP", "+20 pts / V"}, {"RING IN", "±5 V audio"}});
    }
};

template <typename Drawing>
struct ManualWidget : rack::ModuleWidget {
    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;

        void draw(const DrawArgs& args) override {
            Drawing guide(args.vg, dark);
        }
    };

    explicit ManualWidget(Manual* module) {
        setModule(module);
        setPanel(new Basis::ThemedPanel<ManualWidget>(Guide::width));
        for (float x : {7.5f, Guide::width - 7.5f})
            for (float y : {7.5f, 372.5f})
                addChild(rack::createWidgetCentered<rack::ThemedScrew>({x, y}));
    }
};

} // namespace

rack::Model* modelPascalManual = rack::createModel<Manual, ManualWidget<PascalGuide>>("PascalManual");
rack::Model* modelHertzManual = rack::createModel<Manual, ManualWidget<HertzGuide>>("HertzManual");
rack::Model* modelWeberManual = rack::createModel<Manual, ManualWidget<WeberGuide>>("WeberManual");
rack::Model* modelKirchhoffManual = rack::createModel<Manual, ManualWidget<KirchhoffGuide>>("KirchhoffManual");
rack::Model* modelAmpereManual = rack::createModel<Manual, ManualWidget<AmpereGuide>>("AmpereManual");
rack::Model* modelFaradManual = rack::createModel<Manual, ManualWidget<FaradGuide>>("FaradManual");
rack::Model* modelRadianManual = rack::createModel<Manual, ManualWidget<RadianGuide>>("RadianManual");
rack::Model* modelCoulombManual = rack::createModel<Manual, ManualWidget<CoulombGuide>>("CoulombManual");
rack::Model* modelVoltManual = rack::createModel<Manual, ManualWidget<VoltGuide>>("VoltManual");
rack::Model* modelHenryManual = rack::createModel<Manual, ManualWidget<HenryGuide>>("HenryManual");
