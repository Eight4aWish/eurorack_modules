// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst
//
// The Teensy 4.1's USB host port: a third MIDI input beside the Micro-B socket (Boy as a device) and the TRS
// jack. A controller plugged in there (FM-1, MPC Sample, a Launchkey; through a hub too) plays Boy with no
// computer. Proven on Boy, 2026-12-31: full-speed devices and the MPC Sample at high speed, which needs the
// big-buffer MIDI driver. A mode sets its handlers on midi() as it does on usbMIDI, and calls poll() every pass.

#pragma once

#include <USBHost_t36.h>

namespace usb_host {

void begin();                   // once, at power-on
MIDIDevice_BigBuffer &midi();   // the MIDI device on the host port, for a mode's handlers
void poll();                    // the host's housekeeping, then every pending message through the handlers
const char *product();          // the MIDI device's name, "" if none or nameless; nullptr if nothing is plugged in

}  // namespace usb_host
