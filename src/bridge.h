#pragma once

#include <Arduino.h>

// =============================================================================
// MIDI Bridge
// =============================================================================
// Handles bidirectional MIDI message forwarding between USB and RTP-MIDI.
// Uses raw MIDI messages without high-level parsing/reconstruction.
// =============================================================================

namespace Bridge {

// Initialize the bridge (USB MIDI Host + AppleMIDI)
void begin();

// Process bridge events - call this in loop()
void task();

// Check connection status
bool isUsbConnected();
bool isRtpConnected();

}  // namespace Bridge
