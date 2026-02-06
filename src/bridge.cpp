#include "bridge.h"
#include "config.h"
#include "ethernet.h"
#include "usb_midi_host.h"

#include <NetworkUdp.h>
#include <AppleMIDI.h>

// =============================================================================
// MIDI Bridge Implementation
// =============================================================================

namespace {

// USB MIDI Host instance
UsbMidiHost usbMidi;

// RTP-MIDI connection count
int8_t rtpConnections = 0;

// Create AppleMIDI instance
APPLEMIDI_CREATE_INSTANCE(NetworkUDP, rtpMidi, "MIDI-Bridge", DEFAULT_CONTROL_PORT);

// Forward USB MIDI to RTP-MIDI
void onUsbMidiReceived(const uint8_t* data, size_t length) {
    if (length < 4) return;
    
    // USB MIDI packet format: [CIN+Cable, Status, Data1, Data2]
    // CIN (Code Index Number) is in lower nibble of first byte
    uint8_t cin = data[0] & 0x0F;
    uint8_t status = data[1];
    uint8_t data1 = data[2];
    uint8_t data2 = data[3];
    
    // Skip if no RTP connection
    if (rtpConnections <= 0) return;
    
    // Determine message type and length from CIN
    // Reference: USB MIDI 1.0 spec, Table 4-1
    MIDI_NAMESPACE::MidiType type;
    uint8_t msgLength;
    
    switch (cin) {
        case 0x0:  // Miscellaneous - reserved
        case 0x1:  // Cable events - reserved
            return;
            
        case 0x2:  // Two-byte system common
            type = static_cast<MIDI_NAMESPACE::MidiType>(status);
            msgLength = 2;
            break;
            
        case 0x3:  // Three-byte system common
            type = static_cast<MIDI_NAMESPACE::MidiType>(status);
            msgLength = 3;
            break;
            
        case 0x4:  // SysEx starts or continues
        case 0x5:  // SysEx ends with 1 byte
        case 0x6:  // SysEx ends with 2 bytes
        case 0x7:  // SysEx ends with 3 bytes
            // SysEx handling would require buffering - skip for now
            return;
            
        case 0x8:  // Note Off
            type = MIDI_NAMESPACE::NoteOff;
            msgLength = 3;
            break;
            
        case 0x9:  // Note On
            type = MIDI_NAMESPACE::NoteOn;
            msgLength = 3;
            break;
            
        case 0xA:  // Poly KeyPress (Aftertouch)
            type = MIDI_NAMESPACE::AfterTouchPoly;
            msgLength = 3;
            break;
            
        case 0xB:  // Control Change
            type = MIDI_NAMESPACE::ControlChange;
            msgLength = 3;
            break;
            
        case 0xC:  // Program Change
            type = MIDI_NAMESPACE::ProgramChange;
            msgLength = 2;
            break;
            
        case 0xD:  // Channel Pressure (Aftertouch)
            type = MIDI_NAMESPACE::AfterTouchChannel;
            msgLength = 2;
            break;
            
        case 0xE:  // Pitch Bend
            type = MIDI_NAMESPACE::PitchBend;
            msgLength = 3;
            break;
            
        case 0xF:  // Single byte (real-time)
            type = static_cast<MIDI_NAMESPACE::MidiType>(status);
            msgLength = 1;
            break;
            
        default:
            return;
    }
    
    // Extract channel (1-16) from status byte for channel messages
    uint8_t channel = (status & 0x0F) + 1;
    
    // Build and send MIDI message
    MIDI_NAMESPACE::Message<128> msg;
    msg.valid = true;
    msg.type = type;
    msg.channel = channel;
    msg.data1 = data1;
    msg.data2 = data2;
    msg.length = msgLength;
    
    rtpMidi.send(msg);
    
    LOG("[USB->RTP] Type=0x%02X Ch=%d D1=%d D2=%d\n", status, channel, data1, data2);
}

// Forward RTP-MIDI to USB (logging only - see note in usb_midi_host.h)
void onRtpMidiReceived(const MIDI_NAMESPACE::Message<128>& msg) {
    if (!msg.valid) return;
    
    LOG("[RTP->USB] Type=0x%02X Ch=%d D1=%d D2=%d (receive-only, not forwarded)\n",
        static_cast<uint8_t>(msg.type), msg.channel, msg.data1, msg.data2);
    
    // NOTE: USB Host mode is receive-only. Most MIDI keyboards/controllers
    // don't accept incoming MIDI data anyway. If bidirectional USB support
    // is needed, OUT endpoint handling would need to be added to UsbMidiHost.
}

void setupRtpMidiCallbacks() {
    // Connection management
    ApplertpMidi.setHandleConnected([](const APPLEMIDI_NAMESPACE::ssrc_t& ssrc, const char* name) {
        rtpConnections++;
        LOG("[RTP] Connected: %s (ssrc=%u, total=%d)\n", name, ssrc, rtpConnections);
    });
    
    ApplertpMidi.setHandleDisconnected([](const APPLEMIDI_NAMESPACE::ssrc_t& ssrc) {
        rtpConnections--;
        LOG("[RTP] Disconnected (ssrc=%u, total=%d)\n", ssrc, rtpConnections);
    });
    
    // Use unified message callback for all incoming MIDI
    rtpMidi.setHandleMessage(onRtpMidiReceived);
}

}  // anonymous namespace

namespace Bridge {

void begin() {
    // Initialize USB MIDI Host
    LOG("[Bridge] Starting USB MIDI Host...\n");
    usbMidi.begin();
    usbMidi.setCallback(onUsbMidiReceived);
    
    // Initialize AppleMIDI
    LOG("[Bridge] Starting AppleMIDI...\n");
    
    // Update session name to match the device name (with MAC suffix)
    if (Ethernet::isConnected()) {
        ApplertpMidi.setName(Ethernet::getDeviceName());
    }
    
    rtpMidi.begin(MIDI_CHANNEL_OMNI);
    setupRtpMidiCallbacks();
    
    LOG("[Bridge] Listening on port %d\n", ApplertpMidi.getPort());
}

void task() {
    // Process USB MIDI events
    usbMidi.task();
    
    // Process RTP-MIDI events
    rtpMidi.read();
}

bool isUsbConnected() {
    return usbMidi.isConnected();
}

bool isRtpConnected() {
    return rtpConnections > 0;
}

}  // namespace Bridge
