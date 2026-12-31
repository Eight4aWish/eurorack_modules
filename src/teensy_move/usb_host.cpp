// SPDX-License-Identifier: MIT
// Copyright (c) 2026 David Baghurst

#include "usb_host.h"

namespace usb_host {

static USBHost host;
static USBHub hub1(host);
static USBHub hub2(host);
static MIDIDevice_BigBuffer device(host);

void begin() { host.begin(); }

MIDIDevice_BigBuffer &midi() { return device; }

void poll() {
  host.Task();
  while (device.read()) {
  }
}

const char *product() {
  if (!device) return nullptr;
  const uint8_t *p = device.product();
  return p ? reinterpret_cast<const char *>(p) : "";
}

}  // namespace usb_host
