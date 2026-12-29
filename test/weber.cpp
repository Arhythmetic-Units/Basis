// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include "rack_context.hpp"
#include "../src/dep/dr_wav.h"
#include "../src/dsp/tape_transport.hpp"
#include "near.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

TEST_CASE_METHOD(TestRackContext, "Weber varispeed", "[weber]") {
    Basis::Varispeed reader;
    Basis::Sample clip;
    clip.channels = 2;
    clip.rate = 48000;
    constexpr double tau = 6.283185307179586;
    // Periodic 3 kHz and 18 kHz tones with sentinels outside the trim.
    clip.pcm = {2, 2};
    for (int i = 0; i < 256; ++i) {
        clip.pcm.push_back(std::sin(tau * i / 16));
        clip.pcm.push_back(std::cos(tau * i * 3 / 8));
    }
    clip.pcm.insert(clip.pcm.end(), {2, 2});
    for (double step : {-4., -2., -0.5, 0., 0.5, 2., 4.}) {
        for (int i = 0; i < 256; ++i) {
            double x = i + 0.375;
            auto y = reader.read(clip, 1, 257, true, x + 1, step);
            REQUIRE(std::abs(y.left - std::sin(tau * x / 16)) < 0.001);
            double high = std::abs(step) > 1 ? 0 : std::cos(tau * x * 3 / 8);
            REQUIRE(std::abs(y.right - high) < 0.001);
        }
    }
    // 13.5 kHz is just above the 12 kHz input limit at double speed.
    for (int i = 0; i < 256; ++i)
        clip.pcm[2*i + 2] = std::sin(tau * i * 9 / 32);
    for (int i = 0; i < 256; ++i)
        REQUIRE(std::abs(reader.read(clip, 1, 257, true, i + 1, 2).left) < 0.001);
    clip.channels = 1;
    clip.pcm = {2, 0.25f, 0.25f, -2};
    for (bool loop : {false, true}) {
        for (double step : {-4096., -1.5, 0., 1.5, 4096.}) {
            auto y = reader.read(clip, 1, 3, loop, 0.75, step);
            REQUIRE((y.left == 0.25f && y.right == y.left));
        }
    }
}

// A loud 9 kHz sine folds the third harmonic to 21 kHz at 48 kHz.
// Keep that spur below -45 dBFS without losing the fundamental.
TEST_CASE_METHOD(TestRackContext, "Weber tape color", "[weber]") {
    Basis::TapeTone tone;
    constexpr double tau = 6.283185307179586;
    double re = 0, im = 0, power = 0;
    for (int i = -480; i < 4800; ++i) {
        float x = 0.7 * std::sin(tau * 9000 * i / 48000);
        float y = tone.process({x, x}, 1, 1, 1.f/48000).left;
        if (i < 0) continue;
        re += y * std::cos(tau * 21000 * i / 48000);
        im += y * std::sin(tau * 21000 * i / 48000);
        power += y*y;
    }
    REQUIRE(std::hypot(re, im)/2400 < 0.00562);
    REQUIRE(power / 4800 > 0.05);
}

// Record opposite stereo ramps. A discontinuity at the edge is 8 V,
// while adjacent frames within the take differ by less than 0.01 V.
TEST_CASE_METHOD(TestRackContext, "Weber tape seams", "[weber]") {
    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& in = m->inputs;
    auto& out = m->outputs;
    int frame = 0;
    in[8].channels = in[9].channels = out[0].channels = out[1].channels = 1;
    for (float hz : {44100.f, 48000.f, 96000.f}) {
        auto tick = [&]() {
            m->process({hz, 1.f/hz, frame++});
            float x = out[0].getVoltage();
            REQUIRE(std::abs(x + out[1].getVoltage()) < 1e-5f);
            return x;
        };
        m->onReset({});
        p[3].setValue(1);
        for (int i = 0; i < 2048; ++i) {
            float v = 8.f*i/2047 - 4;
            in[8].setVoltage(v);
            in[9].setVoltage(-v);
            p[14].setValue(i == 0);
            tick();
        }
        p[14].setValue(1);
        float last = tick();
        p[14].setValue(0);
        auto smooth = [&](int n) {
            for (int j = 0; j < n; ++j) {
                float x = tick();
                REQUIRE(std::abs(x-last) < 0.32f);
                last = x;
            }
        };
        // Change direction through zero while the splice is still audible.
        smooth(2047);
        REQUIRE(out[2].getVoltage() == 10);
        p[0].setValue(-1);
        smooth(250);
        // A second move interrupts a splice before it reaches the new head.
        p[2].setValue(Basis::lengthKnob(.25f));
        p[1].setValue(.7f);
        smooth(12);
        p[1].setValue(.05f);
        smooth(200);
        // Trim the right edge on the first sample after a reverse wrap.
        p[1].setValue(0);
        p[2].setValue(1);
        p[4].setValue(1);
        smooth(1);
        p[4].setValue(0);
        smooth(2047);
        p[2].setValue(Basis::lengthKnob(.75f));
        smooth(200);
        // A retrigger at zero must fade the running head to silence.
        p[0].setValue(0);
        p[4].setValue(1);
        smooth(1);
        p[4].setValue(0);
        smooth(200);
        REQUIRE(last == 0);
        // Stop, trigger at zero and start backwards from the waiting edge.
        p[11].setValue(1);
        smooth(200);
        p[11].setValue(0);
        p[0].setValue(0);
        p[4].setValue(1);
        smooth(1);
        p[4].setValue(0);
        p[0].setValue(-1);
        smooth(200);
        // One-shot retriggers must not attenuate the outgoing signal twice.
        p[3].setValue(0);
        p[4].setValue(1);
        smooth(1);
        p[4].setValue(0);
        smooth(350);
        p[4].setValue(1);
        smooth(1);
        p[4].setValue(0);
        smooth(200);
        // The monitor fades at a repeated dub seam, without changing EOC.
        p[20].setValue(1);
        in[8].setVoltage(0);
        in[9].setVoltage(0);
        p[15].setValue(1);
        smooth(1);
        p[15].setValue(0);
        smooth(2047);
        REQUIRE(out[2].getVoltage() == 0);
        smooth(1);
        REQUIRE(out[2].getVoltage() == 10);
        smooth(200);
    }
}

TEST_CASE_METHOD(TestRackContext, "Weber punch out", "[weber]") {
    Basis::Reel tape;
    Basis::PunchOut punch;
    for (float fade : {0.f, 1.f, 25.f}) {
        tape.begin(48000);
        for (int i = 0; i < 1024; ++i) tape.write(i, .25f, -.5f, false);
        for (int i = 0; i < 800; ++i) {
            punch.remember(tape, i);
            tape.write(i, -.75f, .5f, true);
        }
        punch.finish(tape, 800, fade);
        REQUIRE(tape.frames == 1024);
        int start = 800 - int(std::min(2.f, fade)*48);
        for (int i = 0; i < 1024; ++i) {
            float l = tape.pcm[2*i], r = tape.pcm[2*i+1];
            if (i < start) REQUIRE((l == -.75f && r == .5f));
            else if (i >= 800) REQUIRE((l == .25f && r == -.5f));
            else {
                float step = l - tape.pcm[2*i-2];
                REQUIRE((step >= 0 && step < 0.032f));
                REQUIRE(std::abs(l+r+.25f) < 1e-6f);
            }
        }
        if (fade) REQUIRE(tape.pcm[1598] == .25f);
    }
}

TEST_CASE_METHOD(TestRackContext, "Weber tape edits", "[weber]") {
    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& input = m->inputs[8];
    int frame = 0;
    auto tick = [&]() {
        m->process({48000, 1.f/48000, frame++});
        return m->outputs[0].getVoltage();
    };
    input.channels = 1;
    for (int i = 0; i < 4096; ++i) {
        input.setVoltage(i < 2048 ? 4 : -4);
        p[14].setValue(i == 0);
        tick();
    }
    p[3].setValue(1);
    p[14].setValue(1);
    p[2].setValue(Basis::lengthKnob(0.25f));
    float previous = tick();
    p[14].setValue(0);
    auto settle = [&](float target) {
        for (int i = 0; i < 64; ++i) {
            float y = tick();
            REQUIRE(std::abs(y - previous) < 0.27f);
            previous = y;
        }
        REQUIRE(std::abs(previous-target) < 1e-5f);
    };
    settle(4);
    p[1].setValue(0.6f);
    settle(-4);
    p[11].setValue(1);
    settle(0);
    p[11].setValue(0);
    // An unpatched Rec press must leave the existing take intact.
    input.channels = 0;
    p[14].setValue(1);
    tick();
    REQUIRE(!m->lights[3].getBrightness());
    p[14].setValue(0);
    p[4].setValue(1);
    settle(-4);
}

TEST_CASE_METHOD(TestRackContext, "Weber tape", "[weber]") {
    using namespace Basis;
    for (float x : {0.f, 0.0001f, 0.25f, 0.5f, 1.f})
        REQUIRE(std::abs(windowSize(lengthKnob(x)) - x) < 1e-6f);
    TapeTone tone;
    for (int i = 0; i < 48000; ++i) {
        REQUIRE(tone.motion(1.f/48000, 0) == 1);
        double speed = tone.motion(1.f/48000, 1);
        REQUIRE((speed >= 0.972 && speed <= 1.028));
        auto dry = tone.process({1, -1}, 0, speed, 1.f/48000);
        REQUIRE((dry.left == 1 && dry.right == -1));
        auto wet = tone.process(dry, 1, speed, 1.f/48000);
        REQUIRE((wet.left > 0 && wet.left < 0.5f && wet.left == -wet.right));
    }

    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& in = m->inputs;
    auto& out = m->outputs;
    int frame = 0;
    auto check = [&](float volts) {
        m->process({48000, 1.f/48000, frame++});
        REQUIRE(std::abs(out[0].getVoltage() - volts) < 0.0001f);
        REQUIRE(std::abs(out[1].getVoltage() + volts) < 0.0001f);
    };
    out[1].channels = 1;
    in[8].channels = in[9].channels = 1;
    p[12].setValue(0);
    p[14].setValue(1);
    for (int i = 1; i <= 4; ++i) {
        in[8].setVoltage(i);
        in[9].setVoltage(-i);
        check(i);
        p[14].setValue(0);
    }
    p[14].setValue(1);
    check(1);
    p[14].setValue(0);
    check(2);
    check(3);
    check(4);
    check(0);
    auto state = m->dataToJson();
    REQUIRE(json_is_true(json_object_get(state, "recorded")));
    json_decref(state);

    // PH maps the endpoints exactly and holds a stationary read.
    in[7].channels = 1;
    in[7].setVoltage(10);
    check(4);
    REQUIRE(out[3].getVoltage() == 10);
    in[7].setVoltage(0);
    check(1);
    REQUIRE(out[3].getVoltage() == 0);
    in[7].channels = 0;
    p[3].setValue(1);
    p[16].setValue(1);
    for (int i : {1,2,3,4,3,2,1,2}) check(i);

    // A +1 octave pitch shift and -3x linear offset give reverse unity.
    p[16].setValue(0);
    in[0].setVoltage(1);
    in[6].setVoltage(-3);
    p[4].setValue(1);
    check(4);
    p[4].setValue(0);
    check(3);
    in[0].setVoltage(0);
    in[6].setVoltage(0);
    // A microloop below the splice minimum keeps its full period.
    p[12].setValue(1);
    p[4].setValue(1);
    for (int i : {1,2,3,4,1,2}) check(i);
    p[4].setValue(0);
    check(3);
    p[0].setValue(-1);
    p[4].setValue(1);
    for (int i : {4,3,2,1,4,3}) check(i);
    p[0].setValue(1);
    p[4].setValue(0);
    p[12].setValue(0);
    p[15].setValue(1);
    in[8].setVoltage(1);
    in[9].setVoltage(-1);
    for (int i : {2,3,4,5,2,3}) check(i);
    p[15].setValue(0);
    p[2].setValue(lengthKnob(0.5f));
    p[4].setValue(1);
    check(2);
    p[4].setValue(0);
    p[1].setValue(1);
    check(5);
    check(4);

    // A crossed pair of old markers maps to the same ordered interval.
    p[1].setValue(0.75f);
    p[2].setValue(0.25f);
    p[6].setValue(0.8f);
    p[10].setValue(1);
    auto old = json_object();
    m->dataFromJson(old);
    json_decref(old);
    REQUIRE(p[1].getValue() == 0.25f);
    REQUIRE(std::abs(windowSize(p[2].getValue()) - 0.5f) < 1e-6f);
    REQUIRE((p[6].getValue() == 0 && p[10].getValue() == 0));
    auto converted = m->dataToJson();
    m->dataFromJson(converted);
    json_decref(converted);
    REQUIRE(std::abs(windowSize(p[2].getValue()) - 0.5f) < 1e-6f);

    // Save and restore a recorded stereo take using the patch WAV format.
    Reel reel;
    reel.begin(96000);
    for (int i = 0; i < 2077; ++i) reel.write(i, 0.25f, -0.75f, false);
    auto layer = reel.layer(1, {0.5f, -0.5f}, 1);
    reel.write(1, layer.left, layer.right, true);
    const char* path = "build/test/take.wav";
    REQUIRE(reel.save(path));
    reel.begin(44100);
    REQUIRE(reel.load(path));
    REQUIRE((reel.frames == 2077 && reel.rate == 96000));
    REQUIRE((reel.pcm[2] == 0.75f && reel.pcm[3] == -1.25f));
    REQUIRE(reel.pcm[4153] == -0.75f);
    std::remove(path);
}

TEST_CASE_METHOD(TestRackContext, "Weber tape transport", "[weber]") {
    using namespace Basis;
    // Vary the stock and recording path independently. Studio stays exact,
    // while repeated printing on progressively narrower media loses treble.
    float lastPower = 1;
    for (int stock = Studio; stock <= Dictaphone; ++stock) {
        RecordAmp writer;
        TapeTone tone;
        float power = 0;
        for (int i = 0; i < 4096; ++i) {
            float x = 0.4f * std::sin(6.283185307 * i / 6);
            auto print = writer.print({x,-x}, stock, 0, 1.f/48000);
            auto y = tone.process(print, 0, 1, 1.f/48000, stock);
            if (!stock) REQUIRE(y.left == x);
            REQUIRE(y.left == -y.right);
            power += y.left*y.left / 4096;
        }
        REQUIRE((power > 0 && power < lastPower));
        lastPower = power;
    }

    // A rolling capture crosses the physical end without reordering the
    // channel pair. The on-disk file always starts at logical frame zero.
    Reel tape;
    tape.begin(48000);
    tape.available = 1;
    tape.next = Reel::capacity - 2;
    for (int i = 1; i <= 5; ++i) tape.roll(i*0.25f, -i*0.25f, 48000);
    tape.keep(4);
    REQUIRE((tape.frames == 4 && tape.pcm[0] == 0.5f && tape.pcm[7] == -1.25f));
    const char* path = "build/test/rolling.wav";
    REQUIRE(tape.save(path));
    REQUIRE(tape.load(path));
    REQUIRE((tape.frames == 4 && tape.pcm[0] == 0.5f && tape.pcm[7] == -1.25f));
    std::remove(path);

    for (int frames : {1, 5, 101, 33554431}) {
        TapeSlices cuts;
        for (int d = 0; d < 7; ++d) {
            cuts.select(1, (d+0.5f)/7, frames, false, true);
            REQUIRE(cuts.index == cuts.total-1);
            REQUIRE(cuts.boundary(cuts.total, frames) == frames);
            for (int i = 0; i < cuts.total; ++i) {
                cuts.select(0, (d+0.5f)/7, frames, i != 0, true);
                REQUIRE(cuts.index == i);
                REQUIRE(cuts.boundary(i+1, frames) > cuts.boundary(i, frames));
            }
            cuts.select(0, (d+0.5f)/7, frames, true, true);
            REQUIRE(cuts.index == 0);
        }
    }

    TapeClock clock;
    REQUIRE(clock.tick(true,true,48000));
    for (int i = 1; i < 24000; ++i) clock.tick(true,false,48000);
    REQUIRE(clock.tick(true,true,48000));
    int expected[] = {3000,6000,8000,12000,24000,48000,96000};
    for (int i = 0; i < 7; ++i) REQUIRE(clock.frames(i,48000,100000) == expected[i]);
    REQUIRE(clock.frames(4,44100,50000) == 22050);
    clock.tick(false,false,48000);
    REQUIRE(clock.period == 0);
    // A snapped quarter-beat on a two-second take should repeat at 8 Hz
    // before lock, then follow the clock and recover after disconnection.
    REQUIRE(clock.frames(1, 48000, 96000) == 6000);
    REQUIRE(clock.tick(true, true, 48000));
    REQUIRE(clock.frames(1, 48000, 96000) == 6000);
    for (int i = 1; i < 12000; ++i) clock.tick(true, false, 48000);
    REQUIRE(clock.tick(true, true, 48000));
    REQUIRE(clock.frames(1, 48000, 96000) == 3000);
    clock.tick(false, false, 48000);
    REQUIRE(clock.frames(1, 48000, 96000) == 6000);
    REQUIRE(clock.frames(0, 44100, 1) == 1);

    TapeMotion drift;
    float turn = drift.advance(1, 1, 1.f/48000);
    drift.newTurn = false;
    for (int i = 0; i < 200; ++i) REQUIRE(drift.advance(1, 1, 1.f/48000) == turn);
    drift.newTurn = true;
    REQUIRE(drift.advance(1, 1, 1.f/48000) != turn);
    drift.newTurn = false;
    float before = 0;
    for (int i = 0; i < 48000; ++i) {
        float now = drift.advance(2, -1, 1.f/48000);
        REQUIRE((std::abs(now-before) < 0.00001f && std::abs(now) <= 0.06f));
        before = now;
    }
    REQUIRE(before != 0);
    Sample s;
    s.channels = 1;
    s.pcm = {1,0,0,1,0,0,-1};
    REQUIRE(TapeSplice::align(s,7,0,5,1) == 1);
}

TEST_CASE_METHOD(TestRackContext, "Weber tape passes", "[weber]") {
    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& in = m->inputs;
    auto& out = m->outputs;
    int frame = 0;
    auto tick = [&]() {
        m->process({48000, 1.f/48000, frame++});
        return out[0].getVoltage();
    };
    // Rec in retrospective mode grabs just the last two seconds.
    in[8].channels = 1;
    p[12].setValue(0);
    p[18].setValue(1);
    for (int i = 0; i <= 96000; ++i) {
        in[8].setVoltage(i == 0 ? -3.f : i == 1 ? 2.f : 4.f);
        p[14].setValue(i == 96000);
        float x = tick();
        if (i == 96000) REQUIRE_THAT(x, Near(2));
    }
    p[14].setValue(0);
    REQUIRE_THAT(tick(), Near(4));
    // A second capture starts on a fresh reel while the first still plays.
    in[8].setVoltage(2);
    tick();
    tick();
    p[14].setValue(1);
    REQUIRE_THAT(tick(), Near(4));
    p[14].setValue(0);
    REQUIRE_THAT(tick(), Near(2));
    p[18].setValue(0);
    p[19].setValue(0.5f);
    p[20].setValue(1);
    p[15].setValue(1);
    in[8].setVoltage(0);
    for (float v : {2.f,1.f,1.f,1.f,1.f,0.5f,0.5f,0.5f}) {
        REQUIRE_THAT(tick(), Near(v));
        p[15].setValue(0);
    }
    p[15].setValue(1);
    REQUIRE_THAT(tick(), Near(1));
    p[15].setValue(0);
    p[20].setValue(0);
    tick();
    p[15].setValue(1);
    p[19].setValue(0);
    in[8].setVoltage(-2);
    for (int i = 0; i < 5; ++i) {
        REQUIRE_THAT(tick(), Near(-2));
        p[15].setValue(0);
    }

    // The fade must never borrow time from the transport, even at reverse unity.
    for (int i = 0; i < 1024; ++i) {
        p[14].setValue(i == 0);
        in[8].setVoltage(i < 512 ? 4 : -4);
        tick();
    }
    p[14].setValue(1);
    p[3].setValue(1);
    p[12].setValue(5);
    tick();
    p[14].setValue(0);
    for (float rate : {1.f,-1.f}) {
        p[0].setValue(rate);
        float prev = 0;
        for (int i = 0; i < 2304; ++i) {
            p[4].setValue(i == 0);
            float y = tick();
            if (i >= 1024 && i%1024 < 240) REQUIRE(std::abs(y-prev) < 0.06f);
            float phase = float(i%1024)/1023;
            REQUIRE_THAT(out[3].getVoltage(), Near(10*(rate < 0 ? 1-phase : phase)));
            prev = y;
        }
    }
    // 256-sample clock, 1/2 division and snapped position.
    p[0].setValue(1);
    p[21].setValue(2);
    p[1].setValue(0.3f);
    p[2].setValue(0.5f);
    p[12].setValue(0);
    in[4].channels = 1;
    for (int i = 0; i <= 383; ++i) {
        in[4].setVoltage(i%256 == 0 ? 10 : 0);
        float x = tick();
        // The four-beat preview and measured clock agree on this take.
        REQUIRE_THAT(x, Near(4));
        REQUIRE_THAT(out[3].getVoltage(), Near(10.f*(i%128)/127));
    }
    // Hold both CVs from the hit, even when a loop wraps.
    p[21].setValue(3);
    p[1].setValue(0);
    p[2].setValue(1);
    p[8].setValue(1);
    p[9].setValue(1);
    in[1].channels = in[2].channels = 1;
    in[1].setVoltage(10);
    in[2].setVoltage(-5);
    in[4].setVoltage(10);
    REQUIRE_THAT(tick(), Near(-4));
    in[4].setVoltage(0);
    in[1].setVoltage(0);
    in[2].setVoltage(0);
    for (int i = 1; i <= 129; ++i) {
        REQUIRE_THAT(tick(), Near(-4));
        REQUIRE_THAT(out[3].getVoltage(), Near(10.f*(i%128)/127));
    }
    p[0].setValue(-1);
    in[4].setVoltage(10);
    REQUIRE_THAT(tick(), Near(4));
    REQUIRE_THAT(out[3].getVoltage(), Near(10));
    in[4].setVoltage(0);
    tick();
    REQUIRE_THAT(out[3].getVoltage(), Near(10.f*510/511));
    // Step across the two halves, wrap, then reset to the base using Play.
    p[21].setValue(4);
    for (float v : {4.f,-4.f,4.f}) {
        in[4].setVoltage(10);
        REQUIRE_THAT(tick(), Near(v));
        in[4].setVoltage(0);
        tick();
    }
    p[4].setValue(1);
    REQUIRE_THAT(tick(), Near(4));
    p[4].setValue(0);
    // Finishing a one-shot preserves the next step. Stop resets it.
    p[3].setValue(0);
    for (int i = 0; i < 512; ++i) tick();
    REQUIRE_THAT(tick(), Near(0));
    in[4].setVoltage(10);
    REQUIRE_THAT(tick(), Near(-4));
    in[4].setVoltage(0);
    p[11].setValue(1);
    REQUIRE_THAT(tick(), Near(0));
    p[11].setValue(0);
    in[4].setVoltage(10);
    REQUIRE_THAT(tick(), Near(4));
    in[4].setVoltage(0);
    p[3].setValue(1);
    p[0].setValue(1);
    p[1].setValue(0.3f);
    p[2].setValue(0.5f);
    in[1].channels = in[2].channels = 0;
    // A live cable overrides each internal trim. Hold survives serialization.
    in[4].channels = 0;
    p[21].setValue(0);
    p[22].setValue(1);
    for (int i = 7; i <= 10; ++i) p[i].setValue(1);
    p[4].setValue(1);
    tick();
    p[4].setValue(0);
    p[22].setValue(2);
    auto held = m->dataToJson();
    for (int i = 0; i < 4096; ++i) tick();
    auto later = m->dataToJson();
    REQUIRE(json_equal(json_object_get(held,"trims"),json_object_get(later,"trims")));
    REQUIRE(json_number_value(json_array_get(json_object_get(held,"trims"),0)) != 0);
    in[6].channels = in[1].channels = in[2].channels = in[5].channels = 1;
    p[4].setValue(1);
    REQUIRE_THAT(tick(), Near(4));
    p[4].setValue(0);
    tick();
    REQUIRE_THAT(out[3].getVoltage(), Near(10.f/3));
    m->dataFromJson(held);
    auto restored = m->dataToJson();
    REQUIRE(json_equal(json_object_get(held,"trims"),json_object_get(restored,"trims")));
    json_decref(restored);
    json_decref(later);
    json_decref(held);
}

TEST_CASE_METHOD(TestRackContext, "Weber transitions", "[weber]") {
    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& in = m->inputs;
    auto& out = m->outputs;
    int frame = 0;
    for (float hz : {44100.f, 48000.f, 96000.f}) {
        auto tick = [&]() { m->process({hz, 1.f/hz, frame++}); };
        m->onReset({});
        in[8].channels = in[9].channels = out[0].channels = out[1].channels = 1;
        in[8].setVoltage(3);
        in[9].setVoltage(-2);
        p[12].setValue(0);
        for (int i = 0; i < 2048; ++i) {
            p[14].setValue(i == 0);
            tick();
        }
        p[3].setValue(1);
        p[14].setValue(1);
        tick();
        p[14].setValue(0);
        // Stereo DC exposes control discontinuities without a carrier.
        // The first hit must keep the same head and both channel voltages.
        in[0].channels = 1;
        for (int i = 0; i < 32; ++i) {
            float l = out[0].getVoltage(), r = out[1].getVoltage();
            float phase = out[3].getVoltage();
            m->onRandomize({});
            REQUIRE(p[13].getValue() == 0);
            tick();
            REQUIRE(std::abs(out[0].getVoltage()-l) < 0.001f);
            REQUIRE(std::abs(out[1].getVoltage()-r) < 0.001f);
            float next = out[3].getVoltage();
            REQUIRE((next == 0 || std::abs(next-phase-10.f/2047) < 1e-5f));
            for (int j = 0; j < int(hz * (i%2 ? .012f : .003f)); ++j) {
                l = out[0].getVoltage();
                r = out[1].getVoltage();
                tick();
                REQUIRE(std::abs(out[0].getVoltage()-l) < 0.06f);
                REQUIRE(std::abs(out[1].getVoltage()-r) < 0.06f);
            }
        }
        in[0].channels = 0;
        float l = out[0].getVoltage(), r = out[1].getVoltage();
        m->onReset({});
        REQUIRE((out[2].getVoltage() == 0 && out[3].getVoltage() == 0));
        tick();
        REQUIRE((out[0].getVoltage() == l && out[1].getVoltage() == r));
        for (int i = 0; i <= int(hz * .002f)+1; ++i) {
            tick();
            REQUIRE(std::abs(out[0].getVoltage()-l) < 0.07f);
            REQUIRE(std::abs(out[1].getVoltage()-r) < 0.07f);
            l = out[0].getVoltage();
            r = out[1].getVoltage();
        }
        REQUIRE((l == 0 && r == 0));
        // A high LOOP cable resumes the tape through the same transition.
        in[3].channels = 1;
        in[3].setVoltage(10);
        p[5].setValue(.5f);
        for (int i = 0; i < 200; ++i) tick();
        m->onReset({});
        tick();
        REQUIRE(out[0].getVoltage() == 1.5f);
        for (int i = 0; i < 200; ++i) tick();
        REQUIRE((out[0].getVoltage() == 3 && out[1].getVoltage() == -2));
        in[3].channels = 0;
    }
}

TEST_CASE_METHOD(TestRackContext, "Weber settings", "[weber]") {
    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    auto& p = m->params;
    auto& in = m->inputs;
    int frame = 0;
    auto tick = [&]() {
        m->process({48000, 1.f / 48000, frame++});
        return m->outputs[0].getVoltage();
    };
    auto defaults = [&]() {
        for (auto* q : m->paramQuantities) REQUIRE(q->getValue() == q->getDefaultValue());
        for (auto& out : m->outputs) REQUIRE(out.getVoltage() == 0);
        for (auto& light : m->lights) REQUIRE(light.getBrightness() == 0);
    };
    // Initialize finishes an in-progress take, even with TRIG held high.
    p[12].setValue(0);
    in[8].channels = in[4].channels = 1;
    in[8].setVoltage(2);
    in[4].setVoltage(10);
    p[14].setValue(1);
    tick();
    p[14].setValue(0);
    for (int i = 1; i < 4096; ++i) {
        if (i % 64 == 0) m->onRandomize({});
        REQUIRE(tick() == 2);
        REQUIRE((p[17].getValue() == 0 && p[6].getValue() == 0));
    }
    m->onReset({});
    defaults();
    REQUIRE(tick() == 0);
    in[4].setVoltage(0);
    tick();
    p[12].setValue(0);
    in[4].setVoltage(10);
    REQUIRE(tick() == 2);
    in[4].setVoltage(0);
    tick();
    // Rack history replays the module data after a parameter change.
    auto history = m->dataToJson();
    REQUIRE(json_is_true(json_object_get(history, "recorded")));
    p[0].setValue(-0.5f);
    p[1].setValue(0.25f);
    p[2].setValue(0.5f);
    p[3].setValue(1);
    p[8].setValue(-1);
    p[19].setValue(0.8f);
    p[21].setValue(4);
    int stocks = 0;
    for (int i = 0; i < 256; ++i) {
        m->onRandomize({});
        stocks |= 1 << int(p[17].getValue());
        REQUIRE((p[6].getValue() > 0 && p[6].getValue() <= 0.9f));
        REQUIRE(p[13].getValue() == 0); // Keep stepped slices stable.
        REQUIRE((p[0].getValue() == -0.5f && p[1].getValue() == 0.25f && p[2].getValue() == 0.5f));
        REQUIRE((p[3].getValue() == 1 && p[8].getValue() == -1 && p[12].getValue() == 0));
        REQUIRE((p[19].getValue() == 0.8f && p[21].getValue() == 4));
        for (int j : {4, 11, 14, 15}) REQUIRE(p[j].getValue() == 0);
        REQUIRE(std::isfinite(tick()));
    }
    REQUIRE(stocks == 15);
    m->dataFromJson(history);
    json_decref(history);
    m->onReset({});
    defaults();
    m->onRandomize({});
    REQUIRE((p[12].getValue() >= 0.5f && p[12].getValue() <= 2));
    in[8].channels = 0;
    for (const char* name : {"01 Clean Loop", "02 Half Speed Reel", "03 Reverse Pendulum",
                             "04 Eight Cuts", "05 Sixteen Steps", "06 Drifting Window",
                             "07 Last Four Seconds", "08 Fading Layers", "09 Clocked Stutter"}) {
        auto path = std::string("presets/Weber/") + name + ".vcvm";
        auto root = json_load_file(path.c_str(), 0, nullptr);
        REQUIRE((root && modelWeber->slug == json_string_value(json_object_get(root, "model"))));
        auto params = json_object_get(root, "params");
        REQUIRE(json_array_size(params) == p.size());
        for (size_t i = 0; i < p.size(); ++i) {
            auto entry = json_array_get(params, i);
            REQUIRE(json_integer_value(json_object_get(entry, "id")) == int(i));
            auto value = json_object_get(entry, "value");
            REQUIRE(json_is_number(value));
            float v = json_number_value(value);
            auto q = m->paramQuantities[i];
            REQUIRE((v >= q->minValue && v <= q->maxValue));
        }
        m->paramsFromJson(params);
        m->dataFromJson(json_object_get(root, "data"));
        json_decref(root);
        for (int j : {4, 11, 14, 15}) REQUIRE(p[j].getValue() == 0);
        if (!p[3].getValue()) {
            REQUIRE(tick() == 0);
            in[4].setVoltage(10);
        }
        float peak = 0;
        for (int i = 0; i < 128; ++i) {
            float v = tick();
            REQUIRE(std::isfinite(v));
            peak = std::max(peak, std::abs(v));
            in[4].setVoltage(0);
        }
        REQUIRE(peak > 0.1f);
        auto state = m->dataToJson();
        REQUIRE(json_is_true(json_object_get(state, "recorded")));
        json_decref(state);
    }
    m->onReset({});
    defaults();
    REQUIRE(tick() == 0);
    p[12].setValue(0);
    p[4].setValue(1);
    REQUIRE(tick() == 2);
}

TEST_CASE_METHOD(TestRackContext, "Weber file loading and playback", "[weber]") {
    REQUIRE(modelWeber->slug == "Weber");
    const char* path = "build/test/weber.WAV";
    drwav_data_format format = {drwav_container_riff, DR_WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 32};
    drwav file;
    REQUIRE(drwav_init_file_write(&file, path, &format, nullptr));
    float data[] = {0.2f, -0.2f, 0.4f, -0.4f, 0.6f, -0.6f, 0.8f, -0.8f};
    REQUIRE(drwav_write_pcm_frames(&file, 4, data) == 4);
    drwav_uninit(&file);

    std::unique_ptr<rack::Module> m(modelWeber->createModule());
    REQUIRE((m->params.size() == 23 && m->inputs.size() == 10 && m->outputs.size() == 4));
    m->outputs[1].channels = 1;
    m->params[12].setValue(0); // disable edge fades for exact frame tests
    auto load = [&](const char* name) {
        auto state = json_pack("{s:s,s:b}", "file_path", name, "sampler.is_looping", 1);
        m->dataFromJson(state);
        json_decref(state);
    };
    int frame = 0;
    auto tick = [&](float rate = 48000) {
        m->process({rate, 1/rate, frame++});
        return m->outputs[0].getVoltage();
    };
    auto expect = [&](float volts) {
        REQUIRE(std::abs(tick() - volts) < 0.0001f);
        REQUIRE(std::abs(m->outputs[1].getVoltage() + volts) < 0.0001f);
    };
    expect(0);
    for (int i = 0; i < 50; ++i) {
        load(path);
        load("build/test/missing.wav");
    }
    load(path);
    auto saved = m->dataToJson();
    REQUIRE(std::string(json_string_value(json_object_get(saved, "file_path"))) == path);
    REQUIRE(json_is_false(json_object_get(saved, "linear_cv")));
    json_decref(saved);
    float first = 0;
    for (int i = 0; !first && i < 2000; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        first = tick();
    }
    REQUIRE(std::abs(first - 1) < 0.0001f);
    expect(2);
    expect(3);
    expect(4);
    REQUIRE(m->outputs[2].getVoltage() == 10);
    expect(1);

    // A 1 ms fade spans 48 samples. Retriggering this four-frame loop
    // must give the same attack whether the previous sample was 1 or 3 V.
    auto retrigger = [&]() {
        m->params[12].setValue(1);
        m->params[4].setValue(1);
        float attack = tick();
        m->params[4].setValue(0);
        m->params[12].setValue(0);
        expect(2);
        return attack;
    };
    const float attack = retrigger();
    expect(3);
    const float repeated = retrigger();
    REQUIRE((attack > 0 && std::abs(repeated - attack) < 0.0001f));

    m->params[3].setValue(0);
    m->params[0].setValue(-0.5f);
    m->params[4].setValue(1);
    // Half-frame values from double-precision Blackman-sinc convolution.
    for (float x : {4.f, 3.563422f, 3.f, 2.5f, 2.f, 1.436578f, 1.f, 0.891975f, 0.f}) expect(x);
    m->params[4].setValue(0);
    m->params[0].setValue(1);
    m->params[1].setValue(0.25f);
    m->params[2].setValue(Basis::lengthKnob(0.5f));
    m->inputs[4].setVoltage(10);
    expect(2);
    expect(3);
    expect(0);
    m->inputs[4].setVoltage(0);
    m->inputs[3].channels = 1;
    m->inputs[3].setVoltage(10);
    m->inputs[0].setVoltage(1);
    // At 2x the alternating component is above output Nyquist.
    expect(2.5f);
    expect(2.5f);
    REQUIRE(std::abs(tick(96000) - 2) < 0.0001f);
    expect(2.5f);
    m->params[11].setValue(1);
    expect(0);
    m->params[11].setValue(0);
    expect(0);
    m->inputs[4].setVoltage(10);
    expect(2.5f);

    // Turn inside the fractional seam. Compare the entire ramp against
    // an independently integrated, periodic source coordinate.
    m->inputs[0].setVoltage(0);
    m->inputs[4].setVoltage(0);
    m->params[1].setValue(0);
    m->params[2].setValue(1);
    m->params[0].setValue(0.125f);
    m->params[4].setValue(1);
    for (int i = 0; i < 17; ++i) tick();
    m->params[4].setValue(0);
    m->params[0].setValue(-0.125f);
    Basis::Sample source;
    source.channels = 2;
    source.pcm.assign(data, data + 8);
    Basis::Varispeed reader;
    double pos = 17. / 8;
    for (int i = 1; i <= 48; ++i) {
        double step = 0.125 - i * 0.25 / 48;
        expect(5 * reader.read(source, 0, 4, true, pos, step).left);
        pos += step;
    }
    m->params[0].setValue(0);
    for (int i = 0; i < 100; ++i) tick();
    expect(0);
    REQUIRE(m->outputs[2].getVoltage() == 0);
    m->params[0].setValue(0.125f);
    for (int i = 0; i < 48; ++i) tick();
    expect(5 * reader.read(source, 0, 4, true, pos + 0.125, 0.125).left);
    load("");
    expect(0);
    REQUIRE(m->outputs[2].getVoltage() == 0);
    // Linear mode is opt-in and saved with the patch. With a centered
    // knob the same input now commands both speed and direction.
    m->params[0].setValue(0);
    m->inputs[0].setVoltage(-1);
    auto linear = json_pack("{s:s,s:b}", "file_path", path, "linear_cv", 1);
    m->dataFromJson(linear);
    json_decref(linear);
    saved = m->dataToJson();
    REQUIRE(json_is_true(json_object_get(saved, "linear_cv")));
    json_decref(saved);
    first = 0;
    for (int i = 0; !first && i < 2000; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        first = tick();
    }
    REQUIRE(std::abs(first - 4) < 0.0001f);
    expect(3);
    m->inputs[0].setVoltage(0);
    expect(2);
    m->inputs[0].setVoltage(1);
    expect(2);
    expect(3);
    REQUIRE(m->outputs[2].getVoltage() == 0);

    // Trigger at rest, then run a reverse one-shot via inverted depth.
    m->inputs[3].setVoltage(0);
    m->inputs[4].setVoltage(10);
    m->inputs[0].setVoltage(0);
    expect(0);
    expect(0);
    m->params[7].setValue(-0.5f);
    m->inputs[0].setVoltage(2);
    for (float x : {4.f, 3.f, 2.f, 1.f, 0.f}) expect(x);
    REQUIRE(m->outputs[2].getVoltage() == 10);
    m->onReset({});
    expect(0);
    REQUIRE(m->outputs[2].getVoltage() == 0);
    saved = m->dataToJson();
    REQUIRE(std::string(json_string_value(json_object_get(saved, "file_path"))) == path);
    REQUIRE(json_is_false(json_object_get(saved, "linear_cv")));
    json_decref(saved);
    m->inputs[0].setVoltage(0);
    auto preset = json_load_file("presets/Weber/01 Clean Loop.vcvm", 0, nullptr);
    REQUIRE(preset);
    m->paramsFromJson(json_object_get(preset, "params"));
    m->dataFromJson(json_object_get(preset, "data"));
    json_decref(preset);
    expect(0); // The patched low LOOP gate still overrides the preset.
    m->inputs[3].channels = 0;
    m->params[12].setValue(0);
    expect(1);
    expect(2);
    load("");
    expect(0);
    Basis::Loader loader;
    loader.request("build/test/missing.wav");
    for (int i = 0; i < 2000 && loader.view().status == Basis::Loader::Loading; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    REQUIRE(loader.view().status == Basis::Loader::Failed);
    std::remove(path);
}
