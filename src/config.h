#pragma once

// =============================================================================
// MIDI USB-RTP Bridge Configuration
// =============================================================================

// Device identification
#define DEVICE_NAME_PREFIX    "MIDI-Bridge"    // mDNS will append MAC suffix
#define APPLEMIDI_PORT        5004             // Default AppleMIDI port

// Debug output
#define DEBUG_SERIAL          Serial
#define DEBUG_BAUD_RATE       115200
#define DEBUG_ENABLED         1

// Logging macros
#if DEBUG_ENABLED
    #define LOG(...)          DEBUG_SERIAL.printf(__VA_ARGS__)
    #define LOG_LN(msg)       DEBUG_SERIAL.println(msg)
#else
    #define LOG(...)          ((void)0)
    #define LOG_LN(msg)       ((void)0)
#endif
