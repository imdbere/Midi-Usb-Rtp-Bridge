/**
 * MIDI USB-RTP Bridge for ESP32-P4-NANO
 * 
 * Creates a bidirectional bridge between:
 * - USB Host MIDI (for MIDI keyboards/controllers)
 * - RTP-MIDI/AppleMIDI over Ethernet
 * 
 * All MIDI messages received on one interface are forwarded to the other.
 */

#include <Arduino.h>
#include "config.h"
#include "ethernet.h"
#include "bridge.h"

// =============================================================================
// Setup
// =============================================================================

void setup() {
    // Initialize serial for debugging
    DEBUG_SERIAL.begin(DEBUG_BAUD_RATE);
    delay(1000);
    
    LOG_LN("");
    LOG_LN("==========================================");
    LOG_LN("  MIDI USB-RTP Bridge for ESP32-P4-NANO");
    LOG_LN("==========================================");
    LOG_LN("");
    
    // Initialize Ethernet
    LOG_LN("[Init] Starting Ethernet...");
    Ethernet::begin();
    
    // Wait for IP address (with timeout)
    LOG_LN("[Init] Waiting for IP address...");
    unsigned long startTime = millis();
    while (!Ethernet::isConnected() && (millis() - startTime < 30000)) {
        delay(100);
    }
    
    if (!Ethernet::isConnected()) {
        LOG_LN("[Init] No IP after 30s, continuing anyway...");
    }
    
    // Start mDNS if connected
    if (Ethernet::isConnected()) {
        Ethernet::startMdns(APPLEMIDI_PORT);
    }
    
    // Initialize MIDI bridge
    LOG_LN("[Init] Starting MIDI bridge...");
    Bridge::begin();
    
    // Ready
    LOG_LN("");
    LOG_LN("==========================================");
    LOG_LN("  Bridge Ready!");
    LOG_LN("==========================================");
    if (Ethernet::isConnected()) {
        LOG("[Init] mDNS: %s.local\n", Ethernet::getMdnsName());
        LOG("[Init] AppleMIDI port: %d\n", APPLEMIDI_PORT);
    }
    LOG_LN("[Init] Waiting for connections...");
    LOG_LN("==========================================");
    LOG_LN("");
}

// =============================================================================
// Main Loop
// =============================================================================

// Track connection states for recovery
static bool wasEthConnected = false;

void loop() {
    // Check for Ethernet reconnection
    bool ethNow = Ethernet::isConnected();
    if (ethNow && !wasEthConnected) {
        LOG_LN("[Recovery] Ethernet reconnected, restarting mDNS...");
        Ethernet::startMdns(APPLEMIDI_PORT);
    }
    wasEthConnected = ethNow;
    
    // Process MIDI bridge events
    Bridge::task();
}
