// Copyright 2026 ArhythmeticUnits
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Basis {

// Decoded PCM is interleaved at the source rate in Hz. Call frames()
// only after the decoder has validated the mono or stereo channel count.
struct Sample {
    unsigned rate = 0, channels = 0;
    std::vector<float> pcm;
    std::vector<float> peaks;
    size_t frames() const { return pcm.size() / channels; }
};

// One worker per player. Superseded requests are cancelled between decode
// blocks. Allocation and reclamation both stay off the audio thread.
struct Loader {
    enum Status { Empty, Loading, Ready, Failed };
    struct View {
        std::string path;
        Status status = Empty;
        std::shared_ptr<const Sample> sample;
    };

    Loader();
    ~Loader();
    void request(const std::string& path);
    View view() {
        std::lock_guard<std::mutex> lock(mutex);
        // Reclaim a swapped-out clip on the next UI refresh, even on clear.
        if (!changed.load()) pending.reset();
        return state;
    }

    // Audio thread only. The previous clip stays in pending until the next
    // UI refresh or request, so a real-time callback never frees a large allocation.
    std::shared_ptr<const Sample> active;
    bool poll() {
        if (!changed.load()) return false;
        std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
        if (!lock || !changed.exchange(false)) return false;
        active.swap(pending);
        return true;
    }

private:
    View state;
    std::shared_ptr<const Sample> pending;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<unsigned> generation{0};
    std::atomic<bool> changed{false};
    bool quitting = false;
    std::thread worker;
    void run();
    std::shared_ptr<Sample> decode(const std::string& path, unsigned id);
};

} // namespace Basis
