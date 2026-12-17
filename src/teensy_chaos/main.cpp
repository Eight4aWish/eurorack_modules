// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst
//
// Secret on the Teensy Chaos hardware: Teensy 4.1, Audio Shield (SGTL5000), 128x64 OLED,
// ADS1115 CV inputs, MCP4822 CV outputs. The DSP is libs/chaos_core, a copy of the one
// Secret runs on the Alchemy Lab: twenty-four models, played through Voice::setPitch() so
// V/OCT plays notes and TAME runs from free chaos to a locked tone. This file is the
// platform layer: panel, jacks, the audio callback, the load governor and the screen.
//
// It replaced the Chaos firmware on 2026-11-11 (Chaos is at tag teensy-chaos-final). The
// names here (RST, CLK, ASGN, MOD; DEPTH, CHAR, RATE, CHAOS) are the wiring's, from the
// Chaos panel. Since 2026-12-10 (David) the pots read TUNE, CHAOS, CHAR, TAME from the
// top, the Alchemy Lab's order, and the jacks read CHAOS, TAME, V/OCT, GATE from the top:
// the Alchemy Lab's four inputs. V/OCT, GATE and CHAOS CV are where they always were; the
// second jack down, once a second pitch input, is TAME CV. Bottom to top:
//
//   jack   job          pot     job
//   RST    GATE         DEPTH   TAME, none (0) to full (1)
//   CLK    V/OCT        CHAR    the secondary parameter
//   ASGN   TAME CV      RATE    CHAOS, the bifurcation parameter
//   MOD    CHAOS CV     CHAOS   TUNE, a fine tune: two semitones either side of C3 at
//                               its centre, unquantised (chaos_core/TuneKnob.h). V/OCT
//                               sets the note and the octave.
//
//   BTN    One button, three lengths of press, each acting when it is let go; from half a
//          second the screen says what letting go will do. A timer reads it every
//          millisecond (teensy_chaos/button.h), so loop() cannot miss a press.
//          Tap: the next of the twelve models in the list that is playing.
//          Hold (half a second): the other list, at the model it was left on. The lists
//          are the Alchemy Lab's two buttons (chaos_core's kPanel), in its order:
//            PITCHED  Rossler, Van der Pol, Sprott K, Ueda, Duffing, Coupled Rossler,
//                     Pendulum, Aizawa, Moore-Spiegel, Brusselator, Colpitts, Thomas
//            WILD     Genesio-Tesi, Sprott P, Lorenz, Chua, Sprott G, Shimizu-Morioka,
//                     Rikitake, Lorenz-Lu-Chen, Arneodo, Dadras, Sprott H, Hindmarsh-Rose
//          A press while the screen is dark only wakes the screen.
//          Longer hold (a second and a half): the envelope page. There a tap switches
//          between Drone and Gated (the page's top line says so), CHAR sets attack +
//          decay and DEPTH sustain + release, and a hold of either length goes back to
//          the play screen. TUNE and CHAOS are themselves on both pages, and the sound
//          carries on. After a page change CHAR and DEPTH wait to be turned past their
//          value (pickup); until then an arrow by the value shows which way to turn.
//   X, Y   the attractor's raw state, as CV; audio L and R carry X and Y.
//   Audio in is not used yet.
//
// In Gated mode a rising edge on GATE re-seeds the attractor, but only from silence, and
// each channel's attack waits for its next zero crossing (Voice does both). Drone ignores
// GATE. The screen goes off after 20 s with nothing touched.

#include <Arduino.h>
#include <Audio.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "chaos_core/Registry.h"   // ChaosBase, the models, algos[] / N_ALGOS, kPanel
#include "chaos_core/TuneKnob.h"   // TUNE: a fine tune, a whole tone either way
#include "chaos_core/Voice.h"      // platform-free voice: pitch, TAME, envelope, output
#include "teensy_chaos/pins.h"
#include "teensy_chaos/button.h"   // the button, sampled from a timer

using namespace chaos_core;
using namespace teensy_chaos;

// ─── ADS1115 (Wire1, 0x48) ────────────────────────────────────────────────────
#define ADS_ADDR     0x48
#define ADS_REG_CONV 0x00
#define ADS_REG_CFG  0x01

static bool adsWriteCfg(uint8_t mux) {
    // OS=1 start, MUX=mux, PGA=001 (±4.096V), MODE=1 single-shot,
    // DR=111 (860 SPS), COMP_QUE=11 disable comparator
    uint16_t cfg = 0x8000 | (uint16_t(mux & 0x7) << 12) | 0x0200 | 0x0100 | 0x00E0 | 0x0003;
    Wire1.beginTransmission(ADS_ADDR);
    Wire1.write(ADS_REG_CFG);
    Wire1.write((uint8_t)(cfg >> 8));
    Wire1.write((uint8_t)(cfg & 0xFF));
    return Wire1.endTransmission() == 0;
}

static bool adsReadConv(int16_t& out) {
    Wire1.beginTransmission(ADS_ADDR);
    Wire1.write(ADS_REG_CONV);
    if (Wire1.endTransmission(false) != 0)      return false;
    if (Wire1.requestFrom((int)ADS_ADDR, 2) != 2) return false;
    uint8_t msb = Wire1.read();
    uint8_t lsb = Wire1.read();
    out = (int16_t)((uint16_t(msb) << 8) | lsb);
    return true;
}

// Wait for the conversion to land, by polling the config register's OS bit
// rather than trusting a fixed delay. 860 SPS is nominally 1.163 ms, but that
// rate comes from the ADS1115's own oscillator and carries a tolerance, so a
// blind 1200 us wait sat only ~3% clear of it — and a conversion that ran even
// slightly long returned the *previous* channel's result instead. That reads as
// one CV input briefly taking another's value: MOD jumping because RST moved.
// Sleep most of the interval, then poll, so the common case costs no more than
// the old delay did.
static bool adsWaitReady(uint32_t timeoutUs) {
    delayMicroseconds(1000);
    uint32_t t0 = micros();
    while ((micros() - t0) < timeoutUs) {
        Wire1.beginTransmission(ADS_ADDR);
        Wire1.write(ADS_REG_CFG);
        if (Wire1.endTransmission(false) != 0)        return false;
        if (Wire1.requestFrom((int)ADS_ADDR, 2) != 2) return false;
        uint8_t msb = Wire1.read(); (void)Wire1.read();
        if (msb & 0x80) return true;   // OS = 1 → conversion complete
    }
    return false;
}

// Transfers the converter did not answer, since power-on. Each one costs up to 50 ms
// (the Wire library's timeout), which is loop() stopped: the screen shows the count once
// there is one, and the serial port reports it.
static uint32_t adsFails = 0;

static void adsReadAll(int16_t out[4]) {
    // Hold the last good sample per channel. A dropped I2C read used to surface
    // as 0xFFFF → −1, and −1 reads as roughly +5.5 V on every input: CHAOS slams
    // to its limit, V/OCT jumps five octaves, and GATE crosses its threshold — a
    // spurious note from one bus hiccup. Seeded with the measured 0 V codes so a
    // failure before the first successful read is quiet rather than garbage.
    static int16_t last[4] = { 13236, 13240, 13241, 13241 };
    // One failure ends the pass: the other channels would most likely wait out the same
    // timeout, and four of those is a fifth of a second with nothing else running. The
    // next pass starts where this one stopped, so no channel is starved by a bad one.
    static uint8_t first = 0;
    for (int i = 0; i < 4; i++) {
        const int ch = (first + i) & 3;
        int16_t v;
        if (!adsWriteCfg(0b100 + ch) || !adsWaitReady(2000) || !adsReadConv(v)) {
            adsFails++;
            first = (ch + 1) & 3;
            break;
        }
        last[ch] = v;
    }
    for (int ch = 0; ch < 4; ch++) out[ch] = last[ch];
}

// ─── What the control loop asks the voice to play ─────────────────────────────
struct Params {
    uint8_t model   = 0;
    float   chaos   = 0.0f, charV = 0.0f, hz = 110.0f, tame = 0.0f;
    float   atkMs   = 10.0f, decMs = 200.0f, sustain = 0.5f, relMs = 200.0f;
    bool    gated   = false;   // envelope: Drone (false) or Gated by GATE
    bool    gate    = false;   // the GATE jack, after hysteresis
};

// ─── AudioSecret ──────────────────────────────────────────────────────────────
// An AudioStream around chaos_core::Voice, played as Secret plays it on the Alchemy
// Lab: the control loop posts a whole Params set, and each audio block applies it
// before rendering. A set applied part-way — a new CHAOS against an old CHAR —
// can put a model somewhere neither setting was, and a block is thousands of RK4
// steps, plenty for a runaway nobody asked for.
class AudioSecret : public AudioStream {
public:
    AudioSecret() : AudioStream(0, nullptr) {
        voice_.setSampleRate(AUDIO_SAMPLE_RATE_EXACT);
        voice_.setReseedOnGate(true);   // Gated: a gate re-seeds, from silence only
    }

    Voice&       voice()       { return voice_; }
    const Voice& voice() const { return voice_; }

    // From loop(). Interrupts off for the copy, a few dozen bytes: the audio update
    // runs in an interrupt and must never see a half-written set.
    void post(const Params& p) {
        __disable_irq();
        params_ = p;
        __enable_irq();
    }

    void update() override {
        const uint32_t tStart = ARM_DWT_CYCCNT;
        const Params p = params_;   // loop() cannot run while this does
        voice_.setAlgo(algos[p.model < N_ALGOS ? p.model : 0]);   // no-op unless it changed
        voice_.setEnvEnabled(p.gated);
        voice_.setEnvGate(p.gate);
        voice_.setEnvADSR(p.atkMs, p.decMs, p.sustain, p.relMs);
        voice_.setPitch(p.chaos, p.charV, p.hz, p.tame);

        audio_block_t* bL = allocate();
        if (!bL) return;
        audio_block_t* bR = allocate();
        if (!bR) { release(bL); return; }

        // Static rather than automatic: two float blocks is 1 kB, and this runs
        // in the audio interrupt, which does not preempt itself.
        static float l[AUDIO_BLOCK_SAMPLES], r[AUDIO_BLOCK_SAMPLES];
        voice_.render(l, r, AUDIO_BLOCK_SAMPLES);
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            bL->data[i] = (int16_t)(l[i] * 32000.0f);
            bR->data[i] = (int16_t)(r[i] * 32000.0f);
        }
        transmit(bL, 0); transmit(bR, 1);
        release(bL); release(bR);
        governLoad(ARM_DWT_CYCCNT - tStart);
    }

private:
    // Load governor. A step cap set too close, or the callback's own work on top,
    // can let a block run past its slice, and that failure latches: update() runs
    // in an interrupt that preempts loop(), so once a block takes longer than a
    // block period the control loop is starved — dead panel, stuck CV — and can
    // never turn the pitch back down. So measure each block here and run fewer
    // steps if it runs long. The pitch goes flat at the extreme instead; '!' by
    // the CPU figure says so. Secret's governor is the same, and for the same reason.
    // It throttles above 92% of a block and gives the steps back only under 70%, which
    // at a cap means once the pitch has come down: letting go sooner would catch again
    // at once, and the pitch would wobble.
    inline void governLoad(uint32_t cycles) {
        const uint32_t budget = AUDIO_BLOCK_SAMPLES * (F_CPU_ACTUAL / 44100u);
        // Read back from the voice, not mirrored: setAlgo() resets it to 1 because
        // a throttle describes the cost of the model that earned it.
        float sc = voice_.loadScale();
        if ((float)cycles > 0.92f * (float)budget) {           // over 92% of the block
            sc *= 0.85f;                                       // ~4 blocks (12 ms) to halve
            if (sc < 0.02f) sc = 0.02f;
        } else if ((float)cycles < 0.70f * (float)budget && sc < 1.0f) {   // under 70%: creep back
            sc += 0.02f;
            if (sc > 1.0f) sc = 1.0f;
        }
        voice_.setLoadScale(sc);
    }

    Voice  voice_;
    Params params_;
};

// ─── Audio graph ──────────────────────────────────────────────────────────────
AudioSecret          engine;
AudioOutputI2S       audioOut;
AudioControlSGTL5000 codec;
AudioConnection      patchL(engine, 0, audioOut, 0);
AudioConnection      patchR(engine, 1, audioOut, 1);

// ─── OLED ─────────────────────────────────────────────────────────────────────
Adafruit_SSD1306 display(128, 64, &SPI, OLED_DC, OLED_RST, OLED_CS);

// ─── MCP4822 DAC ──────────────────────────────────────────────────────────────
// Calibrated: Vout = code * 0.002431 − 4.972 (both channels, ±10mV)
// 0V at code ~2044, range −4.97V (code 0) to +4.98V (code 4095)
#define DAC_SCALE  0.002431f
#define DAC_OFFSET 4.972f

void dacWrite(uint8_t ch, uint16_t val) {
    uint16_t frame = (ch ? 0x8000 : 0) | 0x1000 | (val & 0x0FFF);
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWriteFast(PIN_CS_DAC, LOW);
    SPI.transfer16(frame);
    digitalWriteFast(PIN_CS_DAC, HIGH);
    SPI.endTransaction();
}

void dacWriteVolts(uint8_t ch, float volts) {
    if (!isfinite(volts)) volts = 0.0f;   // a NaN would pass the clamp and cast badly
    int code = (int)((volts + DAC_OFFSET) / DAC_SCALE);
    dacWrite(ch, (uint16_t)constrain(code, 0, 4095));
}

// ─── Output level ─────────────────────────────────────────────────────────────
// SGTL5000 CHIP_LINE_OUT_VOL, via codec.lineOutLevel(). The field runs 13..31 and
// is an ATTENUATION, so lower is LOUDER: 13 ≈ 3.16 V p-p, 31 ≈ 1.16 V p-p, in
// 0.5 dB steps. Measured under Chaos on a Tiliqua vectorscope (XY, audio L/R
// patched to it): 13 puts the module at the eurorack ±5 V standard, about 64% of
// Tiliqua's ±8.192 V, which carries more headroom than eurorack uses. Don't
// calibrate this to "fills the scope": that would be ±8 V and clip what it feeds.
static constexpr uint8_t LINE_OUT_LEVEL = 13;

// ─── Control tunables ─────────────────────────────────────────────────────────
// Envelope macros, as Secret: AD spans attack + decay, SR sustain level + release.
static constexpr float    ENV_ATK_MIN_MS = 0.5f,  ENV_ATK_MAX_MS = 1000.0f;
static constexpr float    ENV_DEC_MIN_MS = 2.0f,  ENV_DEC_MAX_MS = 2000.0f;
static constexpr float    ENV_REL_MIN_MS = 2.0f,  ENV_REL_MAX_MS = 4000.0f;
// CHAOS CV: ±5 V sweeps the knob from its centre to either end, as Secret's J5.
static constexpr float    CHAOS_CV_PER_V = 0.1f;
static constexpr float    TAME_CV_PER_V  = 0.1f;    // as the Alchemy Lab: +-5 V sweeps the knob from its centre to either end
static constexpr uint16_t BTN_HOLD_MS    = 500;    // held this long: the other list, or back from the envelope
static constexpr uint16_t BTN_LONG_MS    = 1500;   // held this long: the envelope page
// How much of an audio block to spend at a model's step cap. chaos_core's caps put the
// worst block at about 65% of the Alchemy Lab's; the same caps took at most 51% here
// (bench, 2026-11-11). Scaled so this chip spends about 80%: every model's top note is
// about seven semitones above what the shared caps gave, and three or four above the
// Alchemy Lab's at its own 80%. Check with `pio run -e teensy_chaos_bench`.
static constexpr float    BLOCK_SHARE    = 0.80f;
static constexpr float    CAP_SCALE      = BLOCK_SHARE / 0.51f;
// GATE (the RST jack): lower ADS code = higher eurorack voltage (inverting front end).
static constexpr int16_t  GATE_ON  = 10820;  // ~+1.0 V: gate goes high
static constexpr int16_t  GATE_OFF = 11600;  // ~+0.7 V: gate goes low (hysteresis)

// CV input calibration (measured 2026-04-07; inverting front end: higher V → lower code)
static constexpr float CV_MOD_ZERO  = 13236.0f, CV_MOD_CPV  = 2414.0f;
static constexpr float CV_ASGN_ZERO = 13240.0f, CV_ASGN_CPV = 2424.0f;
static constexpr float CV_CLK_ZERO  = 13241.0f, CV_CLK_CPV  = 2421.0f;

// Exponential pot map: norm 0..1 → [lo, hi] geometrically (musical for times and pitch).
static inline float expoMap(float norm, float lo, float hi) {
    if (norm < 0.0f) norm = 0.0f; else if (norm > 1.0f) norm = 1.0f;
    return lo * powf(hi / lo, norm);
}
static inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// Soft takeover for the envelope page. There CHAR and DEPTH change meaning (AD and
// SR), so on a page switch their pots stay inactive until each crosses (or matches)
// the stored value of what it now sets. (Slot 0 was CHAOS, which no longer changes.)
struct Pickup3 { bool caught[3] = {true, true, true}; float ref[3] = {0, 0, 0}; };
static void pickup3_arm(Pickup3& pk, float a, float b, float c) {
    pk.ref[0] = a; pk.ref[1] = b; pk.ref[2] = c;
    pk.caught[0] = pk.caught[1] = pk.caught[2] = false;
}
static bool pickup3_update(Pickup3& pk, int i, float pot, float target) {
    if (pk.caught[i]) return true;
    if (fabsf(pot - target) <= 0.02f) { pk.caught[i] = true; return true; }
    if ((pk.ref[i] - target) * (pot - target) < 0.0f) { pk.caught[i] = true; return true; }
    return false;
}

// While a pot is waiting, the way to turn it to reach its value: '>' clockwise, '<' back.
static char pickup3_arrow(const Pickup3& pk, int i, float pot, float target) {
    if (pk.caught[i]) return 0;
    return pot < target ? '>' : '<';
}

// ─── Step-cap bench (pio run -e teensy_chaos_bench) ───────────────────────────
// The step caps in chaos_core were measured on the Alchemy Lab at 480 MHz, and a cap is
// per chip: setup() scales them by CAP_SCALE for this one. This runs each model flat out
// at its scaled cap before audio starts, as Secret's `make BENCH=1` does, and prints the
// load over USB serial every few seconds after; the module then plays as normal. The pitch asked for is far above anything playable, so the schedule
// clamps at the cap: the worst block the model can produce. TAME 1 is the worst case per
// step (the feedback's history and three reads run every step).
#ifdef SECRET_BENCH
struct BenchRow { float steps, cycPerStep, avg[2], worst[2]; };
static BenchRow benchRows[N_ALGOS];
static float    benchBudget = 0.0f;

static void bench() {
    static Voice v;
    static float l[AUDIO_BLOCK_SAMPLES], r[AUDIO_BLOCK_SAMPLES];
    constexpr int kBlocks = 200;   // 0.6 s of audio per measurement
    benchBudget = AUDIO_BLOCK_SAMPLES * (float)F_CPU_ACTUAL / AUDIO_SAMPLE_RATE_EXACT;
    v.setSampleRate(AUDIO_SAMPLE_RATE_EXACT);
    AudioNoInterrupts();   // no audio updates in the measurement
    for (int m = 0; m < N_ALGOS; m++) {
        display.clearDisplay();
        display.setCursor(0, 0);
        display.print("BENCH "); display.print(m + 1); display.print('/'); display.print(N_ALGOS);
        display.setCursor(0, 12);
        display.print(algos[m]->name);
        display.display();
        ChaosBase* a = algos[m];
        const float chaos = 0.5f * (a->chaosMin + a->chaosMax);
        const float charV = 0.5f * (a->charMin + a->charMax);
        v.setAlgo(a);
        BenchRow& row = benchRows[m];
        for (int t = 0; t < 2; t++) {
            v.setLoadScale(1.0f);
            uint32_t sum = 0, most = 0;
            for (int b = 0; b < kBlocks; b++) {
                v.setPitch(chaos, charV, 1.0e6f, t ? 1.0f : 0.0f);   // far past any cap
                const uint32_t t0 = ARM_DWT_CYCCNT;
                v.render(l, r, AUDIO_BLOCK_SAMPLES);
                const uint32_t dt = ARM_DWT_CYCCNT - t0;
                sum += dt;
                if (dt > most) most = dt;
            }
            row.avg[t]   = (float)sum / kBlocks / benchBudget;
            row.worst[t] = (float)most / benchBudget;
            row.steps    = v.stepsPerSample();
        }
        row.cycPerStep = row.avg[0] * benchBudget / (row.steps * AUDIO_BLOCK_SAMPLES);
    }
    v.setAlgo(nullptr);
    AudioInterrupts();
}

static void benchPrint() {
    Serial.printf("bench: %lu MHz, %.0f cycles per %d-sample block at %.1f Hz, caps x%.2f for %.0f%% of a block\n",
                  (unsigned long)(F_CPU_ACTUAL / 1000000u), benchBudget,
                  AUDIO_BLOCK_SAMPLES, AUDIO_SAMPLE_RATE_EXACT, CAP_SCALE, BLOCK_SHARE * 100.0f);
    for (int m = 0; m < N_ALGOS; m++) {
        const BenchRow& r = benchRows[m];
        // The cap that would put this model's worse average exactly at BLOCK_SHARE.
        const float worse = r.avg[1] > r.avg[0] ? r.avg[1] : r.avg[0];
        const float cap65 = algos[m]->maxStepsPerSecond * BLOCK_SHARE / worse;
        Serial.printf("bench %2d %-15s cap %7.0f st/s = %5.1f st/smp, %4.0f cyc/st | "
                      "TAME0 %3.0f%% (worst %3.0f%%), TAME1 %3.0f%% (%3.0f%%) | cap for the share %7.0f\n", m,
                      algos[m]->name, algos[m]->maxStepsPerSecond, r.steps, r.cycPerStep,
                      r.avg[0] * 100.0f, r.worst[0] * 100.0f,
                      r.avg[1] * 100.0f, r.worst[1] * 100.0f, cap65);
    }
}
#endif

// ─── The button ───────────────────────────────────────────────────────────────
// Sampled every millisecond by a timer, above the audio update's priority, so neither a
// slow pass of loop() nor a heavy audio block can lose a press.
static ButtonSampler button;
static IntervalTimer buttonTimer;
static void buttonTick() { button.tick(!digitalReadFast(PIN_BTN), millis()); }

// ─── setup ────────────────────────────────────────────────────────────────────
void setup() {
    pinMode(10, OUTPUT);
    digitalWriteFast(10, HIGH);   // disable Audio Shield SD card CS (shared pin)

    Wire.setSDA(18); Wire.setSCL(19);
    Wire.begin(); Wire.setClock(400000);

    Wire1.setSDA(17); Wire1.setSCL(16);
    Wire1.begin(); Wire1.setClock(400000);

    pinMode(PIN_BTN, INPUT_PULLUP);
    pinMode(PIN_CS_DAC, OUTPUT);
    digitalWriteFast(PIN_CS_DAC, HIGH);

    display.begin(SSD1306_SWITCHCAPVCC);
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);   // a long row runs off the edge, not onto the next one
    display.setTextSize(2);
    display.setCursor(28, 24);
    display.print("SECRET");
    display.display();
    display.setTextSize(1);

    scaleStepCaps(CAP_SCALE);   // before the bench and before any audio
#ifdef SECRET_BENCH
    bench();
#else
    delay(800);   // long enough to read the name
#endif

    AudioMemory(12);   // one stereo voice: 12 blocks is comfortable
    codec.enable();
    codec.inputSelect(AUDIO_INPUT_LINEIN);
    codec.lineInLevel(5);
    codec.volume(0.7);
    codec.lineOutLevel(LINE_OUT_LEVEL);

    buttonTimer.begin(buttonTick, 1000);
}

// ─── loop ─────────────────────────────────────────────────────────────────────
void loop() {
    // How long the slowest pass took, for the serial report at the foot of loop().
    static uint32_t passStartUs = micros(), passMaxUs = 0;
    {
        const uint32_t t = micros();
        if (t - passStartUs > passMaxUs) passMaxUs = t - passStartUs;
        passStartUs = t;
    }

    // Pots — light EMA smoothing to steady params and the pickup comparison.
    static float ps[4]; static bool psInit = false;
    int praw[4] = { readPot(PIN_CHAOS), readPot(PIN_RATE), readPot(PIN_CHAR), readPot(PIN_DEPTH) };
    if (!psInit) { for (int i = 0; i < 4; i++) ps[i] = praw[i]; psInit = true; }
    for (int i = 0; i < 4; i++) ps[i] += (praw[i] - ps[i]) * 0.2f;
    // The top pot (wired as CHAOS) is TUNE and the second (wired as RATE) is CHAOS.
    const float tuneN = ps[0] / 1023.0f, chaosN = ps[1] / 1023.0f;
    const float charN  = ps[2] / 1023.0f, depthN = ps[3] / 1023.0f;

    // CV inputs (ADS1115 AIN0-3: MOD, ASGN, CLK, RST)
    int16_t cv[4];
    adsReadAll(cv);
    const float chaosCvV = (CV_MOD_ZERO  - cv[0]) / CV_MOD_CPV;    // MOD  → CHAOS CV
    const float tameCvV  = (CV_ASGN_ZERO - cv[1]) / CV_ASGN_CPV;   // ASGN → TAME CV
    const float voctV    = (CV_CLK_ZERO  - cv[2]) / CV_CLK_CPV;    // CLK  → V/OCT

    // ── Button and pages ──
    // Three lengths of press, each acting on release, so a longer hold never does the
    // shorter one's job on the way. PLAY: tap = the next model, hold = the other list,
    // longer hold = the envelope page. ENVELOPE: tap = Drone or Gated, any hold = back.
    enum Page : uint8_t { PAGE_PLAY, PAGE_ENV };
    static Page     page      = PAGE_PLAY;
    static uint8_t  list      = LIST_PITCHED;              // PITCHED or WILD
    static uint8_t  slot[kLists] = {0, 0};                 // each list keeps its place
    static bool     gated     = false;   // Drone by default: it sounds with nothing patched
    static uint8_t  holdStage = 0;       // while held: 0 a tap so far, 1 a hold, 2 a longer hold
    static Pickup3  pagePickup;
    static uint32_t lastDisp  = 0;       // here so a change of holdStage can redraw at once
    // A press that finds the screen dark only wakes it, however long it is held: the
    // next model is not something to step to without seeing where you are (David,
    // 2026-12-13).
    static bool          screenOn = true;
    static DarkPressRule darkRule;

    ButtonSampler::Snapshot bs;
    noInterrupts(); button.take(bs); interrupts();
    darkRule.seen(bs.presses, screenOn);
    const bool btn = bs.down;
    {
        // What letting go now would do, for the prompt.
        uint8_t st = 0;
        if (btn && !darkRule.wakeOnly(bs.presses))
            st = (uint8_t)gestureFor(millis() - bs.downMs, BTN_HOLD_MS, BTN_LONG_MS);
        if (st != holdStage) { holdStage = st; lastDisp = 0; }   // the prompt, now
    }

    // CHAR and DEPTH change meaning with the page, so on every change they are held
    // until re-caught.
    auto goTo = [&](Page next) {
        page = next;
        pickup3_arm(pagePickup, 0.0f, charN, depthN);
    };

    // Every press let go since the last pass, oldest first. Usually none or one.
    for (uint8_t i = 0; i < bs.released; i++) {
        if (darkRule.wakeOnly(bs.rel[i].pressNo)) continue;   // it woke the screen, below
        const Gesture g = gestureFor(bs.rel[i].heldMs, BTN_HOLD_MS, BTN_LONG_MS);
        if (page == PAGE_PLAY) {
            if (g == GESTURE_TAP)       { slot[list] = (slot[list] + 1) % kListSize; AudioProcessorUsageMaxReset(); }   // peak CPU is per model
            else if (g == GESTURE_HOLD) { list ^= 1;                                 AudioProcessorUsageMaxReset(); }
            else                        goTo(PAGE_ENV);
        } else {
            if (g == GESTURE_TAP) gated = !gated;
            else                  goTo(PAGE_PLAY);
        }
        lastDisp = 0;   // show it at once
    }
    const uint8_t model   = kPanel[list][slot[list]];
    const bool    envPage = (page == PAGE_ENV);

    // ── Screen auto-off ──
    // The noise test (eurorack_electronics/docs/noise_test.md) measured the panel, when powered,
    // at about +11 dB on the output, a 5.7 kHz line at -76 dB. So after 20 s with no knob or
    // button moved, it goes fully off, display and charge pump, and the first touch wakes it.
    static constexpr uint32_t SCREEN_IDLE_MS = 20000;
    static uint32_t lastActive = millis();
    static float    actRef[4]  = {ps[0], ps[1], ps[2], ps[3]};
    bool active = btn || bs.released > 0;
    for (int i = 0; i < 4; i++)
        if (fabsf(ps[i] - actRef[i]) > 15.0f) { active = true; actRef[i] = ps[i]; }
    if (active) {
        lastActive = millis();
        if (!screenOn) {
            display.ssd1306_command(SSD1306_CHARGEPUMP);
            display.ssd1306_command(0x14);
            display.ssd1306_command(SSD1306_DISPLAYON);
            screenOn = true;
        }
    } else if (screenOn && millis() - lastActive > SCREEN_IDLE_MS) {
        display.ssd1306_command(SSD1306_DISPLAYOFF);
        display.ssd1306_command(SSD1306_CHARGEPUMP);
        display.ssd1306_command(0x10);
        screenOn = false;
    }

    // ── Control state, as 0..1 norms so it survives model and page switches ──
    static float ctlChaos = 0.5f, ctlChar = 0.3f, ctlTame = 0.0f;
    static float ctlAd    = 0.3f, ctlSr   = 0.4f;
    ctlChaos = chaosN;                   // CHAOS is CHAOS on both pages
    if (page == PAGE_PLAY) {
        if (pickup3_update(pagePickup, 1, charN,  ctlChar))  ctlChar  = charN;
        if (pickup3_update(pagePickup, 2, depthN, ctlTame))  ctlTame  = depthN;
    } else {
        if (pickup3_update(pagePickup, 1, charN,  ctlAd)) ctlAd = charN;
        if (pickup3_update(pagePickup, 2, depthN, ctlSr)) ctlSr = depthN;
    }

    // GATE with hysteresis. The voice does the rest: the attack waits for a zero
    // crossing, and a gate re-seeds the attractor only from silence.
    static bool gateHigh = false;
    if (!gateHigh && cv[3] < GATE_ON)       gateHigh = true;
    else if (gateHigh && cv[3] > GATE_OFF)  gateHigh = false;

    // ── What to play, as Secret maps its panel ──
    const ChaosBase* algo = algos[model];
    Params p;
    p.model   = model;
    p.chaos   = algo->chaosMin + clamp01(ctlChaos + chaosCvV * CHAOS_CV_PER_V) * (algo->chaosMax - algo->chaosMin);
    p.charV   = algo->charMin  + ctlChar * (algo->charMax - algo->charMin);
    // TUNE trims the pitch, two semitones either side of C3; V/OCT adds the note and
    // the octave. While the pot is being turned the screen shows the trim in cents.
    static TuneKnob tuneKnob;
    static uint32_t tuneUs = micros();
    const uint32_t  nowUs  = micros();
    p.hz      = tuneKnob.update(tuneN, (nowUs - tuneUs) * 0.001f) * exp2f(voctV);
    tuneUs    = nowUs;
    static float    tuneShownAt = ps[0];
    static uint32_t tuneMovedMs = 0;
    static bool     tuneMoved   = false;
    if (fabsf(ps[0] - tuneShownAt) > 4.0f) { tuneShownAt = ps[0]; tuneMovedMs = millis(); tuneMoved = true; }
    const bool showTrim = tuneMoved && millis() - tuneMovedMs < 1500;
    p.tame    = clamp01(ctlTame + tameCvV * TAME_CV_PER_V);
    p.atkMs   = expoMap(ctlAd, ENV_ATK_MIN_MS, ENV_ATK_MAX_MS);
    p.decMs   = expoMap(ctlAd, ENV_DEC_MIN_MS, ENV_DEC_MAX_MS);
    p.sustain = ctlSr;
    p.relMs   = expoMap(ctlSr, ENV_REL_MIN_MS, ENV_REL_MAX_MS);
    p.gated   = gated;
    p.gate    = gateHigh;
    engine.post(p);
    // A pot still waiting after a page change, and which way to turn it.
    const char charArrow  = pickup3_arrow(pagePickup, 1, charN,  envPage ? ctlAd : ctlChar);
    const char depthArrow = pickup3_arrow(pagePickup, 2, depthN, envPage ? ctlSr : ctlTame);

    // The pitch actually playing: the note asked for, unless the model's step cap or
    // the governor holds it below.
    const Voice& voice = engine.voice();
    const float playedHz = voice.effectiveDt() * AUDIO_SAMPLE_RATE_EXACT
                         * algo->naturalFreq(p.chaos, p.charV) * voice.loadScale();

    // Phase plot ring buffer — sampled every loop iteration
    #define PLOT_W  128
    #define PLOT_H   32
    #define TRAIL    96
    static uint8_t trailX[TRAIL], trailY[TRAIL];
    static uint8_t trailHead = 0;
    {
        float px = (voice.getX() - algo->xMin) * (PLOT_W - 1) / algo->xRange;
        float py = (voice.getY() - algo->yMin) * (PLOT_H - 1) / algo->yRange;
        // constrain() compares, and every comparison against NaN is false, so a
        // NaN would pass straight through to the cast. Plot it as 0.
        if (!isfinite(px)) px = 0.0f;
        if (!isfinite(py)) py = 0.0f;
        trailX[trailHead] = (uint8_t)constrain(px, 0, PLOT_W - 1);
        trailY[trailHead] = (uint8_t)constrain(PLOT_H - 1 - py, 0, PLOT_H - 1);
        trailHead = (trailHead + 1) % TRAIL;
    }

    // Display update (~10 fps)
    if (screenOn && millis() - lastDisp > 100) {  // nothing to draw while it sleeps
        lastDisp = millis();
        display.clearDisplay();

      {
        // Phase space plot (top 32 rows)
        for (uint8_t i = 0; i < TRAIL; i++) display.drawPixel(trailX[i], trailY[i], SSD1306_WHITE);

        // List and place in it, top-left over the plot: "P3" is PITCHED's third, "W12"
        // WILD's last.
        display.fillRect(0, 0, slot[list] >= 9 ? 20 : 14, 8, SSD1306_BLACK);
        display.setCursor(0, 0);
        display.print(list == LIST_PITCHED ? 'P' : 'W'); display.print(slot[list] + 1);

        // Peak audio-update load since the last model change, top-right over the
        // plot: the number that says how close a patch is to the audio budget.
        // '!' if the governor is holding the step count down (the pitch runs flat).
        {
            int cpu = (int)(AudioProcessorUsageMax() + 0.5f);
            if (cpu > 999) cpu = 999;
            const bool governed = voice.loadScale() < 0.999f;
            const int digits = (cpu >= 100) ? 3 : (cpu >= 10 ? 2 : 1);
            const int w = (digits + 1 + (governed ? 1 : 0)) * 6;   // digits + '%' (+ '!'), 6 px/char
            display.fillRect(127 - w, 0, w + 1, 8, SSD1306_BLACK);
            display.setCursor(128 - w, 0);
            if (governed) display.print('!');
            display.print(cpu); display.print('%');
        }

        // The CV converter's failed transfers, top centre, once there has been one: each
        // is loop() stopped for up to 50 ms, and CV and GATE held at their last values.
        if (adsFails) {
            display.fillRect(46, 0, 42, 8, SSD1306_BLACK);
            display.setCursor(46, 0);
            display.print("I2C"); display.print(adsFails > 9999 ? 9999 : adsFails);
        }

      if (holdStage > 0) {
        // The button is held: what letting go will do, large, under the plot.
        display.setCursor(0, 34);
        display.print("LET GO FOR");
        display.setTextSize(2);
        display.setCursor(0, 46);
        if (envPage)             display.print("PLAY");
        else if (holdStage == 2) display.print("ENVELOPE");
        else                     display.print(list == LIST_PITCHED ? "WILD" : "PITCHED");
        display.setTextSize(1);
      } else {
        // Row 1: the model, and GATE when the envelope is Gated
        display.setCursor(0, 34);
        if (envPage) {
            // What it is now, and what a tap will make it: 20 of the row's 21 characters.
            display.print(gated ? "GATED  TAP FOR DRONE" : "DRONE  TAP FOR GATED");
        } else {
            display.print(algo->name);
            if (gated) { display.setCursor(104, 34); display.print("GATE"); }
        }

        if (!envPage) {
            // Row 2: CHAOS and CHAR, in the model's own units
            display.setCursor(0, 44);
            display.print(algo->chaosLabel); display.print(':'); display.print(p.chaos, 2);
            display.setCursor(64, 44);
            display.print(algo->charLabel); display.print(':'); display.print(p.charV, 2);
            if (charArrow) display.print(charArrow);
            // Row 3: the pitch playing, and TAME
            display.setCursor(0, 54);
            if (playedHz < 1000.0f) display.print(playedHz, 1);
            else                    display.print((int)(playedHz + 0.5f));
            display.print("Hz");
            display.setCursor(64, 54);
            if (showTrim) {
                // TUNE's trim, in cents from the pot's centre, while it is being turned.
                const int c = (int)lroundf(tuneKnob.semitones() * 100.0f);
                display.print("TUNE "); if (c > 0) display.print('+'); display.print(c); display.print('c');
            } else {
                // A model TAME has no hold on shows no number: the knob does nothing.
                display.print("TAME ");
                if (algo->tameGain == 0.0f) display.print("--");
                else {
                    display.print(p.tame, 2);
                    if (depthArrow) display.print(depthArrow);
                }
            }
        } else {
            // ENV page: AD (attack/decay) and SR (sustain level/release)
            display.setCursor(0, 44);
            display.print("A:"); display.print(p.atkMs, 0);
            display.print(" D:"); display.print(p.decMs, 0);
            if (charArrow) { display.print(' '); display.print(charArrow); }
            display.setCursor(0, 54);
            display.print("S:"); display.print((int)(p.sustain * 100)); display.print('%');
            display.print(" R:");
            if (p.relMs >= 1000.0f) { display.print(p.relMs / 1000.0f, 1); display.print('s'); }
            else                    { display.print(p.relMs, 0); display.print("ms"); }
            if (depthArrow) { display.print(' '); display.print(depthArrow); }
        }
      }
      }

        display.display();
    }

    // CV outputs: the raw state, not the limited audio — the true attractor for a scope.
    dacWriteVolts(0, constrain(voice.getX() * algo->cvScaleX, -4.9f, 4.9f));
    dacWriteVolts(1, constrain(voice.getY() * algo->cvScaleY, -4.9f, 4.9f));

    // Once a second, to a serial monitor if one is open: the slowest pass of loop() in that
    // second, the converter's failed transfers and the presses seen, all since power-on
    // but the first. This is how to tell a held-up loop from a missed press.
    static uint32_t lastReport = 0;
    if (millis() - lastReport >= 1000) {
        lastReport = millis();
        if (Serial.dtr())
            Serial.printf("secret: slowest pass %lu us, i2c fails %lu, presses %lu, page %s, %s %d, %s, screen %s\n",
                          (unsigned long)passMaxUs, (unsigned long)adsFails, (unsigned long)bs.presses,
                          envPage ? "ENV" : "PLAY", list == LIST_PITCHED ? "P" : "W", slot[list] + 1,
                          gated ? "gated" : "drone", screenOn ? "on" : "off");
        passMaxUs = 0;
    }

#ifdef SECRET_BENCH
    static uint32_t lastPrint = 0;
    if (millis() - lastPrint > 3000) { lastPrint = millis(); benchPrint(); }
#endif
}
