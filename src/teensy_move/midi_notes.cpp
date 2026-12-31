// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst

#include "midi_notes.h"

#include <MIDI.h>

#include "usb_host.h"

MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, trsNotes);

namespace midi_notes {

constexpr uint8_t DRUMS_CH = 10;

static Note noteOn, noteOffFn;
static Bend bendFn;
static Stop stopFn;

static void off(byte ch, byte note, byte) {
  if (ch != DRUMS_CH) noteOffFn(note);
}

static void on(byte ch, byte note, byte vel) {
  if (!vel) return off(ch, note, 0);
  if (ch != DRUMS_CH) noteOn(note);
}

// Both inputs pass the bend centred, -8192 to +8191; +-2 semitones, as mode 1
static void bend(byte, int value) { bendFn(2.0f * value / 8192.0f); }

static void stop() { stopFn(); }

static void control(byte ch, byte number, byte) {
  if (ch != DRUMS_CH && (number == 120 || number == 123)) stopFn();  // All Sound Off, All Notes Off
}

void begin(Note onFn, Note offFn, Bend bendTo, Stop stopTo) {
  noteOn = onFn;
  noteOffFn = offFn;
  bendFn = bendTo;
  stopFn = stopTo;
  usbMIDI.setHandleNoteOn(on);
  usbMIDI.setHandleNoteOff(off);
  usbMIDI.setHandlePitchChange(bend);
  usbMIDI.setHandleStop(stop);
  usbMIDI.setHandleControlChange(control);
  trsNotes.setHandleNoteOn(on);
  trsNotes.setHandleNoteOff(off);
  trsNotes.setHandlePitchBend(bend);
  trsNotes.setHandleStop(stop);
  trsNotes.setHandleControlChange(control);
  trsNotes.begin(MIDI_CHANNEL_OMNI);
  trsNotes.turnThruOff();  // no MIDI out on Boy
  MIDIDevice_BigBuffer &host = usb_host::midi();
  host.setHandleNoteOn(on);
  host.setHandleNoteOff(off);
  host.setHandlePitchChange(bend);
  host.setHandleStop(stop);
  host.setHandleControlChange(control);
}

void clock(Tick tick, Tick start) {
  usbMIDI.setHandleClock(tick);
  usbMIDI.setHandleStart(start);
  usbMIDI.setHandleContinue(start);
  trsNotes.setHandleClock(tick);
  trsNotes.setHandleStart(start);
  trsNotes.setHandleContinue(start);
  MIDIDevice_BigBuffer &host = usb_host::midi();
  host.setHandleClock(tick);
  host.setHandleStart(start);
  host.setHandleContinue(start);
}

void poll() {
  while (usbMIDI.read()) {
  }
  while (trsNotes.read()) {
  }
  usb_host::poll();
}

}  // namespace midi_notes
