// SPDX-License-Identifier: MIT
// Host test for include/teensy_chaos/button.h: the sampler, the three gestures and the
// dark-screen rule, played through loop()s of different lengths.
//   c++ -std=c++17 -Iinclude tools/teensy_chaos/button_test.cpp -o /tmp/button_test && /tmp/button_test
#include "teensy_chaos/button.h"
#include <cstdio>
#include <string>
#include <vector>
using namespace teensy_chaos;

static const uint32_t HOLD = 500, LONG = 1500;
static int failures = 0;

struct Seg { uint32_t ms; bool level; };   // the contact's raw level for a stretch of time

// Plays the contact through the sampler at 1 ms, with a loop() that comes round every
// loopMs (stalls: extra waits at given times). Returns what loop() did, as letters:
// t tap, h hold, l long hold, w a press that only woke the screen.
static std::string play(const std::vector<Seg>& segs, uint32_t loopMs, bool screenStartsOn,
                        uint32_t stallAt = 0, uint32_t stallMs = 0) {
    ButtonSampler b; DarkPressRule dark; std::string out;
    bool screenOn = screenStartsOn;
    uint32_t now = 0, nextLoop = 0;
    for (const Seg& s : segs) {
        for (uint32_t i = 0; i < s.ms; i++, now++) {
            b.tick(s.level, now);
            if (now < nextLoop) continue;
            ButtonSampler::Snapshot snap; b.take(snap);
            dark.seen(snap.presses, screenOn);
            for (uint8_t k = 0; k < snap.released; k++) {
                if (dark.wakeOnly(snap.rel[k].pressNo)) { out += 'w'; continue; }
                out += "thl"[gestureFor(snap.rel[k].heldMs, HOLD, LONG)];
            }
            if (snap.down || snap.released) screenOn = true;   // any press wakes the screen
            nextLoop = now + loopMs;
            if (stallMs && now >= stallAt) { nextLoop += stallMs; stallMs = 0; }
        }
    }
    return out;
}


// What loop() did until 2026-12-13: the pin read once a pass, edges taken from one pass to
// the next. Kept here to show what the same presses did to it.
static std::string playOld(const std::vector<Seg>& segs, uint32_t loopMs, bool screenStartsOn,
                           uint32_t stallAt = 0, uint32_t stallMs = 0) {
    std::string out; bool screenOn = screenStartsOn, lastBtn = false, wakeOnly = false;
    uint32_t now = 0, nextLoop = 0, downMs = 0; uint8_t stage = 0;
    for (const Seg& s : segs) {
        for (uint32_t i = 0; i < s.ms; i++, now++) {
            if (now < nextLoop) continue;
            const bool btn = s.level;
            if (btn && !lastBtn) { downMs = now; stage = 0; wakeOnly = !screenOn; }
            if (btn && !wakeOnly) stage = (uint8_t)gestureFor(now - downMs, HOLD, LONG);
            if (!btn && lastBtn && wakeOnly) { wakeOnly = false; out += 'w'; }
            else if (!btn && lastBtn) {
                if (stage == 2) out += 'l'; else if (stage == 1) out += 'h';
                else if (now - downMs > 20) out += 't';
                stage = 0;
            }
            lastBtn = btn;
            if (btn) screenOn = true;
            nextLoop = now + loopMs;
            if (stallMs && now >= stallAt) { nextLoop += stallMs; stallMs = 0; }
        }
    }
    return out;
}

static void expect(const char* name, const std::string& got, const std::string& want) {
    const bool ok = got == want;
    if (!ok) failures++;
    printf("%-58s %-6s %s\n", name, got.c_str(), ok ? "ok" : ("FAIL, wanted " + want).c_str());
}

// A press of `ms` with contact bounce of `b` ms (alternating every millisecond) at each end.
static std::vector<Seg> press(uint32_t ms, uint32_t b = 0) {
    std::vector<Seg> v; v.push_back({50, false});
    for (uint32_t i = 0; i < b; i++) v.push_back({1, i % 2 == 0});
    v.push_back({ms, true});
    for (uint32_t i = 0; i < b; i++) v.push_back({1, i % 2 != 0});
    v.push_back({400, false});
    return v;
}
static std::vector<Seg> join(std::vector<Seg> a, const std::vector<Seg>& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

int main() {
    for (uint32_t loopMs : {1u, 7u, 30u, 250u}) {
        printf("loop() every %u ms\n", loopMs);
        expect("  tap, 60 ms",                              play(press(60), loopMs, true), "t");
        expect("  tap, 60 ms, 4 ms of bounce at each end",   play(press(60, 4), loopMs, true), "t");
        expect("  slow tap, 400 ms",                         play(press(400), loopMs, true), "t");
        expect("  hold, 700 ms",                             play(press(700), loopMs, true), "h");
        expect("  longer hold, 2 s",                         play(press(2000), loopMs, true), "l");
        expect("  two taps 400 ms apart",                    play(join(press(80), press(80)), loopMs, true), "tt");
        expect("  dark screen: a tap only wakes",            play(press(80), loopMs, false), "w");
        expect("  dark screen: a bouncing tap only wakes",   play(press(80, 4), loopMs, false), "w");
        expect("  dark screen: a 2 s hold only wakes",       play(press(2000, 4), loopMs, false), "w");
        expect("  dark screen: wake, then a tap counts",     play(join(press(80, 4), press(80, 4)), loopMs, false), "wt");
    }
    printf("a 300 ms stall in loop(), starting as the finger goes down\n");
    expect("  tap, 60 ms, inside the stall",              play(press(60), 7, true, 45, 300), "t");
    expect("  noise: 3 ms of closed contact is no press", play({{50, false}, {3, true}, {200, false}}, 7, true), "");
    printf("\nthe old once-a-pass reading, same presses (for the record, not a test)\n");
    printf("  tap 60 ms, loop 7 ms: '%s'; loop 30 ms: '%s'; loop 250 ms: '%s'; inside a 300 ms stall: '%s'\n",
           playOld(press(60), 7, true).c_str(), playOld(press(60), 30, true).c_str(),
           playOld(press(60), 250, true).c_str(), playOld(press(60), 7, true, 45, 300).c_str());
    printf("  dark screen, a bouncing tap (wanted 'w'), loop 1 ms: '%s'; loop 7 ms: '%s'\n",
           playOld(press(80, 4), 1, false).c_str(), playOld(press(80, 4), 7, false).c_str());
    printf("  tap 60 ms with 4 ms of bounce, loop 1 ms: '%s'\n", playOld(press(60, 4), 1, true).c_str());
    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
