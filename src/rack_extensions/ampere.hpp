// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "panel.hpp"
#include "../dsp/ampere.hpp"
#include "frame_sweep.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace Basis {

// Each entry is one coherent snapshot. The UI never reads the live DSP state.
struct AmpereHistory {
    // Keep two seconds of history with subpixel steps in Time view.
    enum : unsigned { rate = FrameSweep::Rate, size = 2 * rate, capacity = size + 128, fadeBlock = size / 32 };
    std::atomic<uint64_t> samples[capacity]{};
    std::atomic<uint64_t> head{0};
    double elapsed = 0;
    unsigned events = 0;

    void push(const DSP::Ampere& voice, double dt) {
        for (int i = 0; i < 2; ++i) {
            const auto& ch = voice.channel[i];
            if (ch.started) events |= 1u << i;
            if (ch.handed) events |= 4u << i;
        }
        elapsed += dt;
        if (elapsed < 1. / rate) return;
        elapsed -= 1. / rate;
        uint64_t word = uint64_t(events) << 60;
        events = 0;
        for (int i = 0; i < 2; ++i) {
            const auto& ch = voice.channel[i];
            word |= uint64_t(32768 + 3200 * ch.volts) << (16 * i);
            word |= uint64_t(16383 * ch.phase) << (32 + 14 * i);
        }
        const auto n = head.load(std::memory_order_relaxed);
        samples[n % capacity].store(word, std::memory_order_relaxed);
        head.store(n + 1, std::memory_order_release);
    }
};

struct AmperePanel {
    static rack::Vec knob(int s, int j) { return {25.f + 208*s + 42*(j%2), 52.f + 51*(j/2)}; }
    static rack::Vec middle(int j) { return {113.f + 37*j, 174}; }
    static rack::Vec button(int s, int j) { return {17.f + 208*s + 29*j, 247}; }
    static rack::Vec input(int j) { return {18.f + 33*j, 301}; }
    static rack::Vec output(int j) { return {15.f + 30*j, 341}; }

    struct Artwork : rack::widget::Widget {
        bool dark = rack::settings::preferDarkPanels;
        void draw(const DrawArgs& args) override {
            Face f(args.vg, dark, 300, "AMPERE");
            f.group(94, 21, 112, 248);
            f.rect(96, 23, 108, 128, 4, screenBackground());
            f.rect(96, 204, 108, 63, 4, screenBackground());
            const char* middleNames[] = {"Mode", "Link", "View"};
            const char* names[] = {"Rise","Fall","Shape","Time CV","Depth","Target","Curve","Mass"};
            const char* buttons[] = {"Fire","Cycle","Freeze"};
            for (int j = 0; j < 3; ++j) f.label(middle(j).x, 195, middleNames[j], 10, f.ink);
            for (int i = 0; i < 2; ++i) {
                f.group(3 + 208*i, 21, 86, 248);
                f.label(46 + 208*i, 29, i ? "B" : "A", 11, i ? f.mod : f.accent);
                for (int j = 0; j < 8; ++j) {
                    auto p = knob(i,j);
                    f.label(p.x, p.y + (j < 2 ? 22 : 20), names[j], 10, f.ink);
                }
                f.rect(10 + 208*i, 231, 72, 1, 0, f.line);
                for (int j = 0; j < 3; ++j)
                    f.label(button(i,j).x, 262, buttons[j], 9, f.ink);
            }
            f.group(2, 272, 296, 45);
            const char* ins[] = {"IN A","TRIG","TIME","FRZ","LINK","FRZ","TIME","TRIG","IN B"};
            for (int j = 0; j < 9; ++j)
                f.label(input(j).x, 283, ins[j], 9, j == 0 || j == 8 ? f.ink : f.mod);
            f.rect(2, 320, 296, 44, 4, f.ink);
            const char* outs[] = {"A","EOC","MEAN","DIFF","MIN","MAX","MULT","CROSS","EOC","B"};
            for (int j = 0; j < 10; ++j)
                f.label(output(j).x, 358, outs[j], 8.5f, f.paper);
        }
    };
};

struct AmpereScope : rack::widget::TransparentWidget {
    const AmpereHistory* history;
    const std::atomic<float>* state;
    AmpereHistory demo;
    FrameSweep sweep;

    AmpereScope(const AmpereHistory* history, const std::atomic<float>* state)
        : history(history), state(state) {
        box.size = {300, 380};
        if (history) return;
        // Browser preview of the same oscillator and spring used in the module.
        DSP::Ampere voice;
        DSP::Ampere::Input in[2];
        for (auto& p : in) {
            p.cycle = true;
            p.response = DSP::Ampere::Inertia;
            p.mass = 0.52f;
        }
        in[1].rise = 0.31f;
        in[1].fall = 0.28f;
        for (int j = 0; j < 8192; ++j) {
            voice.process(1./2048, in, DSP::Ampere::Gravity, 0.58f);
            demo.push(voice, 1./2048);
        }
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        auto* vg = args.vg;
        nvgSave(vg);
        auto font = APP->window->loadFont(rack::asset::plugin(pluginInstance, "res/LiberationSans-Bold.ttf"));
        nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        auto label = [&](float x, float y, const char* text, NVGcolor color, float size = 9) {
            nvgFontSize(vg, size);
            nvgFillColor(vg, color);
            nvgText(vg, x, y, text, nullptr);
        };
        const auto white = nvgRGB(213,227,242), dim = nvgRGB(137,157,180);
        const NVGcolor colors[] = {cyan(), pink()};
        const char* modes[] = {"FREE","RELAY","LOCK","GRAVITY","COUPLE"};
        const char* views[] = {"XY","TIME","PHASE"};
        const char* curves[] = {"Curve","S-curve","Steps","Elastic","Inertia"};
        const char* targets[] = {"Both","Rise","Fall"};
        auto read = [&](int i, int fallback) { return state ? int(state[i].load(std::memory_order_relaxed)) : fallback; };
        const int mode = read(0,3), view = read(1,0);
        label(127,33,modes[mode],white,10);
        label(180,33,views[view],cyan());
        const float link = state ? state[2].load(std::memory_order_relaxed) : 0.58f;
        nvgBeginPath(vg);
        nvgRect(vg,101,145,98,1.5);
        nvgFillColor(vg, nvgRGB(45,62,81));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRect(vg,101,145,98*link,1.5);
        nvgFillColor(vg, pink());
        nvgFill(vg);
        for (int i = 0; i < 2; ++i) {
            const float x = 124 + i*52;
            label(x,215,i ? "B" : "A",colors[i],10);
            label(x,230,curves[read(3+i,4)],white,10);
            label(x,244,targets[read(5+i,0)],dim);
        }
        const char* meaning[] = {"TIME SCALE","HANDOFF","B DELAY","REPEL   /   PULL","RATE DEPTH"};
        label(150,258,meaning[mode],white,8);
        const auto& h = history ? *history : demo;
        const auto latest = h.head.load(std::memory_order_acquire);
        const double cursor = history ? sweep.advance(latest, APP->window->getFrameTime()) : latest;
        const auto head = uint64_t(std::ceil(cursor));
        const float offset = head - cursor;
        const unsigned count = std::min<uint64_t>(head, AmpereHistory::size);
        uint64_t data[AmpereHistory::size];
        for (unsigned j = 0; j < count; ++j)
            data[j] = h.samples[(head-count+j)%AmpereHistory::capacity].load(std::memory_order_relaxed);
        bool bipolar = false;
        for (unsigned j = 0; j < count; ++j)
            if ((data[j] & 0x80008000ULL) != 0x80008000ULL) bipolar = true;
        nvgTranslate(vg,101,42);
        for (int i = 0; i <= 8; ++i) {
            const float t = i*12.25f;
            nvgBeginPath(vg);
            nvgMoveTo(vg,t,0); nvgLineTo(vg,t,98);
            nvgMoveTo(vg,0,t); nvgLineTo(vg,98,t);
            nvgStrokeWidth(vg,0.55f);
            nvgStrokeColor(vg,i == 4 ? nvgRGB(68,86,106) : nvgRGB(28,44,60));
            nvgStroke(vg);
        }
        auto dot = [&](rack::Vec p, NVGcolor color, float r) {
            nvgBeginPath(vg);
            nvgCircle(vg,p.x,p.y,r);
            nvgFillColor(vg,color);
            nvgFill(vg);
        };
        for (int side = 0; side < (view ? 2 : 1); ++side) {
            auto point = [&](unsigned j) {
                const uint64_t w = data[j];
                auto v = [w,bipolar](int i) {
                    const float value = (int((w >> (16*i)) & 65535) - 32768) / 32000.f;
                    return bipolar ? 48*value : 96*value - 48;
                };
                if (!view) return rack::Vec(49 + v(0), 49 - v(1));
                const float phase = ((w >> (32+14*side)) & 16383) / 16383.f;
                const float x = view == 1 ? 98 * (1 - (count-1-j-offset)/float(AmpereHistory::size - 1)) : 98*phase;
                return rack::Vec(x,49 - v(side));
            };
            nvgLineJoin(vg, NVG_ROUND);
            nvgStrokeWidth(vg,1.3f);
            for (unsigned j = 1; j < count; j += AmpereHistory::fadeBlock) {
                nvgBeginPath(vg);
                auto p = point(j-1);
                nvgMoveTo(vg,p.x,p.y);
                for (unsigned k = j; k < std::min(j + AmpereHistory::fadeBlock, count); ++k) {
                    p = point(k);
                    if (view == 2 && (data[k] & (uint64_t(1) << (60+side)))) nvgMoveTo(vg,p.x,p.y);
                    else nvgLineTo(vg,p.x,p.y);
                }
                nvgStrokeColor(vg,nvgTransRGBAf(colors[side], view == 1 ? 0.9f : 0.1f + 0.9f*j/count));
                nvgStroke(vg);
            }
            if (view == 2) for (unsigned j = 0; j < count; ++j) {
                const auto event = data[j] >> (60 + side);
                if (event & 1) dot(point(j),white,1.6f);
                if (event & 4) dot(point(j),nvgRGB(255,179,64),2);
            }
            if (count) dot(point(count-1), view ? colors[side] : pink(),2.1f);
        }
        nvgRestore(vg);
    }
};

} // namespace Basis
