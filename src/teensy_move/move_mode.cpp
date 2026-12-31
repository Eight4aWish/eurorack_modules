// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst
//
// Mode 1, the Move companion. Ported from Move companion (tag teensy-move-old-final):
// - three voices, MIDI ch 1-3: GATE1-3 and PITCH1-3 (Move companion's ch 4 and mod outs have no jacks)
// - the jacks, in David's layout for the face mask (2026-11-21): drums 1-3 down the right where CLK,
//   DRM1 and DRM2 are, drum 4 below them on audio out L, the clock where RST is (where Chordal's is),
//   and reset on audio out R:
//     GATE1 PITCH1 DRM1   (CLK)
//     GATE2 PITCH2 DRM2   (DRM1)
//     GATE3 PITCH3 DRM3   (DRM2)
//     -     CLK    DRM4   (RST, audio out L)
//     -     MIDI   RST    (audio out R)
// - drums on ch 10: notes 36-39 fire drums 1-4, 500 us pulses. The audio outs are DC-coupled, so a
//   +5 V pulse there is a trigger: four drums, as Move companion and Move's kit
// - MIDI clock: a pulse every 16th; Start sends a reset pulse
// - MIDI from USB (the Move), the TRS input and the USB host port (a controller plugged into Boy), merged
// - CC out, mixed and matched with the voices (David, 2026-12-31): each gate/pitch pair is a voice, as
//   by default, or two CC outs, its GATE jack one CC and its PITCH jack another. A pair set to CCs ignores
//   its channel's notes. CCs are per channel by default (David: "if CCs are per channel"): pair n's CCs
//   come on channel n, the channel its voice would play, so a track or a controller on that channel
//   plays the pair either way. CC CHANNEL can take them from any channel, or one, instead. Each CC is
//   0 to +5 V, or -5 to +5 V, with a 10 ms glide between steps unless SMOOTH is off; a CC not yet heard
//   holds 0 V. Kept in this mode's EEPROM page.
// - the bottom row is the settings, one gesture as every page: a turn scrolls (pairs, then each CC pair's
//   two CC numbers, channel, range and smoothing), a press takes the item to edit (row inverted), a turn
//   sets it, a press lets it go and stores it. While a CC number is being edited, the next CC that
//   arrives takes that jack: move a knob to learn it.
// - encoder push: a long press sends a reset pulse; held for 2 s it ends the session and goes back
//   to the mode chooser

#include "move_mode.h"

#include <Audio.h>
#include <MIDI.h>
#include <math.h>

#include "board.h"
#include "usb_host.h"

MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, trsMIDI);

namespace move_mode {

constexpr uint8_t VOICES = 3;
constexpr uint8_t PITCH_CV[VOICES] = {board::PITCH1, board::PITCH2, board::PITCH3};
constexpr uint8_t GATE_CV[VOICES] = {board::GATE1, board::GATE2, board::GATE3};
constexpr float GATE_VOLTS = 5.0f;

constexpr uint8_t DRUMS = 4;
constexpr uint8_t DRUM_NOTE[DRUMS] = {36, 37, 38, 39};
constexpr uint8_t GATE_DRUMS = 3;  // drums 1-3 on the 595's gate outs; drum 4 on audio out L
constexpr uint8_t DRUM_BIT[GATE_DRUMS] = {board::CLK, board::DRUM1, board::DRUM2};
constexpr uint8_t CLOCK_BIT = board::RST;              // the clock on the 595's RST out
constexpr uint8_t DRUM4_OUT = 0, RESET_OUT = 1;        // audio out L, R
constexpr uint32_t DRUM_TRIG_US = 500;  // short, so gate-sensitive hats don't read a trigger as a gate
constexpr uint32_t DRUM_DISP_MS = 300;  // a hit stays on screen this long

constexpr uint32_t CLK_PULSE_MS = 5, RST_PULSE_MS = 8;

struct Voice {
  int8_t note = -1;
  float bend = 0;  // semitones
  float volts = 0;
  bool gate = false;    // wanted
  bool gateOut = false; // on the jack
  bool dirty = true;    // pitch to write
  uint32_t retrigUntilUs = 0;
};
static Voice voice[VOICES];

static bool drumTrig[DRUMS];
static uint32_t drumUntilUs[DRUMS], drumSeenMs[DRUMS];
static bool clk;
static uint32_t clkUntil, lastClockTickMs;
static uint8_t gateWord;

static char midiSrc = 'U';  // which input the handlers are being called from: USB, TRS or the host port
static char lastSrc;
static uint8_t lastCh, lastNote, lastVel;
static bool lastWasCC;
static uint32_t lastMidiMs, lastPaintMs;

// CC out. Pair i is voice i+1 (GATE_CV[i], PITCH_CV[i]) or, with its bit in ccPairs, two CC outs.
constexpr uint8_t MODE = 0;  // this mode's place in main.cpp's MODES: its EEPROM page
constexpr uint8_t SETTINGS_MAGIC = 0xC1;
struct Settings {
  uint8_t magic;
  uint8_t ccPairs;        // bit i: pair i+1 carries two CCs instead of voice i+1
  uint8_t cc[VOICES][2];  // the CC on each pair's GATE jack [0] and PITCH jack [1]
  uint8_t ccCh;           // 0: each pair its own channel (pair n, ch n); 1: any channel; 2-17: ch 1-16
  uint8_t bipolar;        // 0: 0 to +5 V; 1: -5 to +5 V
  uint8_t smooth;         // 1: a 10 ms glide between CC steps
};
// Melodee's knobs on the MPC Sample send 74, 71 and 1 (David, 2026-12-31); its macros are 71-74
static const Settings DEFAULTS = {SETTINGS_MAGIC, 0, {{74, 71}, {1, 7}, {73, 72}}, 0, 0, 1};
constexpr uint8_t CH_OWN = 0, CH_ANY = 1, CH_LAST = 17;
static Settings s;

static uint8_t ccVal[VOICES][2];    // the last value received, 0-127
static bool ccHeard[VOICES][2];     // a value has come since the pair took CCs
static float ccOut[VOICES][2];      // volts on the jack, after the glide
static float ccWritten[VOICES][2];  // last written; NAN forces a write
static uint32_t ccLastUs;
constexpr uint32_t CC_STEP_US = 1000;  // the CC outs move at 1 kHz
constexpr float CC_GLIDE_S = 0.010f;
static const char *const JACK_NAME[2] = {"GATE", "PITCH"};

static bool isCC(uint8_t pair) { return s.ccPairs & (1 << pair); }
static float ccTarget(uint8_t i, uint8_t j) {
  if (!ccHeard[i][j]) return 0;
  uint8_t v = ccVal[i][j];
  return s.bipolar ? v * (10.0f / 127) - 5.0f : v * (5.0f / 127);
}
static void ccClear(uint8_t i) {
  for (uint8_t j = 0; j < 2; j++) ccHeard[i][j] = false, ccOut[i][j] = 0, ccWritten[i][j] = NAN;
}
static bool hears(uint8_t pair, uint8_t ch) {
  if (s.ccCh == CH_OWN) return ch == pair + 1;
  if (s.ccCh == CH_ANY) return true;
  return ch == s.ccCh - 1;
}

// The settings on the bottom row
enum Kind : uint8_t { LABEL, PAIR, CCNUM, CHAN, RANGE, SMOOTH };
struct Item {
  Kind kind;
  uint8_t pair, jack;
};
constexpr uint8_t MAX_ITEMS = 1 + VOICES * 3 + 3;
static uint8_t sel;     // the item on the bottom row
static bool editing, changed;
static uint32_t lastTurnMs;

static AudioOutputI2S *audioOut;

// Drum 4 and reset as +5 V pulses on audio out L and R. A pulse starts with the next audio block and then
// waits out the I2S buffering, so with 96-sample blocks at 96 kHz (1 ms) it lands 1.5-3 ms after a 595
// pulse fired by the same MIDI pass, with up to 1 ms of jitter: no audible flam. Its width is exact, to
// the sample: a drum's 500 us, reset's 8 ms.
class DrumOuts : public AudioStream {
 public:
  DrumOuts() : AudioStream(0, nullptr) {}
  // from loop(); only ever set here, taken in update()
  void fire(uint8_t ch, uint32_t us) { fire_[ch] = (uint32_t)(us * AUDIO_SAMPLE_RATE_EXACT / 1e6f + 0.5f); }
  void update() override {
    for (uint8_t ch = 0; ch < 2; ch++) {
      if (fire_[ch]) left_[ch] = fire_[ch], fire_[ch] = 0;
      audio_block_t *b = allocate();
      if (!b) return;
      for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        b->data[i] = left_[ch] ? LEVEL : 0;
        if (left_[ch]) left_[ch]--;
      }
      transmit(b, ch);
      release(b);
    }
  }

 private:
  // +5 V: a sample of 0.5 measured +4.86 V on both outs in the bring-up
  static constexpr int16_t LEVEL = (int16_t)(32767 * 0.5f * 5.0f / 4.86f);
  volatile uint32_t fire_[2] = {0, 0};  // samples wide, 0 for none
  uint32_t left_[2] = {0, 0};
};
static DrumOuts *drumOuts;

static void updatePitch(Voice &v) {
  v.volts = ((v.note < 0 ? 36 : v.note) - 36) / 12.0f + v.bend / 12.0f;  // note 36 at 0 V, as Move companion
  v.dirty = true;
}

// Gate retrigger, as Move companion: a sequencer's NoteOff and the next NoteOn often land in one drain pass,
// so the gate would never drop. A NoteOn while the gate is up holds it low for RETRIG_US first.
constexpr uint32_t RETRIG_US = 1000;
static void armRetrig(Voice &v) {
  if (v.gateOut) {
    uint32_t t = micros() + RETRIG_US;
    v.retrigUntilUs = t ? t : 1;
  }
}

static bool gateLevel(Voice &v, uint32_t nowUs) {
  if (v.retrigUntilUs) {
    if ((int32_t)(nowUs - v.retrigUntilUs) < 0) return false;
    v.retrigUntilUs = 0;
  }
  return v.gate;
}

static void noteOff(byte ch, byte note, byte) {
  lastSrc = midiSrc, lastCh = ch, lastNote = note, lastVel = 0, lastWasCC = false, lastMidiMs = millis();
  if (ch < 1 || ch > VOICES || isCC(ch - 1)) return;
  Voice &v = voice[ch - 1];
  if (v.note != note) return;
  v.gate = false;
  v.note = -1;
}

static void noteOn(byte ch, byte note, byte vel) {
  if (!vel) return noteOff(ch, note, 0);
  lastSrc = midiSrc, lastCh = ch, lastNote = note, lastVel = vel, lastWasCC = false, lastMidiMs = millis();
  if (ch == 10) {
    for (uint8_t i = 0; i < DRUMS; i++)
      if (note == DRUM_NOTE[i]) {
        if (i < GATE_DRUMS) {
          drumTrig[i] = true;
          drumUntilUs[i] = micros() + DRUM_TRIG_US;
        } else {
          drumOuts->fire(DRUM4_OUT, DRUM_TRIG_US);
        }
        drumSeenMs[i] = millis();
      }
    return;
  }
  if (ch < 1 || ch > VOICES || isCC(ch - 1)) return;
  Voice &v = voice[ch - 1];
  v.note = note;
  updatePitch(v);
  armRetrig(v);
  v.gate = true;
}

// Both Teensy's usbMIDI and the MIDI library pass the bend centred: -8192 to +8191. (Move companion
// subtracted 8192 again, so a centred bend left the voice two semitones flat.)
static void pitchBend(byte ch, int value) {
  if (ch < 1 || ch > VOICES || isCC(ch - 1)) return;
  Voice &v = voice[ch - 1];
  v.bend = 2.0f * value / 8192.0f;  // +-2 semitones
  if (v.note >= 0) updatePitch(v);
}

static uint8_t listItems(Item *out) {
  uint8_t n = 0;
  bool any = false;
  out[n++] = {LABEL, 0, 0};
  for (uint8_t i = 0; i < VOICES; i++) {
    out[n++] = {PAIR, i, 0};
    if (isCC(i)) {
      out[n++] = {CCNUM, i, 0};
      out[n++] = {CCNUM, i, 1};
      any = true;
    }
  }
  if (any) {
    out[n++] = {CHAN, 0, 0};
    out[n++] = {RANGE, 0, 0};
    out[n++] = {SMOOTH, 0, 0};
  }
  return n;
}

static Item current() {
  Item list[MAX_ITEMS];
  uint8_t n = listItems(list);
  if (sel >= n) sel = n - 1;
  return list[sel];
}

// A pair changes job: both jacks start from 0 V, a voice silent until its next note, a CC until it's heard
static void setPair(uint8_t i, bool cc) {
  if (cc == isCC(i)) return;
  s.ccPairs = cc ? s.ccPairs | (1 << i) : s.ccPairs & ~(1 << i);
  Voice &v = voice[i];
  v.note = -1, v.gate = false, v.bend = 0, v.retrigUntilUs = 0;
  if (cc) {
    ccClear(i);
  } else {
    v.gateOut = true;  // so the loop writes the gate's 0 V
    updatePitch(v);
  }
}

// While a CC number is being edited, the next CC that arrives takes that jack
static bool learn(byte number, byte value) {
  if (!editing) return false;
  Item it = current();
  if (it.kind != CCNUM) return false;
  s.cc[it.pair][it.jack] = number;
  ccVal[it.pair][it.jack] = value, ccHeard[it.pair][it.jack] = true;
  changed = true;
  lastPaintMs = 0;
  return true;
}

static void control(byte ch, byte number, byte value) {
  lastSrc = midiSrc, lastCh = ch, lastNote = number, lastVel = value, lastWasCC = true, lastMidiMs = millis();
  if (learn(number, value)) return;
  for (uint8_t i = 0; i < VOICES; i++)
    if (isCC(i) && hears(i, ch))
      for (uint8_t j = 0; j < 2; j++)
        if (s.cc[i][j] == number) ccVal[i][j] = value, ccHeard[i][j] = true;
}

static void loadSettings() {
  bool ok = board::mode_load(MODE, &s, sizeof(s)) && s.magic == SETTINGS_MAGIC && s.ccPairs < (1 << VOICES) &&
            s.ccCh <= CH_LAST && s.bipolar <= 1 && s.smooth <= 1;
  for (uint8_t i = 0; ok && i < VOICES; i++) ok = s.cc[i][0] < 128 && s.cc[i][1] < 128;
  if (!ok) s = DEFAULTS;
  for (uint8_t i = 0; i < VOICES; i++) ccClear(i);
}

// A turn while editing: the item's value moves (a CC number by 4 when turned fast)
static void editBy(int32_t turns, int32_t step) {
  Item it = current();
  switch (it.kind) {
    case PAIR:
      setPair(it.pair, turns > 0);
      break;
    case CCNUM:
      s.cc[it.pair][it.jack] = constrain((int32_t)s.cc[it.pair][it.jack] + turns * step, 0, 127);
      ccHeard[it.pair][it.jack] = false;  // a new CC: 0 V until it's heard
      break;
    case CHAN:
      s.ccCh = constrain((int32_t)s.ccCh + turns, 0, CH_LAST);
      break;
    case RANGE:
      s.bipolar = turns > 0;
      break;
    case SMOOTH:
      s.smooth = turns > 0;
      break;
    default:
      return;
  }
  changed = true;
}

static void settingsRow(char *line, size_t n) {
  Item it = current();
  switch (it.kind) {
    case LABEL:
      snprintf(line, n, "MOVE   hold: menu");
      break;
    case PAIR:
      if (isCC(it.pair))
        snprintf(line, n, "PAIR %u  CC out", it.pair + 1);
      else
        snprintf(line, n, "PAIR %u  voice ch%u", it.pair + 1, it.pair + 1);
      break;
    case CCNUM:
      if (editing)
        snprintf(line, n, "%u %-5s CC%-3u learn", it.pair + 1, JACK_NAME[it.jack], s.cc[it.pair][it.jack]);
      else
        snprintf(line, n, "%u %-5s CC%-3u %+5.2fV", it.pair + 1, JACK_NAME[it.jack], s.cc[it.pair][it.jack],
                 ccOut[it.pair][it.jack]);
      break;
    case CHAN:
      if (s.ccCh == CH_OWN)
        snprintf(line, n, "CC CHANNEL  own");
      else if (s.ccCh == CH_ANY)
        snprintf(line, n, "CC CHANNEL  any");
      else
        snprintf(line, n, "CC CHANNEL  %u", s.ccCh - 1);
      break;
    case RANGE:
      snprintf(line, n, "CC RANGE  %s", s.bipolar ? "-5 to +5V" : "0 to +5V");
      break;
    case SMOOTH:
      snprintf(line, n, "CC SMOOTH  %s", s.smooth ? "on" : "off");
      break;
  }
}

// MIDI clock is 24 ppqn, so BEAT_DIV 6 puts 16ths on CLK: a step for the drum modules it feeds,
// which then advance on real edges rather than extrapolating between quarter notes (Move companion's reasoning)
constexpr uint8_t BEAT_DIV = 6;
static uint32_t midiTicks;
static void resetTicks() { midiTicks = BEAT_DIV - 1; }  // so the first clock fires beat 1

static void onClock() {
  lastClockTickMs = millis();
  if (++midiTicks % BEAT_DIV == 0) {
    clk = true;
    clkUntil = millis() + CLK_PULSE_MS;
  }
}

static void resetPulse() { drumOuts->fire(RESET_OUT, RST_PULSE_MS * 1000); }

static void onStart() {
  resetPulse();
  resetTicks();
}

static void onStop() {
  for (Voice &v : voice) v.gate = false;
  clk = false;
  resetTicks();
}

static void onContinue() { resetTicks(); }

void begin() {
  loadSettings();
  // 0 V everywhere before the switches close (requirement 3.6)
  for (uint8_t i = 0; i < VOICES; i++) {
    board::cv_write(PITCH_CV[i], 0);
    board::cv_write(GATE_CV[i], 0);
  }
  board::cv_outputs(board::CV_ALL);
  board::cv_in_begin();  // the load correction reads each jack back (board::cv_service)
  board::gates_write(0);
  board::gate_outputs(true);

  // The audio outs are DC-coupled: they carry drums 3 and 4 as pulses, and between pulses the codec
  // sends silence, so they hold the 0 V measured in the bring-up
  // Steady state holds four blocks (two per out at the I2S output); 8 leaves room, since a failed
  // allocate would drop a hit
  AudioMemory(8);
  drumOuts = new DrumOuts();
  audioOut = new AudioOutputI2S();
  new AudioConnection(*drumOuts, 0, *audioOut, 0);  // drum 3: audio out L
  new AudioConnection(*drumOuts, 1, *audioOut, 1);  // drum 4: audio out R

  usbMIDI.setHandleNoteOn(noteOn);
  usbMIDI.setHandleNoteOff(noteOff);
  usbMIDI.setHandlePitchChange(pitchBend);
  usbMIDI.setHandleClock(onClock);
  usbMIDI.setHandleStart(onStart);
  usbMIDI.setHandleStop(onStop);
  usbMIDI.setHandleContinue(onContinue);
  usbMIDI.setHandleControlChange(control);
  trsMIDI.setHandleNoteOn(noteOn);
  trsMIDI.setHandleNoteOff(noteOff);
  trsMIDI.setHandlePitchBend(pitchBend);
  trsMIDI.setHandleClock(onClock);
  trsMIDI.setHandleStart(onStart);
  trsMIDI.setHandleStop(onStop);
  trsMIDI.setHandleContinue(onContinue);
  trsMIDI.setHandleControlChange(control);
  trsMIDI.begin(MIDI_CHANNEL_OMNI);
  trsMIDI.turnThruOff();  // no MIDI out on Boy
  MIDIDevice_BigBuffer &host = usb_host::midi();
  host.setHandleNoteOn(noteOn);
  host.setHandleNoteOff(noteOff);
  host.setHandlePitchChange(pitchBend);
  host.setHandleClock(onClock);
  host.setHandleStart(onStart);
  host.setHandleStop(onStop);
  host.setHandleContinue(onContinue);
  host.setHandleControlChange(control);
  resetTicks();
}

static void paint(uint32_t now) {
  static const char kNoteL[12] = {'C', 'C', 'D', 'D', 'E', 'F', 'F', 'G', 'G', 'A', 'A', 'B'};
  static const char kNoteS[12] = {'-', '#', '-', '#', '-', '-', '#', '-', '#', '-', '#', '-'};
  char line[32], g[VOICES][3], d[DRUMS];
  float p[VOICES];
  for (uint8_t i = 0; i < VOICES; i++) {  // the note name while the gate is on, "--" while it's off, "cc" for CCs
    const Voice &v = voice[i];
    bool on = v.gate && v.note >= 0;
    g[i][0] = isCC(i) ? 'c' : on ? kNoteL[v.note % 12] : '-';
    g[i][1] = isCC(i) ? 'c' : on ? kNoteS[v.note % 12] : '-';
    g[i][2] = 0;
    p[i] = isCC(i) ? ccOut[i][1] : v.volts;  // what's on each PITCH jack
  }
  for (uint8_t i = 0; i < DRUMS; i++) d[i] = drumSeenMs[i] && now - drumSeenMs[i] <= DRUM_DISP_MS ? '#' : '-';
  bool clocked = lastClockTickMs && now - lastClockTickMs <= 500;
  snprintf(line, sizeof(line), "G %s %s %s D%c%c%c%c %s", g[0], g[1], g[2], d[0], d[1], d[2], d[3], clocked ? "CLK" : "");
  screen::row(0, line);
  snprintf(line, sizeof(line), "P%+6.2f%+6.2f%+6.2f", p[0], p[1], p[2]);
  screen::row(1, line);
  const char *src = lastSrc == 'U' ? "USB" : lastSrc == 'H' ? "HOST" : "TRS";
  if (lastMidiMs && now - lastMidiMs <= 1000 && lastWasCC)
    snprintf(line, sizeof(line), "%s ch%-2u cc%u=%u", src, lastCh, lastNote, lastVel);
  else if (lastMidiMs && now - lastMidiMs <= 1000)
    snprintf(line, sizeof(line), "%s ch%-2u n%-3u v%u", src, lastCh, lastNote, lastVel);
  else
    snprintf(line, sizeof(line), "ch1-3 CV  ch10 drums");
  screen::row(2, line);
  settingsRow(line, sizeof(line));
  screen::row(3, line, editing);
}

// The CC outs, at 1 kHz: each moves a tenth of a 10 ms glide's way to its CC each step, or jumps with
// SMOOTH off, and is written when it has moved by a millivolt
static void serviceCC(uint32_t nowUs) {
  if (nowUs - ccLastUs < CC_STEP_US) return;
  float dt = (nowUs - ccLastUs) * 1e-6f;
  ccLastUs = nowUs;
  float k = s.smooth ? 1.0f - expf(-fminf(dt, 0.1f) / CC_GLIDE_S) : 1.0f;
  for (uint8_t i = 0; i < VOICES; i++) {
    if (!isCC(i)) continue;
    for (uint8_t j = 0; j < 2; j++) {
      float target = ccTarget(i, j);
      ccOut[i][j] += (target - ccOut[i][j]) * k;
      if (fabsf(target - ccOut[i][j]) < 0.0005f) ccOut[i][j] = target;
      if (isnan(ccWritten[i][j]) || fabsf(ccOut[i][j] - ccWritten[i][j]) >= 0.001f || ccOut[i][j] == target) {
        if (ccWritten[i][j] != ccOut[i][j]) board::cv_write(j ? PITCH_CV[i] : GATE_CV[i], ccOut[i][j]);
        ccWritten[i][j] = ccOut[i][j];
      }
    }
  }
}

// The bottom row's gesture: a turn scrolls, a press takes the item, a turn sets it, a press lets it go
static void ui(uint32_t now) {
  int32_t turns = board::encoder_turns();
  if (turns && !editing) {
    Item list[MAX_ITEMS];
    uint8_t n = listItems(list);
    sel = constrain((int32_t)sel + turns, 0, n - 1);
    lastPaintMs = 0;
  } else if (turns) {
    editBy(turns, now - lastTurnMs < 40 ? 4 : 1);
    lastTurnMs = now;
    lastPaintMs = 0;
  }
  switch (board::poll_push()) {
    case board::Push::SHORT:
      if (current().kind == LABEL) break;
      editing = !editing;
      if (!editing && changed) board::mode_store(MODE, &s, sizeof(s)), changed = false;
      lastPaintMs = 0;
      break;
    case board::Push::LONG:
      resetPulse();
      break;
    case board::Push::MENU:
      board::back_to_menu();
    default:
      break;
  }
}

void loop() {
  midiSrc = 'U';
  while (usbMIDI.read()) {
  }  // drain everything pending: the clock's timing depends on it
  midiSrc = 'T';
  while (trsMIDI.read()) {
  }
  midiSrc = 'H';
  usb_host::poll();
  board::cv_service();  // the load correction (requirement 9)

  uint32_t now = millis(), nowUs = micros();
  ui(now);
  if (clkUntil && (int32_t)(now - clkUntil) >= 0) clk = false, clkUntil = 0;
  for (uint8_t i = 0; i < GATE_DRUMS; i++)
    if (drumUntilUs[i] && (int32_t)(nowUs - drumUntilUs[i]) >= 0) drumTrig[i] = false, drumUntilUs[i] = 0;

  // pitches before gates, so anything sampling pitch on the gate's edge sees the new note
  for (uint8_t i = 0; i < VOICES; i++) {
    Voice &v = voice[i];
    if (!isCC(i) && v.dirty) board::cv_write(PITCH_CV[i], v.volts), v.dirty = false;
  }
  for (uint8_t i = 0; i < VOICES; i++) {
    Voice &v = voice[i];
    if (isCC(i)) continue;
    bool level = gateLevel(v, nowUs);
    if (level != v.gateOut) board::cv_write(GATE_CV[i], level ? GATE_VOLTS : 0), v.gateOut = level;
  }
  serviceCC(nowUs);

  uint8_t word = clk << CLOCK_BIT;
  for (uint8_t i = 0; i < GATE_DRUMS; i++) word |= drumTrig[i] << DRUM_BIT[i];
  if (word != gateWord) board::gates_write(word), gateWord = word;

  if (now - lastPaintMs >= 250) {
    paint(now);
    lastPaintMs = now;
  }
  screen::service();
}

}  // namespace move_mode
