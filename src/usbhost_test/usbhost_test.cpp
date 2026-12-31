// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst
//
// Boy's USB host port, a bench test. The Teensy 4.1's second USB port is five pads (+5V, D-, D+,
// GND, GND), separate from the Micro-B socket and usable at the same time; this checks a socket
// wired to them. Plug a device in and the screen names it. Play it and the screen shows each MIDI
// message, which also goes on to the computer through Boy's normal socket as USB MIDI, and to the
// serial monitor with the device's names and IDs.
//
// Drivers: two hubs, MIDI (the big-buffer one, for high-speed devices), and HID keyboards and mice,
// so a spare keyboard shows the port works if no MIDI device is to hand.
//
// Every jack stays as at power-on (board::begin()). Afterwards, reflash Boy's own firmware:
// pio run -e teensy41 -t upload, in the foreground.

#include <Arduino.h>
#include <USBHost_t36.h>
#include <stdio.h>
#include <string.h>

#include "../teensy_move/board.h"

namespace {

USBHost host;
USBHub hub1(host);
USBHub hub2(host);
MIDIDevice_BigBuffer midi(host);
USBHIDParser hid1(host);
USBHIDParser hid2(host);
KeyboardController keyboard(host);
MouseController mouse(host);

USBHIDInput &mouse_usb() { return static_cast<USBHIDInput &>(mouse); }

volatile int pressed = -1;  // the last key, from the keyboard's callback
void on_press(int key) { pressed = key; }

struct Watched {
  const char *kind;
  bool (*present)();
  uint16_t (*vid)();
  uint16_t (*pid)();
  const uint8_t *(*maker)();
  const uint8_t *(*name)();
  bool was;
};

Watched watched[] = {
    {"hub", [] { return bool(hub1); }, [] { return hub1.idVendor(); }, [] { return hub1.idProduct(); },
     [] { return hub1.manufacturer(); }, [] { return hub1.product(); }, false},
    {"hub", [] { return bool(hub2); }, [] { return hub2.idVendor(); }, [] { return hub2.idProduct(); },
     [] { return hub2.manufacturer(); }, [] { return hub2.product(); }, false},
    {"MIDI", [] { return bool(midi); }, [] { return midi.idVendor(); }, [] { return midi.idProduct(); },
     [] { return midi.manufacturer(); }, [] { return midi.product(); }, false},
    {"keyboard", [] { return bool(keyboard); }, [] { return keyboard.idVendor(); },
     [] { return keyboard.idProduct(); }, [] { return keyboard.manufacturer(); },
     [] { return keyboard.product(); }, false},
    // The mouse is both a USB and a Bluetooth HID input: ask the USB side.
    {"mouse", [] { return bool(mouse_usb()); }, [] { return mouse_usb().idVendor(); },
     [] { return mouse_usb().idProduct(); }, [] { return mouse_usb().manufacturer(); },
     [] { return mouse_usb().product(); }, false},
};
constexpr int kWatched = sizeof(watched) / sizeof(watched[0]);

uint32_t messages = 0;  // every MIDI message but clock
uint32_t clocks = 0;
uint32_t keys = 0;      // keyboard presses, for the HID check
char text[22];

const char *str(const uint8_t *s) { return (s && *s) ? reinterpret_cast<const char *>(s) : ""; }

// Row 1: the device that matters most, MIDI first, then anything else present.
void show_device() {
  const Watched *best = nullptr;
  for (const Watched &w : watched)
    if (w.present() && (!best || strcmp(w.kind, "MIDI") == 0)) best = &w;
  if (!best) {
    screen::row(1, "plug in a device");
    return;
  }
  if (*str(best->name()))
    snprintf(text, sizeof text, "%.21s", str(best->name()));
  else
    snprintf(text, sizeof text, "%s %04x:%04x", best->kind, best->vid(), best->pid());
  screen::row(1, text);
}

void show_count() {
  int n = 0;
  for (const Watched &w : watched) n += w.present();
  snprintf(text, sizeof text, "USB HOST  %d found", n);
  screen::row(0, text);
}

void show_tally() {
  if (keys)
    snprintf(text, sizeof text, "msg %lu key %lu", (unsigned long)messages, (unsigned long)keys);
  else
    snprintf(text, sizeof text, "msg %lu clk %lu", (unsigned long)messages, (unsigned long)clocks);
  screen::row(3, text);
}

// One MIDI message, on row 2 and the serial monitor, and on to the computer.
void show_midi(uint8_t type, uint8_t ch, uint8_t d1, uint8_t d2) {
  switch (type) {
    case midi.NoteOn:        snprintf(text, sizeof text, "ON  %3u v%3u ch%u", d1, d2, ch); break;
    case midi.NoteOff:       snprintf(text, sizeof text, "OFF %3u v%3u ch%u", d1, d2, ch); break;
    case midi.ControlChange: snprintf(text, sizeof text, "CC  %3u =%3u ch%u", d1, d2, ch); break;
    case midi.ProgramChange: snprintf(text, sizeof text, "PROG %3u ch%u", d1, ch); break;
    case midi.PitchBend:     snprintf(text, sizeof text, "BEND %5d ch%u", int(d1 | (d2 << 7)) - 8192, ch); break;
    case midi.AfterTouchChannel: snprintf(text, sizeof text, "PRES %3u ch%u", d1, ch); break;
    case midi.AfterTouchPoly:    snprintf(text, sizeof text, "PAT %3u =%3u ch%u", d1, d2, ch); break;
    case midi.SystemExclusive:   snprintf(text, sizeof text, "SYSEX %u bytes", midi.getSysExArrayLength()); break;
    case midi.Start:    snprintf(text, sizeof text, "START"); break;
    case midi.Continue: snprintf(text, sizeof text, "CONTINUE"); break;
    case midi.Stop:     snprintf(text, sizeof text, "STOP"); break;
    case midi.SongPosition: snprintf(text, sizeof text, "SONGPOS %u", d1 | (d2 << 7)); break;
    default: snprintf(text, sizeof text, "type %02x %u %u", type, d1, d2); break;
  }
  screen::row(2, text);
  Serial.printf("midi  %s\n", text);
}

void check_devices() {
  bool changed = false;
  for (Watched &w : watched) {
    bool now = w.present();
    if (now == w.was) continue;
    w.was = now;
    changed = true;
    if (now)
      Serial.printf("found %s %04x:%04x \"%s\" \"%s\"\n", w.kind, w.vid(), w.pid(), str(w.maker()), str(w.name()));
    else
      Serial.printf("gone  %s\n", w.kind);
  }
  if (changed) {
    show_count();
    show_device();
  }
}

// Once a second, the host port's own state, read from the controller (USB2_PORTSC1), whatever the
// library makes of it: connected, enabled, the speed it took the device for, and the D+/D- line
// state. A powered device that never connects points at D+ and D-; one taken for low speed that
// should be full speed points at the two swapped. The uptime shows whether Boy restarted.
void report_port() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  uint32_t p = USB2_PORTSC1;
  static const char *const speed[] = {"full", "low", "high", "?"};
  static const char *const line[] = {"SE0", "K", "J", "?"};
  bool ccs = p & USB_PORTSC1_CCS, pe = p & USB_PORTSC1_PE;
  unsigned ls = (p >> 10) & 3, spd = (p >> 26) & 3;
  Serial.printf("port  up %lus  %s %s  speed %s  lines %s  portsc %08lx\n", (unsigned long)(millis() / 1000),
                ccs ? "connected" : "nothing", pe ? "enabled" : "off", speed[spd], line[ls], (unsigned long)p);
  bool any = false;
  for (const Watched &w : watched) any |= w.present();
  if (!any) {
    snprintf(text, sizeof text, "%s %s %s", ccs ? "conn" : "none", ccs ? speed[spd] : "", line[ls]);
    screen::row(2, text);
  }
}

}  // namespace

void setup() {
  if (!board::begin()) {
    Serial.println("usbhost_test: the EEPROM at 0x50 doesn't answer; the board is left alone.");
    while (true) {
    }
  }
  screen::begin();
  show_count();
  screen::row(1, "plug in a device");
  screen::row(2, "");
  show_tally();
  keyboard.attachPress(on_press);
  while (!Serial && millis() < 2000) {
  }
  host.begin();
  Serial.println("usbhost_test: Boy's USB host port. Plug a device in.");
}

void loop() {
  host.Task();
  check_devices();
  report_port();

  while (midi.read()) {
    uint8_t type = midi.getType(), ch = midi.getChannel(), d1 = midi.getData1(), d2 = midi.getData2();
    if (type == midi.Clock) {
      clocks++;
    } else if (type != midi.ActiveSensing) {
      messages++;
      show_midi(type, ch, d1, d2);
    }
    if (type != midi.SystemExclusive) usbMIDI.send(type, d1, d2, ch, 0);
    show_tally();
  }

  if (pressed >= 0) {
    int key = pressed;
    pressed = -1;
    keys++;
    snprintf(text, sizeof text, "key %d '%c'", key, (key >= 32 && key < 127) ? key : '?');
    screen::row(2, text);
    Serial.printf("key   %d\n", key);
    show_tally();
  }
  if (mouse.available()) {
    snprintf(text, sizeof text, "mouse %d %d b%d", mouse.getMouseX(), mouse.getMouseY(), mouse.getButtons());
    screen::row(2, text);
    mouse.mouseDataClear();
  }

  while (usbMIDI.read()) {
  }  // from the computer: ignored
  screen::service();
}
