// SPDX-License-Identifier: GPL-3.0-or-later
// Lock-free single-producer / single-consumer queue for passing events to the audio thread.
#pragma once
#include <atomic>
#include <cstdint>

namespace dco {

struct Event {
    enum Type : uint8_t { NoteOn, NoteOff, Sustain, PitchBend, ModWheel, Aftertouch, Param, ParamCc, AllNotesOff, Panic, Quality } type;
    int32_t a = 0;   // note / param id / cc value
    int32_t b = 0;   // velocity / value7
    float f = 0.0f;  // param value
};

template <int CapacityPow2 = 1024>
class SpscQueue {
public:
    bool push(const Event& e) {
        const uint32_t w = write_.load(std::memory_order_relaxed);
        const uint32_t r = read_.load(std::memory_order_acquire);
        if (w - r >= CapacityPow2) return false;  // full: drop
        buf_[w & (CapacityPow2 - 1)] = e;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(Event& e) {
        const uint32_t r = read_.load(std::memory_order_relaxed);
        const uint32_t w = write_.load(std::memory_order_acquire);
        if (r == w) return false;
        e = buf_[r & (CapacityPow2 - 1)];
        read_.store(r + 1, std::memory_order_release);
        return true;
    }

private:
    static_assert((CapacityPow2 & (CapacityPow2 - 1)) == 0, "capacity must be a power of two");
    Event buf_[CapacityPow2];
    alignas(64) std::atomic<uint32_t> write_{0};
    alignas(64) std::atomic<uint32_t> read_{0};
};

} // namespace dco
