// Copyright 2020 Christian Kauten, 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"
#include "rack_extensions/frame_sweep.hpp"
#include "dsp/sample.hpp"
#include "dsp/tape_transport.hpp"
#include "dsp/varispeed.hpp"
#include "dsp/reset_fade.hpp"
#include "rack_extensions/weber_panel.hpp"
#include <osdialog.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>

using namespace rack;
using Basis::Loader;

static const Basis::Varispeed resampler;

struct Weber : Module {
    enum Params {
        RATE, POSITION, LENGTH, LOOP, PLAY, GAIN, DRIVE, LINEAR_DEPTH, POSITION_DEPTH,
        LENGTH_DEPTH, DRIVE_DEPTH, STOP, FADE, WOW, RECORD, DUB, BOUNCE,
        STOCK, RECALL, RETENTION, CONTINUOUS, TIMING, MOTION, NUM_PARAMS
    };
    enum TriggerMode { Restart, ClockLength, ClockSnap, SelectSlice, StepSlices };
    enum Inputs {
        PITCH_CV, POSITION_CV, LENGTH_CV, LOOP_GATE, TRIGGER, DRIVE_CV,
        LINEAR, ADDRESS, IN_L, IN_R, NUM_INPUTS
    };
    enum Outputs { LEFT, RIGHT, CYCLE, PHASE, NUM_OUTPUTS };
    enum Lights { LOOP_LED, PLAY_LED, STOP_LED, RECORD_LED, DUB_LED, BOUNCE_LED, NUM_LIGHTS };

    Loader loader;
    dsp::SchmittTrigger trigger;
    dsp::PulseGenerator pulse;
    bool playing = false, wasLoop = false, wasPlay = false;
    double pos = 0;
    double velocity = 0, target = 0;
    int ramp = 0;
    float pauseGain = 1, edgeGain = 1;
    bool reverse = false, awaitingDirection = false, stationary = false;
    std::atomic<bool> linearCV{false};
    std::atomic<unsigned> viewRevision{0};
    Basis::MotionHistory<1> playhead;
    std::atomic<float> cursor{-1}, start{0}, end{1}, speed{1};

    Basis::TapeTone tone;
    Basis::DSP::ResetFade outputFade[2];
    // Run both playback colors on the same head during a randomization.
    struct ColorChange {
        Basis::TapeTone tone;
        int stock = 0;
        float drive = 0, wow = 0, fade = 0, remaining = 0;
        float weight() const { return remaining * remaining * (3 - 2 * remaining); }
    } previousColor;
    Basis::StereoFrame lastOutput{}, blendFrom{};
    float blend = 1, blendSamples = 0;
    bool moved = false, scanning = false;
    enum Notice { None, NoInput, NoTake, WrongRate, NeedsLoop };
    std::atomic<int> notice{None};
    int noticeTime = 0;
    bool wasBounce = false;
    Basis::Reel reels[2];
    std::atomic<int> bank{0}, historyFrames{0}, gridIndex{-1};
    Basis::Reel& take() { return reels[bank.load()]; }
    Basis::TapeClock ruler;
    Basis::TapeSlices slices;
    int timing = Restart;
    bool latchSlice = false;
    std::atomic<int> sliceNumber{0}, sliceTotal{1};
    Basis::TapeMotion motion;
    Basis::RecordAmp writer, historyAmp;
    Basis::TapeSplice splice;
    Basis::PunchOut punch;
    int previousLimit = 0, previousRecall = 0, savedBank = -1;
    double previousStep = 0;
    bool joined = false;
    std::atomic<float> offsets[4]{};
    static int seconds(int mode) { return mode ? 1 << mode : 0; }
    int mode(int id) {
        auto q = paramQuantities[id];
        return clamp(int(std::round(params[id].getValue())), 0, int(q->maxValue));
    }
    // Hold stores the four tape trims. A live cable always owns its channel.
    float trim(int i) {
        const int ports[] = {LINEAR, POSITION_CV, LENGTH_CV, DRIVE_CV};
        if (inputs[ports[i]].isConnected() || (!i && linearCV && inputs[PITCH_CV].isConnected())) return 0;
        return mode(MOTION) ? offsets[i].load() : 0;
    }
    float driveLevel() {
        return clamp(params[DRIVE].getValue() + trim(3) +
            inputs[DRIVE_CV].getVoltage()*params[DRIVE_DEPTH].getValue()/10, 0.f, 1.f);
    }
    std::atomic<bool> captured{false}, recording{false}, dubbing{false}, missing{false};
    bool restore = false, reflected = false, wasAddressed = false;
    int writeHead = 0, previousFirst = 0;
    unsigned savedRevision = 0;
    dsp::SchmittTrigger recButton, dubButton;

    Weber() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        configParam(RATE, -4, 4, 1, "Speed (negative reverses)", "×");
        configParam(POSITION, 0, 1, 0, "Position", "%", 0, 100);
        configParam(LENGTH, 0, 1, 1, "Length", "%", 65536, 100.f*65536/65535, -100.f/65535);
        configSwitch(LOOP, 0, 1, 0, "Loop", {"Off", "On"});
        configButton(PLAY, "Play / retrigger");
        configButton(STOP, "Stop");
        configParam(FADE, 0, 25, 1, "Fade / loop crossfade", " ms");
        configParam(GAIN, 0, 2, 1, "Gain", " dB", -10, 20);
        configParam(DRIVE, 0, 1, 0, "Tape drive", "%", 0, 100);
        configParam(LINEAR_DEPTH, -1, 1, 1, "Linear speed CV depth", "%", 0, 100);
        configParam(POSITION_DEPTH, -1, 1, 0, "Position CV depth", "%", 0, 100);
        configParam(LENGTH_DEPTH, -1, 1, 0, "Length CV depth", "%", 0, 100);
        configParam(DRIVE_DEPTH, -1, 1, 0, "Drive CV depth", "%", 0, 100);
        configParam(WOW, 0, 1, 0, "Wow and flutter", "%", 0, 100);
        configButton(RECORD, "Record / finish new take");
        configButton(DUB, "Overdub recorded take / finish");
        configSwitch(BOUNCE, 0, 1, 0, "Loop direction", {"Wrap", "Ping-pong"});
        configSwitch(STOCK, 0, 3, 0, "Tape stock", {"Studio", "Reel", "Cassette", "Dictaphone"});
        configSwitch(RECALL, 0, 4, 0, "Record", {"New take", "Last 2 s", "Last 4 s", "Last 8 s", "Last 16 s"});
        configParam(RETENTION, 0, 1, 1, "Previous layer retained", "%", 0, 100);
        configSwitch(CONTINUOUS, 0, 1, 0, "Overdub", {"One pass", "Repeat"});
        configSwitch(TIMING, 0, 4, 0, "TRIG", {"Restart", "Clock length", "Clock length and position", "Select slice", "Step slices"});
        configSwitch(MOTION, 0, 2, 0, "Tape motion", {"Off", "Run", "Hold"});
        for (int i = 0; i < NUM_PARAMS; ++i)
            paramQuantities[i]->randomizeEnabled = i == STOCK || i == DRIVE || i == WOW || i == FADE;
        for (int i = 0; i < 4; ++i) {
            offsets[i] = 0;
            paramQuantities[LINEAR_DEPTH+i]->description =
                "With Motion on and no cable, turn left for drift or right for a new value per pass.";
        }
        paramQuantities[RATE]->description = "Right-click for exact tape speeds. Double-click for normal playback.";
        paramQuantities[POSITION]->description = "Shorten Length to slide the window. Drag inside the waveform to move it.";
        paramQuantities[LENGTH]->description = "Drag across the full waveform to select a region. Double-click it to reset.";
        paramQuantities[FADE]->description = "Smooth loop joins and edits without changing the loop period. Set to zero for a hard cut.";
        paramQuantities[RECORD]->description = "New take or capture recent audio, as selected in the display.";
        paramQuantities[DUB]->description = "Layer audio over the recorded take. Click Dub on the display to set retention.";
        paramQuantities[BOUNCE]->description = "Turn on Loop to alternate forward and reverse playback.";
        paramQuantities[DRIVE]->description = "Saturate peaks, lift bass and soften treble. Studio at zero is transparent.";
        configInput(PITCH_CV, "Pitch (1 V/oct)");
        configInput(LINEAR, "Linear speed (1×/V at full depth)");
        configInput(ADDRESS, "Phase (0–10 V)");
        configInput(IN_L, "Record left / mono");
        configInput(IN_R, "Record right");
        configOutput(PHASE, "Window phase (0–10 V)");
        recButton.process(0.f);
        dubButton.process(0.f);
        configInput(POSITION_CV, "Position CV (10%/V at full depth)");
        configInput(LENGTH_CV, "Length CV (10%/V at full depth)");
        configInput(DRIVE_CV, "Drive CV (10%/V at full depth)");
        configInput(TRIGGER, "Restart, clock or slice (see timing menu)");
        configInput(LOOP_GATE, "Loop gate");
        configOutput(LEFT, "Left / mono");
        configOutput(RIGHT, "Right");
        configOutput(CYCLE, "End of cycle");
        trigger.process(0.f);
    }

    json_t* dataToJson() override {
        return json_pack("{s:s,s:b,s:b,s:i,s:[ffff]}", "file_path", captured ? "" : loader.view().path.c_str(),
                         "linear_cv", int(linearCV.load()), "recorded", int(captured.load()), "tape", 2,
                         "trims", offsets[0].load(), offsets[1].load(), offsets[2].load(), offsets[3].load());
    }

    void select(const std::string& path) {
        captured = recording = dubbing = missing = false;
        loader.request(path);
    }

    void dataFromJson(json_t* root) override {
        linearCV = json_is_true(json_object_get(root, "linear_cv"));
        auto path = json_string_value(json_object_get(root, "file_path"));
        // Factory settings carry no audio. Rack also reapplies dataFromJson
        // on undo/redo, when the active recording already lives in memory.
        bool recorded = json_is_true(json_object_get(root, "recorded"));
        bool keep = json_is_true(json_object_get(root, "keep_source"));
        if (!keep && !(recorded && captured))
            select(path ? path : "");
        resetTransport();
        restore = recorded && !captured;
        auto trims = json_object_get(root, "trims");
        for (int i = 0; i < 4; ++i)
            offsets[i] = clamp(float(json_number_value(json_array_get(trims, i))), -1.f, 1.f);
        if (!json_object_get(root, "tape")) {
            float a = params[POSITION].getValue(), b = params[LENGTH].getValue();
            params[POSITION].setValue(std::min(a,b));
            params[LENGTH].setValue(Basis::lengthKnob(std::abs(b-a)));
            params[DRIVE].setValue(0);
            params[DRIVE_DEPTH].setValue(0);
        }
        if (auto legacy = json_object_get(root, "sampler.is_looping"))
            params[LOOP].setValue(json_is_true(legacy));
    }

    void onAdd(const AddEvent&) override {
        motion.state = Basis::TapeMotion{}.state ^ uint32_t(id);
        if (!restore) return;
        // Momentary controls held at save time must not erase the saved take.
        params[RECORD].setValue(0);
        params[DUB].setValue(0);
        captured = take().load(system::join(getPatchStorageDirectory(), "take.wav"));
        missing = !captured;
        restore = false;
    }

    void onSave(const SaveEvent&) override {
        int index = bank;
        auto& reel = reels[index];
        unsigned revision = reel.revision;
        if (!captured) {
            if (!missing) system::remove(system::join(getPatchStorageDirectory(), "take.wav"));
            return;
        }
        auto path = system::join(createPatchStorageDirectory(), "take.wav");
        if (index == savedBank && savedRevision == revision && !recording && !dubbing && system::isFile(path)) return;
        if (!reel.save(path)) {
            WARN("Could not save Weber take to %s", path.c_str());
            return;
        }
        savedBank = index;
        savedRevision = revision;
    }

    void onRandomize(const RandomizeEvent&) override {
        // A take prints these settings permanently. Leave a live pass alone.
        if (recording || dubbing) return;
        if (playing) {
            // A second roll can interrupt a blend before either color is
            // audible on its own. Bridge from the actual mixed output.
            if (previousColor.remaining > 0) fadeFromOutput();
            previousColor.tone = tone;
            previousColor.stock = mode(STOCK);
            previousColor.drive = driveLevel();
            previousColor.wow = params[WOW].getValue();
            previousColor.fade = params[FADE].getValue();
            previousColor.remaining = 1;
        }
        // Darker stocks already compress and magnify wow. Keep the
        // strongest drift below about 15 cents even on a sustained note.
        struct Color { int stock; float drive, wow; };
        static const Color colors[] = {
            {Basis::Studio,     0.16f, 0.04f},
            {Basis::ReelToReel, 0.42f, 0.12f},
            {Basis::ReelToReel, 0.56f, 0.06f},
            {Basis::Cassette,   0.23f, 0.10f},
            {Basis::Cassette,   0.41f, 0.17f},
            {Basis::Dictaphone, 0.12f, 0.10f}
        };
        const auto& color = colors[random::u32() % (sizeof(colors) / sizeof(Color))];
        auto set = [&](int id, float value) {
            if (paramQuantities[id]->randomizeEnabled) params[id].setValue(value);
        };
        set(STOCK, color.stock);
        set(DRIVE, color.drive * (0.6f + 0.6f * random::uniform()));
        // Leave a stable clock or externally tuned voice in tune.
        if (params[WOW].getValue() != 0 || (mode(TIMING) == Restart &&
                !inputs[PITCH_CV].isConnected() && !inputs[LINEAR].isConnected()))
            set(WOW, color.wow * random::uniform());
        // Respect deliberate hard cuts and keep triggered attacks short.
        if (params[FADE].getValue() > 0)
            set(FADE, 0.5f + random::uniform() * (wasLoop ? 7.5f : 1.5f));
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        linearCV = false;
        resetTransport(true);
    }

    void fadeFromOutput() {
        for (int i = LEFT; i <= RIGHT; ++i)
            if (outputs[i].isConnected()) outputFade[i].start(outputs[i].getVoltage());
    }

    void bridgeOutput() {
        blendFrom = lastOutput;
        blend = 0;
    }

    void resetTransport(bool initialize = false) {
        bool sounding = outputs[LEFT].getVoltage() != 0 || outputs[RIGHT].getVoltage() != 0;
        for (auto& fade : outputFade) fade = {};
        if (initialize && (sounding || playing || recording || dubbing)) fadeFromOutput();
        previousColor = {};
        if (dubbing) punch.finish(take(), writeHead, params[FADE].getValue());
        if (recording || dubbing) ++take().revision;
        recording = dubbing = false;
        playing = wasLoop = wasPlay = wasAddressed = wasBounce = false;
        reflected = reverse = awaitingDirection = stationary = false;
        moved = scanning = joined = false;
        writeHead = previousFirst = previousLimit = previousRecall = 0;
        pos = previousStep = 0;
        blend = pauseGain = edgeGain = 1;
        lastOutput = blendFrom = {};
        splice = {};
        tone = {};
        writer = historyAmp = {};
        reels[1-bank.load()].available = 0;
        historyFrames = 0;
        motion = {};
        motion.state ^= uint32_t(id);
        ruler = {};
        slices = {};
        timing = Restart;
        gridIndex = -1;
        for (auto& x : offsets) x = 0;
        pulse.reset();
        trigger.reset();
        trigger.process(inputs[TRIGGER].getVoltage(), 0.1f, 1.f);
        recButton.process(0.f);
        dubButton.process(0.f);
        notice = None;
        noticeTime = 0;
        cursor = -1;
        start = 0;
        end = 1;
        speed = params[RATE].getValue();
        ++viewRevision;
        playhead.head = 0;
        playhead.elapsed = 0;
        for (auto& light : lights) light.setBrightness(0);
        outputs[CYCLE].setVoltage(0);
        outputs[PHASE].setVoltage(0);
        for (int i = LEFT; i <= RIGHT; ++i)
            if (!outputFade[i].remaining) outputs[i].setVoltage(0);
    }

    void process(const ProcessArgs& args) override {
        bool changed = loader.poll() && !captured;
        bool stop = params[STOP].getValue() > 0;
        bool rec = recButton.process(params[RECORD].getValue());
        bool dub = dubButton.process(params[DUB].getValue());
        bool loop = inputs[LOOP_GATE].getNormalVoltage(10 * params[LOOP].getValue()) >= 1;
        bool bounce = params[BOUNCE].getValue() > 0;
        if (noticeTime && !--noticeTime) notice = None;
        if (bounce && !wasBounce && !loop) {
            notice = NeedsLoop;
            noticeTime = int(2 * args.sampleRate);
        }
        wasBounce = bounce;
        if (loop && notice == NeedsLoop) notice = None;
        const int recall = mode(RECALL);
        const int stock = mode(STOCK);
        bool patched = inputs[IN_L].isConnected() || inputs[IN_R].isConnected();
        float left = inputs[IN_L].getVoltage();
        Basis::StereoFrame input{left / 5, inputs[IN_R].getNormalVoltage(left) / 5};
        auto& spare = reels[1-bank.load()];
        if (!recall || previousRecall != recall || !patched || spare.rate != args.sampleRate) {
            spare.available = 0;
            historyAmp = {};
        }
        previousRecall = recall;
        if (recall && patched) {
            auto audio = historyAmp.print(input, stock, driveLevel(), args.sampleTime);
            spare.roll(audio.left, audio.right, args.sampleRate);
        }
        historyFrames = spare.available;

        bool finish = false;
        if (recording || dubbing) {
            if (dubbing && writeHead == take().frames && mode(CONTINUOUS) && patched && !stop && !rec && !dub) {
                // Smooth the monitor only. Keep the feedback period and
                // retained layer independent of the output crossfade.
                if (writeHead >= 8 && !splice.matched(take(), 0, writeHead)) bridgeOutput();
                writeHead = 0;
                ++take().revision;
                pulse.trigger(0.001f);
            }
            finish = stop || rec || dub || !patched || args.sampleRate != take().rate
                || writeHead == (dubbing ? take().frames.load() : int(Basis::Reel::capacity));
        } else if (!stop && (rec || dub)) {
            notice = dub && !captured ? NoTake : !patched ? NoInput :
                     dub && args.sampleRate != take().rate ? WrongRate : None;
            noticeTime = int(2 * args.sampleRate);
            if (notice == None) {
                writer = {};
                writeHead = 0;
                if (rec && recall) {
                    spare.keep(int(seconds(recall) * args.sampleRate));
                    take().available = 0;
                    bank = 1-bank.load();
                    historyFrames = 0;
                    finish = true;
                } else {
                    if (rec) take().begin(args.sampleRate);
                    recording = rec;
                    dubbing = !rec;
                }
                captured = true;
                missing = false;
                changed = true;
            }
        }
        auto& reel = take();
        if ((recording || dubbing) && !finish) {
            if (dubbing) {
                punch.remember(reel, writeHead);
                input = reel.layer(writeHead, input, params[RETENTION].getValue());
            }
            auto audio = writer.print(input, stock, driveLevel(), args.sampleTime);
            reel.write(writeHead++, audio.left, audio.right, dubbing);
            start = 0;
            end = 1;
        }
        if (finish) {
            if (dubbing) punch.finish(reel, writeHead, params[FADE].getValue());
            recording = dubbing = false;
            ++reel.revision;
            changed = true;
        }
        lights[RECORD_LED].setBrightness(recording);
        lights[DUB_LED].setBrightness(dubbing);
        lights[BOUNCE_LED].setBrightness(params[BOUNCE].getValue());
        if (changed) {
            playing = false;
            reflected = false;
            tone = {};
            previousColor = {};
            splice = {};
            joined = false;
            previousLimit = 0;
            pulse.reset();
        }
        bool addressed = inputs[ADDRESS].isConnected();
        bool phaseChanged = addressed != wasAddressed;
        bool play = params[PLAY].getValue() > 0;
        bool edge = trigger.process(inputs[TRIGGER].getVoltage(), 0.1f, 1.f);
        const int previousTiming = timing;
        timing = mode(TIMING);
        bool wired = inputs[TRIGGER].isConnected();
        bool launch = ruler.tick((timing == ClockLength || timing == ClockSnap) && wired, edge, args.sampleRate);
        if (changed || stop || timing != previousTiming || (!wired && slices.started) || (play && !wasPlay))
            slices = {};
        latchSlice = wired && !stop && (edge || (play && !wasPlay));
        bool fire = launch || (!loop && edge)
            || (play && !wasPlay) || (loop && (!wasLoop || changed))
            || (addressed && (!wasAddressed || changed)) || finish;
        if (mode(MOTION) == 1 && (fire || playing) && !recording && !dubbing) {
            motion.newTurn |= fire;
            for (int i = 0; i < 4; ++i)
                offsets[i] = motion.advance(i, params[LINEAR_DEPTH+i].getValue(), args.sampleTime);
            motion.newTurn = false;
        }
        if ((!ruler.period && timing < ClockSnap) || changed || recording || dubbing) gridIndex = -1;
        wasLoop = loop;
        wasPlay = play;
        wasAddressed = addressed;
        float l = 0, r = 0, head = -1;
        moved = false;
        blendSamples = std::min(2.f, params[FADE].getValue()) * 0.001f * args.sampleRate;
        outputs[PHASE].setVoltage(0);
        if ((recording || dubbing) && writeHead > 0) {
            if (dubbing) blendSamples = std::min(blendSamples, reel.frames.load() * 0.25f);
            float gain = 5 * params[GAIN].getValue();
            l = gain * reel.pcm[2*(writeHead-1)];
            r = gain * reel.pcm[2*(writeHead-1)+1];
            head = float(writeHead) / reel.frames;
        } else if (captured && reel.frames > 0) {
            render(args, reel, reel.frames, fire, loop, addressed, l, r, head);
        } else if (loader.active && !missing) {
            render(args, *loader.active, loader.active->frames(), fire, loop, addressed, l, r, head);
        }
        // A short raised-cosine transition takes the edge off a splice or
        // transport jump. Never restart the ramp on each tick of a CV sweep.
        if (blendSamples <= 1) blend = 1;
        else if (changed || (!recording && !dubbing &&
                 ((fire && !splice.remaining) || phaseChanged || (stop && cursor >= 0)))) {
            bridgeOutput();
        }
        scanning = moved;
        if (blend < 1) {
            blend = std::min(1.f, blend + 1.f / blendSamples);
            float w = 0.5f - 0.5f * std::cos(float(M_PI) * blend);
            l = blendFrom.left + w * (l - blendFrom.left);
            r = blendFrom.right + w * (r - blendFrom.right);
        }
        lastOutput = {l, r};
        cursor = head;
        playhead.push(args.sampleTime, {{head}});
        float leftOut = outputs[RIGHT].isConnected() ? l : (l + r) * 0.5f;
        outputs[LEFT].setVoltage(outputFade[0].process(leftOut, args.sampleTime));
        outputs[RIGHT].setVoltage(outputFade[1].process(r, args.sampleTime));
        if (previousColor.remaining > 0)
            previousColor.remaining = std::max(0.f, previousColor.remaining - 100.f * args.sampleTime);
        outputs[CYCLE].setVoltage(pulse.process(args.sampleTime) ? 10.f : 0.f);
        lights[PLAY_LED].setSmoothBrightness(head >= 0, args.sampleTime);
        lights[LOOP_LED].setBrightness(loop);
        lights[STOP_LED].setBrightness(params[STOP].getValue());
    }

    template <typename Source>
    void render(const ProcessArgs& args, const Source& sample, int count, bool fire, bool loop,
                bool addressed, float& l, float& r, float& head) {
        float a = clamp(params[POSITION].getValue() + trim(1) + inputs[POSITION_CV].getVoltage() * params[POSITION_DEPTH].getValue() / 10, 0.f, 1.f);
        float length = clamp(params[LENGTH].getValue() + trim(2) + inputs[LENGTH_CV].getVoltage() * params[LENGTH_DEPTH].getValue() / 10, 0.f, 1.f);
        int span = clamp(int(std::round(Basis::windowSize(length) * count)), 1, count);
        int first = std::min(count - span, int(std::round(a * count)));
        if (timing >= SelectSlice) {
            // With TRIG patched, hold both CVs through the whole shot, even
            // across loop wraps. Preview the selection live before the first hit.
            if (latchSlice || !slices.started) {
                slices.select(a, length, count, timing == StepSlices, latchSlice);
                gridIndex = slices.division;
                sliceNumber = slices.index + 1;
                sliceTotal = slices.total;
            }
            first = slices.boundary(slices.index, count);
            span = slices.boundary(slices.index + 1, count) - first;
        } else if (ruler.period || timing == ClockSnap) {
            int division = Basis::TapeClock::division(length);
            gridIndex = division;
            span = ruler.frames(division, sample.rate, count);
            first = std::min(count-span, int(std::round(a*count)));
            if (timing == ClockSnap)
                first = std::min((count-span)/span, int(std::round(a*count/span))) * span;
        }
        int limit = first + span;
        int oldFirst = previousFirst, oldLimit = previousLimit;
        double oldPos = pos;
        bool wasRunning = playing;
        previousLimit = limit;
        // Carry the local head position when scanning a moving loop.
        if (loop && !fire && !addressed && playing) {
            moved = std::abs(first - previousFirst) > 4;
            pos += first - previousFirst;
        }
        previousFirst = first;
        start = float(first) / count;
        end = float(limit) / count;
        // Smooth the signed knob through zero, leaving audio-rate CV
        // modulation and the initial speed of each trigger sample-accurate.
        double knob = params[RATE].getValue();
        if (fire || !playing) {
            velocity = target = knob;
            ramp = 0;
        } else if (knob != target) {
            target = knob;
            ramp = std::max(1, int(args.sampleRate * 0.001));
        }
        if (ramp > 0) {
            velocity = ramp == 1 ? target : velocity + (target - velocity) / ramp;
            --ramp;
        }
        const float cv = clamp(inputs[PITCH_CV].getVoltage() * (linearCV ? params[LINEAR_DEPTH].getValue() : 1.f), -10.f, 10.f);
        const double linear = clamp(inputs[LINEAR].getVoltage() * params[LINEAR_DEPTH].getValue(), -10.f, 10.f);
        double motor = std::max(-4., std::min(4., velocity + trim(0)));
        double rate = linearCV.load() ? motor + cv + linear : motor * std::exp2(cv) + linear;
        const int stock = mode(STOCK);
        float oldWeight = previousColor.weight();
        double wow = tone.motion(args.sampleTime, params[WOW].getValue(), stock);
        if (oldWeight > 0) {
            double oldWow = previousColor.tone.motion(args.sampleTime, previousColor.wow, previousColor.stock);
            wow += oldWeight * (oldWow - wow);
        }
        rate *= wow;
        bool bounce = loop && params[BOUNCE].getValue() && !addressed && span > 1;
        if (fire || !bounce) reflected = false;
        if (reflected) rate = -rate;
        speed = rate;
        const double step = rate * sample.rate / args.sampleRate;
        // Preserve short attacks. One-shots already have their own fade-in.
        if (!addressed && step != 0)
            blendSamples = std::min(blendSamples, float(span * 0.25 / std::abs(step)));
        if (fire && !loop && !addressed && !playing && cursor < 0 && blend == 1) blendSamples = 0;
        if (step != 0 || fire) reverse = step < 0;
        const int origin = reverse ? limit - 1 : first;

        if (fire) {
            playing = true;
            awaitingDirection = !addressed && step == 0;
            pauseGain = awaitingDirection ? 0 : 1;
            stationary = awaitingDirection;
            pos = origin;
        }
        // A trigger at rest has no direction yet. Position on the correct
        // edge when motion begins, even for a reverse one-shot.
        if (awaitingDirection && step != 0) {
            pos = origin;
            awaitingDirection = false;
            pauseGain = 1;
            if (loop) bridgeOutput();
        }
        if (params[STOP].getValue() > 0) {
            playing = false;
            splice.remaining = 0;
            joined = false;
        }
        if (playing) {
            bool relocated = false;
            if (addressed) {
                pos = first + double(span - 1) * clamp(inputs[ADDRESS].getVoltage() / 10, 0.f, 1.f);
                pauseGain = 1;
                stationary = false;
            } else {
                if (pos <= first - 1 || pos >= limit) {
                    relocated = true;
                    pos = origin;
                }
                if (bounce) pos = std::max(double(first), std::min(pos, double(limit-1)));
                else if (loop) {
                    // Reversing inside the fractional gap changes which
                    // endpoint the non-wrapping interpolator reads.
                    if (reverse ? pos > limit-1 : pos < first) {
                        relocated = true;
                        pos += reverse ? -span : span;
                    }
                } else if ((reverse && pos > limit - 1) || (!reverse && pos < first)) {
                    relocated = true;
                    pos = origin;
                }
            }
            head = float(std::max(double(first), std::min(pos, double(limit-1))) / count);
            outputs[PHASE].setVoltage(10 * clamp(float(pos-first) / std::max(1, span-1), 0.f, 1.f));
            // A sustained pause should not output DC. A single stationary
            // frame during reversal should not punch a hole in the sound.
            float delta = 1000.f * args.sampleTime;
            pauseGain = !addressed && step == 0 && stationary ? std::max(0.f, pauseGain - delta)
                                  : std::min(1.f, pauseGain + delta);
            stationary = step == 0;
            float fadeMs = params[FADE].getValue();
            fadeMs += oldWeight * (previousColor.fade - fadeMs);
            double duration = fadeMs * 0.001 * args.sampleRate;
            double fade = duration * std::abs(step);
            // A one-shot already ramps its attack. Blend the previous
            // output separately so that attack cannot mute the outgoing tail.
            // At a wrap oldPos already points into the next pass. Read
            // from the outgoing edge even if the trim moved on that tick.
            bool edit = !joined && (relocated || (moved && !scanning));
            if (addressed || !duration || (fire && (!loop || !step)) || oldLimit > count || splice.limit > count) {
                splice = {};
            } else if (wasRunning && oldLimit > oldFirst && (fire || edit)) {
                if (splice.remaining || joined || !previousStep) bridgeOutput();
                splice.begin(oldFirst, oldLimit, oldPos, previousStep, std::min(duration, double(blendSamples)));
            } else if (joined && !bounce && loop && oldLimit > oldFirst &&
                       (oldFirst != first || oldLimit != limit || !splice.matched(sample, first, limit))) {
                if (splice.remaining) bridgeOutput();
                double edge = previousStep < 0 ? oldFirst : oldLimit - 1;
                double samples = step ? std::min(duration, span * 0.25 / std::abs(step)) : duration;
                splice.begin(oldFirst, oldLimit, edge, -previousStep, samples);
            }
            joined = false;
            previousStep = step;
            auto audio = resampler.read(sample, first, limit, loop && !bounce && !addressed && !duration,
                                        pos, addressed ? 0 : step);
            audio = splice.mix(resampler, sample, audio);
            if (step != 0 || fire || addressed) edgeGain = 1;
            if (!loop && !addressed && fade > 0) {
                double distance = std::max(0., std::min(pos-first, limit-1-pos));
                edgeGain = std::min(1., (distance + std::abs(step)) /
                    (std::min(fade, (span-1)*0.5) + std::abs(step)));
            }
            const auto dry = audio;
            float tapeSpeed = addressed ? 1 : rate;
            audio = tone.process(dry, driveLevel(), tapeSpeed, args.sampleTime, stock);
            if (oldWeight > 0) {
                auto old = previousColor.tone.process(dry, previousColor.drive, tapeSpeed,
                                                      args.sampleTime, previousColor.stock);
                audio.left += oldWeight * (old.left - audio.left);
                audio.right += oldWeight * (old.right - audio.right);
            }
            float gain = 5 * params[GAIN].getValue() * pauseGain * edgeGain;
            l = audio.left * gain;
            r = audio.right * gain;
            if (addressed) return;
            pos += step;
            if (bounce) {
                // Fold arbitrary overshoot, even across multiple turns in one tick.
                double width = span - 1;
                double d = reverse ? limit-1-pos : pos-first;
                if (d >= width) {
                    pulse.trigger(0.001f);
                    motion.newTurn = true;
                    d = std::fmod(d, 2*width);
                    if (d >= width) {
                        reflected = !reflected;
                        d = 2*width - d;
                    }
                    pos = reverse ? limit-1-d : first+d;
                }
            } else if (reverse ? pos <= first - 1 : pos >= limit) {
                pulse.trigger(0.001f);
                playing = loop;
                joined = loop;
                motion.newTurn = true;
                double remainder = std::fmod(std::abs(pos-origin), span);
                pos = origin + (reverse ? -remainder : remainder);
            }
        }
    }
};

struct FileChange : history::ModuleAction {
    std::string before, after;
    void apply(const std::string& path) {
        if (auto m = dynamic_cast<Weber*>(APP->engine->getModule(moduleId)))
            m->select(path);
    }
    void undo() override { apply(before); }
    void redo() override { apply(after); }
};

static void selectFile(Weber* m, const std::string& path) {
    auto previous = m->loader.view().path;
    if (path != previous && !m->captured) {
        auto action = new FileChange;
        action->moduleId = m->id;
        action->name = path.empty() ? "clear sample" : "load sample";
        action->before = previous;
        action->after = path;
        APP->history->push(action);
    }
    m->select(path);
}

static void browse(Weber* m) {
    auto dir = system::getDirectory(m->loader.view().path);
    if (!system::isDirectory(dir)) dir.clear();
    auto filters = osdialog_filters_parse("Audio:wav,flac,mp3");
    char* path = osdialog_file(OSDIALOG_OPEN, dir.empty() ? nullptr : dir.c_str(), nullptr, filters);
    osdialog_filters_free(filters);
    if (path) {
        selectFile(m, path);
        std::free(path);
    }
}

// Each display segment edits Rack parameters, so the same settings can
// be automated, saved and undone without a second set of panel controls.
namespace {
const char* stocks[] = {"Studio", "Reel", "Cassette", "Dictaphone"};
const char* ratios[] = {"1/8", "1/4", "1/3", "1/2", "1", "2", "4"};
const int tapeTabs[] = {Weber::STOCK, Weber::RECALL, Weber::RETENTION, Weber::TIMING, Weber::MOTION};
const float tabEdges[] = {3, 54, 91, 138, 174, 221};

void changeTape(Weber* m, int id, float value, history::ComplexAction* group = nullptr) {
    auto q = m->paramQuantities[id];
    value = clamp(value, q->minValue, q->maxValue);
    float old = q->getValue();
    if (old == value) return;
    auto a = new history::ParamChange;
    a->moduleId = m->id;
    a->name = "set " + q->name;
    a->paramId = id;
    a->oldValue = old;
    a->newValue = value;
    q->setImmediateValue(value);
    if (group) group->push(a);
    else APP->history->push(a);
}

template<class Source>
void alignTape(Weber* m, const Source& source, int count) {
    if (!count) return;
    int span = clamp(int(std::round(Basis::windowSize(m->params[Weber::LENGTH].getValue())*count)), 1, count);
    int first = std::min(count-span, int(std::round(m->params[Weber::POSITION].getValue()*count)));
    int best = Basis::TapeSplice::align(source, count, first, span, std::min(1024, int(source.rate)/500));
    if (best != first) changeTape(m, Weber::POSITION, float(best)/count);
}

void printMotion(Weber* m) {
    auto group = new history::ComplexAction;
    group->name = "transfer tape motion to knobs";
    const int controls[] = {Weber::RATE, Weber::POSITION, Weber::LENGTH, Weber::DRIVE};
    for (int i = 0; i < 4; ++i)
        changeTape(m, controls[i], m->params[controls[i]].getValue() + m->trim(i), group);
    changeTape(m, Weber::MOTION, 0, group);
    if (group->isEmpty()) delete group;
    else APP->history->push(group);
}

void tapeMenu(Menu* menu, Weber* m, int id) {
    using W = Weber;
    auto option = [menu, m](int param, float value, std::string label) {
        menu->addChild(createCheckMenuItem(label, "",
            [=] { return m->params[param].getValue() == value; },
            [=] { changeTape(m, param, value); }));
    };
    switch (id) {
        case W::STOCK:
            menu->addChild(createMenuLabel("Tape stock • printed on record"));
            for (int i = 0; i < 4; ++i) option(id, i, stocks[i]);
            break;
        case W::RECALL:
            menu->addChild(createMenuLabel("Rec button"));
            option(id, 0, "Start a new take");
            for (int i = 1; i <= 4; ++i)
                option(id, i, string::f("Keep the last %d seconds", W::seconds(i)));
            break;
        case W::RETENTION:
            menu->addChild(createMenuLabel("Overdub"));
            option(W::CONTINUOUS, 0, "One pass");
            option(W::CONTINUOUS, 1, "Repeat until stopped");
            menu->addChild(new MenuSeparator);
            menu->addChild(createMenuLabel("Keep from previous pass"));
            for (int pct : {100, 98, 95, 90, 80, 70, 50, 25, 0})
                option(id, pct / 100.f, string::f("%d%%", pct));
            break;
        case W::TIMING:
            menu->addChild(createMenuLabel("TRIG input"));
            option(id, 0, "Restart on trigger");
            option(id, 1, "Clock length");
            option(id, 2, "Clock length and snap position");
            option(id, 3, "Select slice on trigger");
            option(id, 4, "Step slices on trigger");
            if (m->mode(id)) {
                bool slicing = m->mode(id) >= W::SelectSlice;
                menu->addChild(new MenuSeparator);
                menu->addChild(createMenuLabel(slicing ? "Slices per take (Length)" : "Length in clock intervals"));
                for (int i = 0; i < 7; ++i)
                    menu->addChild(createCheckMenuItem(slicing ? std::to_string(Basis::TapeSlices::count(i)) : ratios[i], "",
                        [=] { return Basis::TapeClock::division(m->params[W::LENGTH].getValue()) == i; },
                        [=] { changeTape(m, W::LENGTH, (i+0.5f)/7); }));
            }
            break;
        case W::MOTION:
            menu->addChild(createMenuLabel("Unpatched depths • left drifts, right varies per pass"));
            option(id, 0, "Off");
            option(id, 1, "Run");
            option(id, 2, "Hold");
            menu->addChild(createMenuItem("Transfer held motion to knobs", "",
                [m] { printMotion(m); }, m->mode(id) != 2));
            break;
    }
}
} // namespace

struct TapeDisplay : widget::Widget {
    Basis::FrameSweep sweep;
    Weber* m = nullptr;
    enum Handle { Idle = -1, LeftEdge, RightEdge, Slide, Select };
    Handle handle = Idle;
    float initial[2] = {}, anchor = 0, a0 = 0, b0 = 1, down = 0;
    float offset = 0, span = 1;
    bool drawing = false;
    std::weak_ptr<const Basis::Sample> shown;
    unsigned lastTake = 0, lastView = 0;

    float timeAt(float x) const {
        return offset + span * clamp((x - 6) / 212, 0.f, 1.f);
    }

    void onHoverScroll(const HoverScrollEvent& e) override {
        if (!m || e.pos.y < 19 || e.pos.y >= 58 || (!m->captured && !m->loader.view().sample)) return;
        float t = timeAt(e.pos.x);
        float x = (t - offset) / span;
        span = clamp(span * std::exp(-0.05f*e.scrollDelta.y), 1.f/1024, 1.f);
        offset = clamp(t - x*span, 0.f, 1.f-span);
        e.consume(this);
    }

    void onButton(const ButtonEvent& e) override {
        if (!m || e.action != GLFW_PRESS) return;
        if (e.pos.y >= 58 && (e.button == GLFW_MOUSE_BUTTON_LEFT || e.button == GLFW_MOUSE_BUTTON_RIGHT)) {
            handle = Idle;
            int tab = 0;
            while (tab < 4 && e.pos.x >= tabEdges[tab+1]) ++tab;
            if (tab == 4 && e.button == GLFW_MOUSE_BUTTON_LEFT && m->mode(Weber::MOTION) == 1)
                changeTape(m, Weber::MOTION, 2);
            else tapeMenu(createMenu(), m, tapeTabs[tab]);
            e.consume(this);
            return;
        }
        if (e.button != GLFW_MOUSE_BUTTON_LEFT) return;
        e.consume(this);
        handle = Idle;
        if (m->recording || m->dubbing) return;
        if ((!m->captured && m->loader.view().status != Loader::Ready) || e.pos.y < 19) {
            browse(m);
            return;
        }
        drawing = false;
        down = anchor = timeAt(e.pos.x);
        a0 = m->start;
        b0 = m->end;
        float left = std::abs(anchor-a0), right = std::abs(anchor-b0);
        bool inside = anchor > a0 && anchor < b0 && std::min(left,right) > span*5/212;
        if (m->gridIndex >= 0) {
            handle = Slide;
            if (!inside) a0 = anchor;
        } else if (e.mods & GLFW_MOD_SHIFT) handle = Select;
        else if (inside) handle = a0 == 0 && b0 == 1 ? Select : Slide;
        else handle = left < right ? LeftEdge : RightEdge;
        for (int i = 0; i < 2; ++i)
            initial[i] = APP->engine->getParamValue(m, Weber::POSITION+i);
        if (handle == LeftEdge || handle == RightEdge || (m->gridIndex >= 0 && !inside)) edit();
    }

    void onDoubleClick(const DoubleClickEvent& e) override {
        if (handle < 0) return;
        offset = 0;
        span = 1;
        APP->engine->setParamValue(m, Weber::POSITION, 0);
        if (m->gridIndex < 0) APP->engine->setParamValue(m, Weber::LENGTH, 1);
        onDragEnd(DragEndEvent{});
        e.consume(this);
    }

    void edit() {
        float a = a0, b = b0;
        if (handle == Select) {
            a = std::min(down, anchor);
            b = std::max(down, anchor);
        }
        if (handle == LeftEdge) a = std::min(anchor, b);
        if (handle == RightEdge) b = std::max(anchor, a);
        APP->engine->setParamValue(m, Weber::POSITION, a);
        if (handle != Slide)
            APP->engine->setParamValue(m, Weber::LENGTH, Basis::lengthKnob(b-a));
    }

    void onDragMove(const DragMoveEvent& e) override {
        if (handle < 0 || e.mouseDelta.x == 0) return;
        float delta = span * e.mouseDelta.x / (212 * getAbsoluteZoom());
        if (handle == Slide) {
            float width = m->gridIndex >= 0 ? m->end.load() - m->start.load() : Basis::windowSize(initial[1]);
            a0 = clamp(a0 + delta, 0.f, 1 - width);
        }
        else anchor = clamp(anchor + delta, 0.f, 1.f);
        if (handle == Select && !drawing) {
            if (std::abs(anchor-down) < span/212) return;
            drawing = true;
        }
        edit();
    }

    void onDragEnd(const DragEndEvent& e) override {
        if (handle < 0) return;
        auto group = new history::ComplexAction;
        group->name = "edit tape window";
        for (int i = 0; i < 2; ++i) {
            float value = APP->engine->getParamValue(m, Weber::POSITION+i);
            if (value == initial[i]) continue;
            auto action = new history::ParamChange;
            action->moduleId = m->id;
            action->paramId = Weber::POSITION+i;
            action->oldValue = initial[i];
            action->newValue = value;
            group->push(action);
        }
        if (group->isEmpty()) delete group;
        else APP->history->push(group);
        handle = Idle;
    }

    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0, 0, 224, 76, 5);
        nvgFillColor(vg, Basis::screenBackground());
        nvgFill(vg);
        nvgRestore(vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1 || !APP->window->uiFont) return;
        auto vg = args.vg;
        auto view = m ? m->loader.view() : Loader::View{};
        auto marker = Basis::pink();
        auto waveform = Basis::cyan();
        auto white = nvgRGB(238,245,245);
        auto muted = nvgRGB(143,166,177);
        nvgSave(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto text = [&](float x, float y, float size, NVGcolor color, std::string s, int align = NVG_ALIGN_LEFT) {
            nvgFontSize(vg, size);
            nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, color);
            nvgText(vg, x, y, s.c_str(), nullptr);
        };
        auto bar = [&](float x, float y, float w, float h, NVGcolor color) {
            nvgBeginPath(vg);
            nvgRect(vg, x, y, w, h);
            nvgFillColor(vg, color);
            nvgFill(vg);
        };
        bool writing = m && (m->recording || m->dubbing);
        int message = m ? m->notice.load() : Weber::None;
        const char* hints[] = {"", "Patch audio into L/M or R", "Record a take before Dub",
                               "Dub needs the original rate", "Turn on Loop for ping-pong"};
        text(6, 10, 10, marker, writing ? (m->recording ? "REC" : "DUB") : "+ LOAD");
        nvgSave(vg);
        nvgIntersectScissor(vg, 49, 0, message || writing ? 169 : 121, 19);
        auto reel = m && m->captured ? &m->take() : nullptr;
        int frames = reel ? reel->frames.load() : 0;
        int recall = m ? m->mode(Weber::RECALL) : 0;
        int motion = m ? m->mode(Weber::MOTION) : 0;
        int timing = m ? m->mode(Weber::TIMING) : 0;
        int division = m ? m->gridIndex.load() : -1;
        int stock = m ? m->mode(Weber::STOCK) : 0;
        std::string title = view.path.empty() ? "WAV / FLAC / MP3" : system::getFilename(view.path);
        if (frames) title = "Recorded tape";
        if (recall && !writing && !frames && !view.sample)
            title = "Rec keeps recent input";
        if (writing) title = m->recording ? "Press Rec to play" :
            m->mode(Weber::CONTINUOUS) ? "Dub repeats • Stop to end" : "Adding one pass";
        if (message) title = hints[message];
        text(50, 10, 10, message ? marker : white, title);
        nvgRestore(vg);
        if (!message && !writing && (frames || view.sample || !m)) {
            bool stopped = m && m->cursor < 0;
            bool loop = !m || m->lights[Weber::LOOP_LED].getBrightness() > 0;
            const char* state = stopped ? "STOP" : m && m->inputs[Weber::ADDRESS].isConnected() ? "PHASE"
                : !loop ? "PLAY" : m && m->params[Weber::BOUNCE].getValue() ? "PING" : "LOOP";
            text(218, 10, 10, stopped ? muted : waveform, state, NVG_ALIGN_RIGHT);
        }
        bar(6, 18, 212, 1, nvgRGB(45,62,68));
        if (!view.sample && m && !frames) {
            bool error = m->missing || view.status == Loader::Failed;
            text(112, 30, 12, error ? marker : waveform, error ? "Can't read sample" :
                view.status == Loader::Loading ? "Loading…" : recall ? "Rolling input" : "Drop audio here", NVG_ALIGN_CENTER);
            text(112, 46, 10, muted, error ? "Click to replace or retry" : view.status == Loader::Loading ? "Click to replace" :
                recall && m->historyFrames > 0 ? "Press Rec to keep it" : "or patch L/M and press Rec", NVG_ALIGN_CENTER);
        } else {
            unsigned take = frames ? reel->revision.load()*2 + m->bank.load() : 0;
            unsigned revision = m ? m->viewRevision.load() : 0;
            if (shown.lock() != view.sample || lastTake != take || lastView != revision) {
                lastView = revision;
                sweep = {};
                lastTake = take;
                shown = view.sample;
                offset = 0;
                span = 1;
            }
            float a = m ? m->start.load() : 0.12f;
            float b = m ? m->end.load() : 0.85f;
            float head = m ? m->cursor.load() : 0.42f;
            float left = clamp((a-offset)/span, 0.f, 1.f);
            float right = clamp((b-offset)/span, 0.f, 1.f);
            bar(6 + left*212, 21, (right-left)*212, 23, nvgRGB(8,29,34));
            // Keep the clock ruler anchored to the reel as the view zooms.
            float spacing = timing >= Weber::SelectSlice ? 1.f/m->sliceTotal.load() : division >= 0 ? b-a : 0.125f;
            if (spacing > 0) {
                while (spacing < span/32) spacing *= 2;
                float tick = std::ceil(offset/spacing)*spacing;
                for (; tick < offset+span; tick += spacing)
                    bar(6 + 212*(tick-offset)/span, 21, 0.6f, 22, nvgRGB(48,70,78));
            }
            for (int i = 0; i < 212; ++i) {
                float t = offset + span*i/212;
                float peak;
                if (frames) {
                    int n = (frames + Basis::Reel::block - 1) / Basis::Reel::block;
                    int lo = std::min(n-1, int(t*n));
                    int hi = clamp(int((t+span/212)*n), lo+1, n);
                    peak = 0;
                    for (int j = lo; j < hi; ++j) peak = std::max(peak, reel->peaks[reel->pcm.physical(j*Basis::Reel::block) / Basis::Reel::block].load());
                } else if (view.sample) {
                    const auto& peaks = view.sample->peaks;
                    int n = peaks.size();
                    int lo = std::min(n-1, int(t*n));
                    int hi = clamp(int((t+span/212)*n), lo+1, n);
                    peak = *std::max_element(peaks.begin()+lo, peaks.begin()+hi);
                } else {
                    peak = std::exp(-3.f*std::fmod(4*t, 1.f)) * (0.7f+0.3f*std::sin(i*13.f));
                }
                float h = clamp(peak*11, 0.5f, 11.f);
                bar(6 + 212*i/212.f, 32-h, 1, 2*h, t >= std::min(a,b) && t <= std::max(a,b)
                    ? waveform : nvgRGB(64,86,96));
            }
            for (float edge : {a,b}) {
                if (edge < offset || edge > offset+span) continue;
                float x = 6 + 212*(edge-offset)/span;
                bar(x-0.75f, 21, 1.5f, 22, marker);
                bar(x-3, edge == a ? 21 : 39, 6, 4, marker);
            }
            const float playPosition = m ? m->playhead.read(sweep, APP->window->getFrameTime())[0] : head;
            if (playPosition >= offset && playPosition <= offset+span) bar(6 + 212*(playPosition-offset)/span, 20, 1.5f, 24, white);
            double seconds = frames ? double(frames)/reel->rate : view.sample ? double(view.sample->frames()) / view.sample->rate : 1;
            double duration = (b-a)*seconds;
            if (writing) {
                double total = m->recording ? double(Basis::Reel::capacity)/reel->rate : seconds;
                double elapsed = m->recording ? seconds : head * seconds;
                text(6, 51, 9.5f, white, string::f("%.2f s   /   %.2f s", elapsed, total));
            } else {
                text(6, 51, 9.5f, muted, string::f("IN %.3fs", a*seconds));
                text(82, 51, 9.5f, muted, duration < 0.1 ? string::f("LEN %.2fms", duration*1000)
                    : string::f("LEN %.3fs", duration));
            }
            float speed = m ? m->speed.load() : 1.f;
            std::string value = speed == 0 ? "PAUSE" : string::f("%+.2f×", speed);
            if (writing) value = m->recording ? "REC" : "DUB";
            else if (m && m->inputs[Weber::ADDRESS].isConnected()) value = "PH";
            else if (m && m->linearCV.load()) value = "LIN " + value;
            text(218, 51, 9.5f, marker, value, NVG_ALIGN_RIGHT);
        }
        int keep = m ? int(std::round(100*m->params[Weber::RETENTION].getValue())) : 100;
        bool repeat = m && m->mode(Weber::CONTINUOUS);
        std::string timingLabel = "Free";
        if (timing >= Weber::SelectSlice) {
            bool step = timing == Weber::StepSlices;
            timingLabel = step ? "Step" : "Slice";
            if (division >= 0)
                timingLabel = string::f("%s%d/%d", step ? ">" : "", m->sliceNumber.load(), m->sliceTotal.load());
        } else if (timing) {
            timingLabel = division < 0 ? "Clock" :
                (timing == Weber::ClockSnap ? "#" : "×") + std::string(ratios[division]);
        }
        std::string captions[] = {
            stock == Basis::Dictaphone ? "Dicta" : stocks[stock],
            recall ? string::f("−%ds", Weber::seconds(recall)) : "Rec",
            string::f("%s %d", repeat ? "Dub+" : "Dub", keep),
            timingLabel,
            motion == 2 ? "Held" : motion == 1 ? "Hold" : "Motion"
        };
        bool active[] = {stock != 0, recall != 0, repeat || keep != 100, timing != 0, motion != 0};
        for (int i = 0; i < 5; ++i) {
            float x = tabEdges[i], width = tabEdges[i+1] - x;
            bar(x, 59, width-1, 15, active[i] ? nvgRGB(19,54,61) : Basis::screenField());
            text(x + width/2, 66, 9, i == 4 && motion == 2 ? marker : active[i] ? waveform : white,
                 captions[i], NVG_ALIGN_CENTER);
        }
        if (recall) {
            float amount = m->historyFrames.load() / (APP->engine->getSampleRate() * Weber::seconds(recall));
            bar(tabEdges[1], 73, 36*std::min(1.f, amount), 1, marker);
        }
        nvgRestore(vg);
    }
};

struct TapeDial : Basis::Dial<26> {
    void drawLayer(const DrawArgs& args, int layer) override {
        Basis::Dial<26>::drawLayer(args, layer);
        if (!module || layer != 1) return;
        auto m = static_cast<Weber*>(module);
        if (!m->mode(Weber::MOTION)) return;
        int index = paramId == Weber::DRIVE ? 3 : paramId;
        float amount = m->trim(index);
        if (!amount) return;
        auto q = getParamQuantity();
        float u = clamp((q->getValue()+amount-q->minValue)/(q->maxValue-q->minValue), 0.f, 1.f);
        float angle = minAngle + u*(maxAngle-minAngle);
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, 13 + 12*std::sin(angle), 13 - 12*std::cos(angle), 1.8f);
        nvgFillColor(args.vg, Basis::pink());
        nvgFill(args.vg);
    }
};

struct SpeedDial : TapeDial {
    void appendContextMenu(Menu* menu) override {
        auto* q = getParamQuantity();
        if (!q) return;
        menu->addChild(new MenuSeparator);
        for (float rate : {2.f, 1.f, 0.5f, 0.25f, 0.f, -0.25f, -0.5f, -1.f, -2.f}) {
            auto label = rate == 0 ? "Pause" : string::f("%+g×", rate);
            menu->addChild(createCheckMenuItem(label, "",
                [q, rate] { return q->getValue() == rate; },
                [q, rate] {
                    if (q->getValue() == rate) return;
                    auto action = new history::ParamChange;
                    action->name = "set tape speed";
                    action->moduleId = q->module->id;
                    action->paramId = q->paramId;
                    action->oldValue = q->getValue();
                    action->newValue = rate;
                    q->setImmediateValue(rate);
                    APP->history->push(action);
                }));
        }
    }
};

struct WeberWidget : ModuleWidget {
    explicit WeberWidget(Weber* m) {
        using P = Basis::WeberPanel;
        setModule(m);
        setPanel(new Basis::ThemedPanel<P>(240));
        for (float x : {7.5f, 232.5f})
            for (float y : {7.5f, 372.5f})
                addChild(createWidgetCentered<ThemedScrew>({x, y}));
        auto screen = createWidget<TapeDisplay>({8,25});
        screen->box.size = {224,76};
        screen->m = m;
        addChild(screen);
        addParam(createLightParamCentered<VCVLightButton<RedLight>>(P::transport(0), m, Weber::RECORD, Weber::RECORD_LED));
        addParam(createLightParamCentered<VCVLightButton<YellowLight>>(P::transport(1), m, Weber::DUB, Weber::DUB_LED));
        addParam(createLightParamCentered<VCVLightButton<GreenLight>>(P::transport(2), m, Weber::PLAY, Weber::PLAY_LED));
        addParam(createLightParamCentered<VCVLightButton<RedLight>>(P::transport(3), m, Weber::STOP, Weber::STOP_LED));
        addParam(createLightParamCentered<VCVLightLatch<YellowLight>>(P::transport(4), m, Weber::LOOP, Weber::LOOP_LED));
        addParam(createLightParamCentered<VCVLightLatch<GreenLight>>(P::transport(5), m, Weber::BOUNCE, Weber::BOUNCE_LED));
        const int knobs[] = {Weber::RATE, Weber::POSITION, Weber::LENGTH, Weber::DRIVE};
        const int cv[] = {Weber::LINEAR, Weber::POSITION_CV, Weber::LENGTH_CV, Weber::DRIVE_CV};
        for (int i = 0; i < 4; ++i) {
            if (i == 0) addParam(createParamCentered<SpeedDial>(P::column(i,163), m, knobs[i]));
            else addParam(createParamCentered<TapeDial>(P::column(i,163), m, knobs[i]));
            auto* depth = createParamCentered<Basis::Dial<16>>(P::column(i,201), m, Weber::LINEAR_DEPTH+i);
            depth->color = Basis::pink();
            depth->maxAngle = 0.75f * M_PI;
            depth->minAngle = -depth->maxAngle;
            addParam(depth);
            addInput(createInputCentered<ThemedPJ301MPort>(P::column(i,228), m, cv[i]));
        }
        const int small[] = {Weber::FADE, Weber::WOW, Weber::GAIN};
        for (int i = 0; i < 3; ++i)
            addParam(createParamCentered<Basis::Dial<22>>(P::utility(i), m, small[i]));
        addInput(createInputCentered<ThemedPJ301MPort>(P::utility(3), m, Weber::PITCH_CV));
        addInput(createInputCentered<ThemedPJ301MPort>(P::utility(4), m, Weber::LOOP_GATE));
        const int in[] = {Weber::IN_L, Weber::IN_R, Weber::TRIGGER, Weber::ADDRESS};
        const int out[] = {Weber::PHASE, Weber::CYCLE, Weber::LEFT, Weber::RIGHT};
        for (int i = 0; i < 4; ++i) {
            addInput(createInputCentered<ThemedPJ301MPort>(P::port(i), m, in[i]));
            addOutput(createOutputCentered<ThemedPJ301MPort>(P::port(i+4), m, out[i]));
        }
    }

    void onPathDrop(const PathDropEvent& e) override {
        if (module && !e.paths.empty()) {
            selectFile(getModule<Weber>(), e.paths.front());
            e.consume(this);
        }
    }

    void appendContextMenu(Menu* menu) override {
        if (auto m = getModule<Weber>()) {
            menu->addChild(new MenuSeparator);
            for (int id : tapeTabs)
                menu->addChild(createSubmenuItem(m->paramQuantities[id]->name, "",
                    [m,id](Menu* sub) { tapeMenu(sub, m, id); }));
            menu->addChild(new MenuSeparator);
            menu->addChild(createMenuItem("Match nearby loop edges", "", [m] {
                if (m->recording || m->dubbing || m->gridIndex >= 0) return;
                if (m->captured) {
                    auto& reel = m->take();
                    alignTape(m, reel, reel.frames);
                } else if (auto sample = m->loader.view().sample) {
                    alignTape(m, *sample, sample->frames());
                }
            }, m->recording || m->dubbing || m->gridIndex >= 0 || m->end - m->start >= 1));
            menu->addChild(createBoolMenuItem("Legacy linear V/OCT input", "",
                [m] { return m->linearCV.load(); },
                [m](bool enabled) { m->linearCV = enabled; }));
            menu->addChild(createMenuItem("Load sample…", "", [m] { browse(m); }));
            menu->addChild(createMenuItem(m->captured ? "Discard recorded take" : "Clear sample", "", [m] { selectFile(m, ""); }));
        }
    }
};

Model* modelWeber = createModel<Weber, WeberWidget>("Weber");
