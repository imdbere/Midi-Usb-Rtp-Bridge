/**
 * MIDI USB-RTP Bridge for ESP32-P4-NANO
 * 
 * This firmware creates a bidirectional bridge between:
 * - USB Host MIDI (for connecting MIDI keyboards/controllers)
 * - RTP-MIDI/AppleMIDI over Ethernet (for network MIDI connectivity)
 * 
 * All MIDI messages received on one interface are forwarded to the other.
 */

#include <Arduino.h>
#include <ETH.h>
#include <ESPmDNS.h>
#include <NetworkUdp.h>

// AppleMIDI library
#define SerialMon Serial
#include <AppleMIDI.h>

// USB Host MIDI
#include "usb-midi/USB_Conexion.h"

// ============================================================================
// Configuration
// ============================================================================

static const char* DEVICE_NAME = "MIDI-Bridge";
static const char* MDNS_NAME = "midi-bridge";

// ============================================================================
// Global State
// ============================================================================

static bool ethConnected = false;
static int8_t rtpMidiConnected = 0;

// ============================================================================
// AppleMIDI Setup
// ============================================================================

// Create AppleMIDI instance using NetworkUDP (works with both WiFi and ETH)
APPLEMIDI_CREATE_INSTANCE(NetworkUDP, MIDI, DEVICE_NAME, DEFAULT_CONTROL_PORT);

// ============================================================================
// USB MIDI Handler - Extends USB_Conexion to bridge to RTP-MIDI
// ============================================================================

class USBMIDIBridge : public USB_Conexion {
public:
    USBMIDIBridge() : USB_Conexion() {}
    
    void onDeviceConnected() override {
        Serial.println("[USB] MIDI device connected");
    }
    
    void onDeviceDisconnected() override {
        Serial.println("[USB] MIDI device disconnected");
    }
    
    void onMidiDataReceived(const uint8_t* data, size_t length) override {
        // USB MIDI packets are 4 bytes: [Cable/CIN, Status, Data1, Data2]
        if (length < 4) return;
        
        uint8_t cin = data[0] & 0x0F;  // Code Index Number
        uint8_t status = data[1];
        uint8_t data1 = data[2];
        uint8_t data2 = data[3];
        
        // Only forward if we have an RTP-MIDI connection
        if (rtpMidiConnected <= 0) return;
        
        uint8_t channel = (status & 0x0F) + 1;  // MIDI channels are 1-16
        uint8_t msgType = status & 0xF0;
        
        switch (msgType) {
            case 0x80:  // Note Off
                Serial.printf("[USB->RTP] NoteOff ch=%d note=%d vel=%d\n", channel, data1, data2);
                MIDI.sendNoteOff(data1, data2, channel);
                break;
                
            case 0x90:  // Note On
                if (data2 == 0) {
                    // Note On with velocity 0 is equivalent to Note Off
                    Serial.printf("[USB->RTP] NoteOff ch=%d note=%d vel=0\n", channel, data1);
                    MIDI.sendNoteOff(data1, 0, channel);
                } else {
                    Serial.printf("[USB->RTP] NoteOn ch=%d note=%d vel=%d\n", channel, data1, data2);
                    MIDI.sendNoteOn(data1, data2, channel);
                }
                break;
                
            case 0xA0:  // Polyphonic Aftertouch
                Serial.printf("[USB->RTP] PolyAT ch=%d note=%d pressure=%d\n", channel, data1, data2);
                MIDI.sendAfterTouch(data1, data2, channel);
                break;
                
            case 0xB0:  // Control Change
                Serial.printf("[USB->RTP] CC ch=%d cc=%d val=%d\n", channel, data1, data2);
                MIDI.sendControlChange(data1, data2, channel);
                break;
                
            case 0xC0:  // Program Change
                Serial.printf("[USB->RTP] PC ch=%d prog=%d\n", channel, data1);
                MIDI.sendProgramChange(data1, channel);
                break;
                
            case 0xD0:  // Channel Aftertouch
                Serial.printf("[USB->RTP] ChanAT ch=%d pressure=%d\n", channel, data1);
                MIDI.sendAfterTouch(data1, channel);
                break;
                
            case 0xE0:  // Pitch Bend
                {
                    int pitchBend = (data2 << 7) | data1;  // 14-bit value
                    Serial.printf("[USB->RTP] PitchBend ch=%d val=%d\n", channel, pitchBend);
                    MIDI.sendPitchBend(pitchBend, channel);
                }
                break;
                
            case 0xF0:  // System messages
                // Handle system common/realtime messages
                switch (status) {
                    case 0xF8:  // Timing Clock
                        MIDI.sendClock();
                        break;
                    case 0xFA:  // Start
                        MIDI.sendStart();
                        break;
                    case 0xFB:  // Continue
                        MIDI.sendContinue();
                        break;
                    case 0xFC:  // Stop
                        MIDI.sendStop();
                        break;
                    case 0xFE:  // Active Sensing
                        MIDI.sendActiveSensing();
                        break;
                    case 0xFF:  // System Reset
                        MIDI.sendSystemReset();
                        break;
                    default:
                        // Other system messages (SysEx, etc.) - not implemented
                        break;
                }
                break;
        }
    }
};

USBMIDIBridge usbMidi;

// ============================================================================
// Ethernet Event Handler
// ============================================================================

void onEthEvent(arduino_event_id_t event, arduino_event_info_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:
            Serial.println("[ETH] Started");
            ETH.setHostname(DEVICE_NAME);
            break;
            
        case ARDUINO_EVENT_ETH_CONNECTED:
            Serial.println("[ETH] Link Up");
            break;
            
        case ARDUINO_EVENT_ETH_GOT_IP:
            Serial.print("[ETH] Got IP: ");
            Serial.println(ETH.localIP());
            Serial.print("[ETH] MAC: ");
            Serial.println(ETH.macAddress());
            Serial.printf("[ETH] Link: %dMbps %s\n", 
                ETH.linkSpeed(), 
                ETH.fullDuplex() ? "Full Duplex" : "Half Duplex");
            ethConnected = true;
            break;
            
        case ARDUINO_EVENT_ETH_LOST_IP:
            Serial.println("[ETH] Lost IP");
            ethConnected = false;
            break;
            
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            Serial.println("[ETH] Link Down");
            ethConnected = false;
            break;
            
        case ARDUINO_EVENT_ETH_STOP:
            Serial.println("[ETH] Stopped");
            ethConnected = false;
            break;
            
        default:
            break;
    }
}

// ============================================================================
// RTP-MIDI Callbacks for forwarding to USB
// ============================================================================

void setupRtpMidiCallbacks() {
    // Connection management
    AppleMIDI.setHandleConnected([](const APPLEMIDI_NAMESPACE::ssrc_t& ssrc, const char* name) {
        rtpMidiConnected++;
        Serial.printf("[RTP] Connected to session %s (ssrc: %u)\n", name, ssrc);
    });
    
    AppleMIDI.setHandleDisconnected([](const APPLEMIDI_NAMESPACE::ssrc_t& ssrc) {
        rtpMidiConnected--;
        Serial.printf("[RTP] Disconnected (ssrc: %u)\n", ssrc);
    });
    
    // MIDI message handlers - forward to USB
    // Note: USB Host mode typically doesn't support sending TO the device,
    // but we log the messages for debugging. If bidirectional USB is needed,
    // additional implementation would be required.
    
    MIDI.setHandleNoteOn([](byte channel, byte note, byte velocity) {
        Serial.printf("[RTP->USB] NoteOn ch=%d note=%d vel=%d\n", channel, note, velocity);
        // TODO: Forward to USB device if supported
    });
    
    MIDI.setHandleNoteOff([](byte channel, byte note, byte velocity) {
        Serial.printf("[RTP->USB] NoteOff ch=%d note=%d vel=%d\n", channel, note, velocity);
        // TODO: Forward to USB device if supported
    });
    
    MIDI.setHandleControlChange([](byte channel, byte controller, byte value) {
        Serial.printf("[RTP->USB] CC ch=%d cc=%d val=%d\n", channel, controller, value);
    });
    
    MIDI.setHandleProgramChange([](byte channel, byte program) {
        Serial.printf("[RTP->USB] PC ch=%d prog=%d\n", channel, program);
    });
    
    MIDI.setHandlePitchBend([](byte channel, int bend) {
        Serial.printf("[RTP->USB] PitchBend ch=%d val=%d\n", channel, bend);
    });
    
    MIDI.setHandleAfterTouchChannel([](byte channel, byte pressure) {
        Serial.printf("[RTP->USB] ChanAT ch=%d pressure=%d\n", channel, pressure);
    });
    
    MIDI.setHandleAfterTouchPoly([](byte channel, byte note, byte pressure) {
        Serial.printf("[RTP->USB] PolyAT ch=%d note=%d pressure=%d\n", channel, note, pressure);
    });
    
    MIDI.setHandleClock([]() {
        // Don't log clock messages - too frequent
    });
    
    MIDI.setHandleStart([]() {
        Serial.println("[RTP->USB] Start");
    });
    
    MIDI.setHandleContinue([]() {
        Serial.println("[RTP->USB] Continue");
    });
    
    MIDI.setHandleStop([]() {
        Serial.println("[RTP->USB] Stop");
    });
}

// ============================================================================
// Setup
// ============================================================================

void setup() {
    Serial.begin(115200);
    delay(1000);  // Wait for serial monitor
    
    Serial.println();
    Serial.println("=========================================");
    Serial.println("  MIDI USB-RTP Bridge for ESP32-P4-NANO");
    Serial.println("=========================================");
    Serial.println();
    
    // Initialize Ethernet
    Serial.println("[INIT] Starting Ethernet...");
    Network.onEvent(onEthEvent);
    
    // ETH.begin() uses the pin definitions from pins_arduino.h
    if (!ETH.begin()) {
        Serial.println("[ERROR] Ethernet initialization failed!");
        Serial.println("[ERROR] Check hardware connections.");
    }
    
    // Wait for IP address
    Serial.println("[INIT] Waiting for IP address...");
    unsigned long startTime = millis();
    while (!ethConnected && (millis() - startTime < 30000)) {
        delay(100);
    }
    
    if (!ethConnected) {
        Serial.println("[WARN] No IP address after 30s, continuing anyway...");
    }
    
    // Initialize mDNS
    if (ethConnected) {
        Serial.println("[INIT] Starting mDNS...");
        if (MDNS.begin(MDNS_NAME)) {
            Serial.printf("[mDNS] Registered as %s.local\n", MDNS_NAME);
            // Register the AppleMIDI service for discovery
            MDNS.addService("apple-midi", "udp", DEFAULT_CONTROL_PORT);
            Serial.println("[mDNS] AppleMIDI service registered");
        } else {
            Serial.println("[WARN] mDNS initialization failed");
        }
    }
    
    // Initialize AppleMIDI
    Serial.println("[INIT] Starting AppleMIDI...");
    MIDI.begin(MIDI_CHANNEL_OMNI);
    setupRtpMidiCallbacks();
    
    Serial.printf("[RTP] Listening on port %d\n", AppleMIDI.getPort());
    Serial.printf("[RTP] Session name: %s\n", AppleMIDI.getName());
    
    // Initialize USB Host MIDI
    Serial.println("[INIT] Starting USB Host MIDI...");
    usbMidi.begin();
    
    // Print ready message
    Serial.println();
    Serial.println("=========================================");
    Serial.println("  Bridge Ready!");
    Serial.println("=========================================");
    if (ethConnected) {
        Serial.printf("  IP Address: %s\n", ETH.localIP().toString().c_str());
        Serial.printf("  mDNS: %s.local\n", MDNS_NAME);
        Serial.printf("  AppleMIDI Port: %d\n", AppleMIDI.getPort());
    }
    Serial.println("  Waiting for connections...");
    Serial.println("=========================================");
    Serial.println();
}

// ============================================================================
// Main Loop
// ============================================================================

void loop() {
    // Process AppleMIDI (handles both session management and MIDI messages)
    MIDI.read();
    
    // Process USB MIDI events
    usbMidi.task();
}
