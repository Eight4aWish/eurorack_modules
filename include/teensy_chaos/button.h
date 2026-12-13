// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst
//
// Secret's one button, read apart from loop().
//
// Until 2026-12-13 loop() read the pin once a pass, and a pass is as long as its slowest
// step: four conversions from the CV converter (about 6 ms when the I2C bus answers, up to
// 50 ms a transfer when it does not), and a screen redraw. A tap that began and ended inside
// one pass was never seen, and a contact that bounced could be read as two presses, the
// second one getting past the rule that a press on a dark screen only wakes it. David's
// report that day: "sometimes the menu button seems to get ignored for a while and then it
// starts working again".
//
// So a timer samples the pin every millisecond, whatever loop() is doing. A level has to
// hold for kDebounceMs before it counts, each press is numbered, and each release is queued
// with how long the press lasted. loop() takes the queue when it comes round: late, if it
// was held up, but never missing a press. Platform-free, so the host test
// (tools/teensy_chaos/button_test.cpp) runs the same code.
#pragma once
#include <stdint.h>

namespace teensy_chaos {

class ButtonSampler {
public:
    static constexpr uint8_t kDebounceMs = 5;   // a level must hold this long to count
    static constexpr uint8_t kQueue      = 4;   // releases kept until loop() takes them

    struct Release {
        uint32_t pressNo;   // which press this ends, counted from 1 at power-on
        uint32_t heldMs;    // how long it was held
    };
    struct Snapshot {
        bool     down     = false;   // held now
        uint32_t downMs   = 0;       // when the press held now, or the last one, began
        uint32_t presses  = 0;       // presses begun since power-on
        uint8_t  released = 0;       // entries in rel[], oldest first
        Release  rel[kQueue];
    };

    // From the timer, once a millisecond. raw: true while the contact is closed.
    void tick(bool raw, uint32_t nowMs) {
        if (raw == down_) { run_ = 0; return; }
        if (++run_ < kDebounceMs) return;
        run_  = 0;
        down_ = raw;
        const uint32_t edgeMs = nowMs - (kDebounceMs - 1);   // when the level first changed
        if (raw) {
            downMs_ = edgeMs;
            ++presses_;
        } else if (n_ < kQueue) {
            rel_[n_].pressNo = presses_;
            rel_[n_].heldMs  = edgeMs - downMs_;
            ++n_;
        }
    }

    // From loop(), with the timer's interrupt held off: the button now, and every press
    // let go since the last call.
    void take(Snapshot& s) {
        s.down = down_; s.downMs = downMs_; s.presses = presses_; s.released = n_;
        for (uint8_t i = 0; i < n_; i++) s.rel[i] = rel_[i];
        n_ = 0;
    }

private:
    bool     down_ = false;
    uint8_t  run_  = 0, n_ = 0;
    uint32_t downMs_ = 0, presses_ = 0;
    Release  rel_[kQueue];
};

// How long a press was held, as the three things a press can mean.
enum Gesture : uint8_t { GESTURE_TAP = 0, GESTURE_HOLD = 1, GESTURE_LONG = 2 };
static inline Gesture gestureFor(uint32_t heldMs, uint32_t holdMs, uint32_t longMs) {
    return heldMs >= longMs ? GESTURE_LONG : (heldMs >= holdMs ? GESTURE_HOLD : GESTURE_TAP);
}

// The rule for a dark screen: a press that began while the screen was off wakes it and does
// nothing else, however long it is held. loop() tells this what it took from the sampler
// and whether the screen was on at the start of the pass; it answers which releases count.
class DarkPressRule {
public:
    // Call once a pass, before the releases are acted on.
    void seen(uint32_t presses, bool screenOn) {
        if (presses != seen_) {
            if (!screenOn) darkUpTo_ = presses;   // every press begun since the last pass found it dark
            seen_ = presses;
        }
    }
    bool wakeOnly(uint32_t pressNo) const { return pressNo <= darkUpTo_; }

private:
    uint32_t seen_ = 0, darkUpTo_ = 0;
};

}   // namespace teensy_chaos
