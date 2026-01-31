#include "ethernet.h"
#include "config.h"

#include <ETH.h>
#include <ESPmDNS.h>

// =============================================================================
// Ethernet Implementation
// =============================================================================

namespace {

bool ethConnected = false;
bool mdnsStarted = false;
char deviceName[32] = {0};
char mdnsName[32] = {0};

void buildDeviceNames() {
    // Get MAC address
    uint8_t mac[6];
    ETH.macAddress(mac);
    
    // Build device name with last 4 hex chars of MAC
    snprintf(deviceName, sizeof(deviceName), "%s-%02X%02X", 
             DEVICE_NAME_PREFIX, mac[4], mac[5]);
    
    // Build mDNS name (lowercase)
    snprintf(mdnsName, sizeof(mdnsName), "midi-bridge-%02x%02x", 
             mac[4], mac[5]);
    
    LOG("[ETH] Device name: %s\n", deviceName);
    LOG("[ETH] mDNS name: %s.local\n", mdnsName);
}

void onEthEvent(arduino_event_id_t event, arduino_event_info_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:
            LOG("[ETH] Started\n");
            break;
            
        case ARDUINO_EVENT_ETH_CONNECTED:
            LOG("[ETH] Link up\n");
            break;
            
        case ARDUINO_EVENT_ETH_GOT_IP:
            LOG("[ETH] IP: %s\n", ETH.localIP().toString().c_str());
            LOG("[ETH] Speed: %dMbps %s\n", 
                ETH.linkSpeed(), 
                ETH.fullDuplex() ? "Full Duplex" : "Half Duplex");
            
            // Build device names now that we have MAC
            buildDeviceNames();
            
            ethConnected = true;
            break;
            
        case ARDUINO_EVENT_ETH_LOST_IP:
            LOG("[ETH] Lost IP\n");
            ethConnected = false;
            break;
            
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            LOG("[ETH] Link down\n");
            ethConnected = false;
            mdnsStarted = false;  // Will need to restart mDNS on reconnect
            break;
            
        case ARDUINO_EVENT_ETH_STOP:
            LOG("[ETH] Stopped\n");
            ethConnected = false;
            mdnsStarted = false;
            break;
            
        default:
            break;
    }
}

}  // anonymous namespace

namespace Ethernet {

void begin() {
    // Register event handler
    Network.onEvent(onEthEvent);
    
    // Start Ethernet (uses pins from pins_arduino.h)
    if (!ETH.begin()) {
        LOG("[ETH] Initialization failed!\n");
    }
}

bool isConnected() {
    return ethConnected;
}

const char* getDeviceName() {
    return deviceName;
}

const char* getMdnsName() {
    return mdnsName;
}

void startMdns(uint16_t appleMidiPort) {
    if (mdnsStarted || !ethConnected) {
        return;
    }
    
    if (MDNS.begin(mdnsName)) {
        // Register AppleMIDI service for discovery
        MDNS.addService("apple-midi", "udp", appleMidiPort);
        
        LOG("[mDNS] Registered: %s.local\n", mdnsName);
        LOG("[mDNS] AppleMIDI service on port %d\n", appleMidiPort);
        
        mdnsStarted = true;
    } else {
        LOG("[mDNS] Failed to start\n");
    }
}

}  // namespace Ethernet
