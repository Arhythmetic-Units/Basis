// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp/sample.hpp"
#include <string.hpp>
#include <system.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <string>

#define DR_WAV_IMPLEMENTATION
#include "dep/dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dep/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "dep/dr_flac.h"

namespace Basis {

Loader::Loader() : worker(&Loader::run, this) {}

Loader::~Loader() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        quitting = true;
        ++generation;
    }
    wake.notify_one();
    worker.join();
}

void Loader::request(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex);
    ++generation;
    state.path = path;
    state.status = path.empty() ? Empty : Loading;
    state.sample.reset();
    pending.reset();
    changed = true;
    wake.notify_one();
}

void Loader::run() {
    unsigned seen = 0;
    std::unique_lock<std::mutex> lock(mutex);
    for (;;) {
        wake.wait(lock, [&] { return generation != seen; });
        if (quitting) return;
        seen = generation;
        const auto path = state.path;
        if (path.empty()) continue;
        lock.unlock();
        std::shared_ptr<Sample> sample;
        try {
            sample = decode(path, seen);
        } catch (const std::bad_alloc&) {
            // Treat allocation failure like an unreadable file.
        }
        lock.lock();
        // A request can replace the path while decode runs without the lock.
        // Publish only the result that still belongs to the current request.
        if (seen != generation) continue;
        state.status = sample ? Ready : Failed;
        state.sample = pending = sample;
        changed = true;
    }
}

std::shared_ptr<Sample> Loader::decode(const std::string& path, unsigned id) {
    auto sample = std::make_shared<Sample>();
    auto read = [&](unsigned channels, unsigned rate, std::function<size_t(float*, size_t)> block) {
        if (!rate || channels < 1 || channels > 2) return false;
        sample->channels = channels;
        sample->rate = rate;
        float buffer[8192];
        while (generation == id) {
            size_t count = block(buffer, 4096) * channels;
            if (!count) return !sample->pcm.empty();
            if (sample->pcm.size() + count > 64u * 1024 * 1024) return false;
            for (size_t i = 0; i < count; ++i) {
                if (!std::isfinite(buffer[i])) return false;
                buffer[i] = std::max(-2.f, std::min(2.f, buffer[i]));
            }
            sample->pcm.insert(sample->pcm.end(), buffer, buffer + count);
        }
        return false;
    };

    auto ext = rack::string::lowercase(rack::system::getExtension(path));
    bool ok = false;
    if (ext == ".wav") {
        drwav wav;
        if (!drwav_init_file(&wav, path.c_str(), nullptr)) return {};
        std::unique_ptr<drwav, decltype(&drwav_uninit)> close(&wav, drwav_uninit);
        ok = read(wav.channels, wav.sampleRate, [&](float* p, size_t n) {
            return drwav_read_pcm_frames_f32(&wav, n, p);
        });
    } else if (ext == ".flac") {
        std::unique_ptr<drflac, decltype(&drflac_close)> flac(
            drflac_open_file(path.c_str(), nullptr), drflac_close);
        if (!flac) return {};
        ok = read(flac->channels, flac->sampleRate, [&](float* p, size_t n) {
            return drflac_read_pcm_frames_f32(flac.get(), n, p);
        });
    } else if (ext == ".mp3") {
        drmp3 mp3;
        if (!drmp3_init_file(&mp3, path.c_str(), nullptr)) return {};
        std::unique_ptr<drmp3, decltype(&drmp3_uninit)> close(&mp3, drmp3_uninit);
        ok = read(mp3.channels, mp3.sampleRate, [&](float* p, size_t n) {
            return drmp3_read_pcm_frames_f32(&mp3, n, p);
        });
    }
    if (!ok) return {};
    sample->peaks.resize(std::min<size_t>(12288, sample->frames()));
    for (size_t i = 0; i < sample->pcm.size(); ++i) {
        if (!(i % 8192) && generation != id) return {};
        auto& peak = sample->peaks[i * sample->peaks.size() / sample->pcm.size()];
        peak = std::max(peak, std::abs(sample->pcm[i]));
    }
    return sample;
}

} // namespace Basis
