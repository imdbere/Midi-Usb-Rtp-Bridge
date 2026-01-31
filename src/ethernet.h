#pragma once

#include <Arduino.h>

// =============================================================================
// Ethernet Management
// =============================================================================
// Handles Ethernet initialization, mDNS registration, and connection state.
// Includes automatic recovery when cable is reconnected.
// =============================================================================

namespace Ethernet {

// Initialize Ethernet with event handling
void begin();

// Check if Ethernet has a valid IP address
bool isConnected();

// Get the device name (with MAC suffix)
const char* getDeviceName();

// Get the mDNS hostname (lowercase, with MAC suffix)  
const char* getMdnsName();

// Start mDNS service (call after IP is obtained)
void startMdns(uint16_t appleMidiPort);

}  // namespace Ethernet
