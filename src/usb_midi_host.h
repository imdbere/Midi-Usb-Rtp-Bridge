#pragma once

#include <Arduino.h>
#include <usb/usb_host.h>

// =============================================================================
// USB MIDI Host
// =============================================================================
// Simplified USB Host driver for receiving MIDI data from connected devices.
// Based on ESP-IDF USB Host API. Supports hot-plug/unplug.
//
// NOTE: This implementation is RECEIVE-ONLY. Most USB MIDI devices (keyboards,
// controllers) only send data and don't accept incoming MIDI. If bidirectional
// USB MIDI is needed in the future, OUT endpoint support would need to be added.
// =============================================================================

// Callback type for received MIDI data
// Data format: [CIN+Cable, Status, Data1, Data2] (4 bytes per MIDI event)
using UsbMidiCallback = void (*)(const uint8_t* data, size_t length);

class UsbMidiHost {
public:
    UsbMidiHost();
    
    // Initialize USB Host
    void begin();
    
    // Process USB events - call this in loop()
    void task();
    
    // Check if a MIDI device is connected and ready
    bool isConnected() const { return _ready; }
    
    // Set callback for received MIDI data
    void setCallback(UsbMidiCallback callback) { _callback = callback; }

private:
    // USB handles
    usb_host_client_handle_t _clientHandle;
    usb_device_handle_t _deviceHandle;
    usb_transfer_t* _transfer;
    
    // State
    volatile bool _ready;           // Device is connected and transfers are active
    volatile bool _transferPending;  // A transfer is currently in-flight
    bool _needsCleanup;             // Device gone, waiting for transfer to finish
    uint8_t _pollInterval;
    unsigned long _lastPoll;
    uint32_t _eventFlags;
    int8_t _claimedInterface;       // Track which interface we claimed (-1 = none)
    
    // Callback
    UsbMidiCallback _callback;
    
    // Internal callbacks
    static void clientEventCallback(const usb_host_client_event_msg_t* event, void* arg);
    static void transferCallback(usb_transfer_t* transfer);
    
    // Cleanup after device disconnect
    void cleanupDevice();
    
    // Configuration parsing
    void processConfigDescriptor(const usb_config_desc_t* config);
};
