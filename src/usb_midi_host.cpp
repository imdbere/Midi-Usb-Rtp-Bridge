#include "usb_midi_host.h"
#include "config.h"

// =============================================================================
// USB MIDI Host Implementation
// =============================================================================

UsbMidiHost::UsbMidiHost()
    : _clientHandle(nullptr)
    , _deviceHandle(nullptr)
    , _transfer(nullptr)
    , _ready(false)
    , _transferPending(false)
    , _needsCleanup(false)
    , _pollInterval(1)
    , _lastPoll(0)
    , _eventFlags(0)
    , _claimedInterface(-1)
    , _callback(nullptr)
{
}

void UsbMidiHost::begin() {
    // Install USB Host Library
    usb_host_config_t hostConfig = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    
    esp_err_t err = usb_host_install(&hostConfig);
    if (err != ESP_OK) {
        LOG("[USB] Host install failed: %d\n", err);
        return;
    }
    
    // Register USB Host client
    usb_host_client_config_t clientConfig = {
        .is_synchronous = true,
        .max_num_event_msg = 10,
        .async = {
            .client_event_callback = clientEventCallback,
            .callback_arg = this,
        }
    };
    
    err = usb_host_client_register(&clientConfig, &_clientHandle);
    if (err != ESP_OK) {
        LOG("[USB] Client register failed: %d\n", err);
        return;
    }
    
    LOG("[USB] Host initialized\n");
}

void UsbMidiHost::task() {
    // Handle USB Host library events (processes connect/disconnect at library level)
    usb_host_lib_handle_events(0, &_eventFlags);
    
    // Process pending device free events so new devices can connect
    if (_eventFlags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) {
        LOG("[USB] All devices freed, ready for new connection\n");
    }
    
    // Handle client-level events (DEV_GONE, NEW_DEV)
    usb_host_client_handle_events(_clientHandle, 0);
    
    // Deferred cleanup: wait for in-flight transfer to complete before freeing
    if (_needsCleanup && !_transferPending) {
        cleanupDevice();
    }
    
    // Poll for MIDI data if ready
    if (_ready && _transfer && !_transferPending) {
        unsigned long now = millis();
        if (now - _lastPoll >= _pollInterval) {
            _lastPoll = now;
            esp_err_t err = usb_host_transfer_submit(_transfer);
            if (err == ESP_OK) {
                _transferPending = true;
            }
            // Don't log errors here - they're expected during disconnect
        }
    }
}

void UsbMidiHost::cleanupDevice() {
    LOG("[USB] Cleaning up device...\n");
    
    // Mark as not ready first to stop any new transfers
    _ready = false;
    _needsCleanup = false;
    
    // Release claimed interface
    if (_claimedInterface >= 0 && _deviceHandle) {
        usb_host_interface_release(_clientHandle, _deviceHandle, _claimedInterface);
        _claimedInterface = -1;
    }
    
    // Free transfer
    if (_transfer) {
        usb_host_transfer_free(_transfer);
        _transfer = nullptr;
    }
    
    // Close device
    if (_deviceHandle) {
        usb_host_device_close(_clientHandle, _deviceHandle);
        _deviceHandle = nullptr;
    }
    
    LOG("[USB] Cleanup complete, waiting for new device...\n");
}

void UsbMidiHost::clientEventCallback(const usb_host_client_event_msg_t* event, void* arg) {
    UsbMidiHost* self = static_cast<UsbMidiHost*>(arg);
    
    switch (event->event) {
        case USB_HOST_CLIENT_EVENT_NEW_DEV: {
            LOG("[USB] Device connected (addr: %d)\n", event->new_dev.address);
            
            esp_err_t err = usb_host_device_open(
                self->_clientHandle, 
                event->new_dev.address, 
                &self->_deviceHandle
            );
            
            if (err != ESP_OK) {
                LOG("[USB] Device open failed: %d\n", err);
                return;
            }
            
            // Get and process configuration descriptor
            const usb_config_desc_t* configDesc;
            err = usb_host_get_active_config_descriptor(self->_deviceHandle, &configDesc);
            if (err != ESP_OK) {
                LOG("[USB] Get config failed: %d\n", err);
                usb_host_device_close(self->_clientHandle, self->_deviceHandle);
                self->_deviceHandle = nullptr;
                return;
            }
            
            self->processConfigDescriptor(configDesc);
            break;
        }
        
        case USB_HOST_CLIENT_EVENT_DEV_GONE: {
            LOG("[USB] Device disconnected\n");
            
            // Stop accepting new transfers immediately
            self->_ready = false;
            
            if (self->_transferPending) {
                // A transfer is still in-flight. Defer cleanup until the
                // transfer callback fires (it will see _ready==false and
                // won't re-submit). Then task() will call cleanupDevice().
                self->_needsCleanup = true;
            } else {
                // No transfer pending, clean up immediately
                self->cleanupDevice();
            }
            break;
        }
        
        default:
            break;
    }
}

void UsbMidiHost::transferCallback(usb_transfer_t* transfer) {
    UsbMidiHost* self = static_cast<UsbMidiHost*>(transfer->context);
    
    self->_transferPending = false;
    
    // Only process data if the transfer succeeded and device is still active
    if (self->_ready && 
        transfer->status == USB_TRANSFER_STATUS_COMPLETED && 
        transfer->actual_num_bytes >= 4) {
        
        // USB MIDI packets are 4 bytes each, there can be multiple per transfer
        size_t numPackets = transfer->actual_num_bytes / 4;
        
        for (size_t i = 0; i < numPackets; i++) {
            const uint8_t* packet = transfer->data_buffer + (i * 4);
            
            // Skip empty packets (CIN = 0)
            if ((packet[0] & 0x0F) == 0) continue;
            
            // Forward to callback
            if (self->_callback) {
                self->_callback(packet, 4);
            }
        }
    }
    
    // Do NOT re-submit here. Let task() handle polling.
    // This avoids race conditions during disconnect.
}

void UsbMidiHost::processConfigDescriptor(const usb_config_desc_t* config) {
    const uint8_t* ptr = config->val;
    uint16_t totalLength = config->wTotalLength;
    uint16_t offset = 0;
    
    // Parse descriptors looking for MIDI Streaming interface
    while (offset < totalLength) {
        uint8_t descLength = ptr[offset];
        if (descLength == 0) break;
        
        uint8_t descType = ptr[offset + 1];
        
        // Interface descriptor
        if (descType == USB_B_DESCRIPTOR_TYPE_INTERFACE && descLength >= 9) {
            uint8_t interfaceNum = ptr[offset + 2];
            uint8_t altSetting = ptr[offset + 3];
            uint8_t interfaceClass = ptr[offset + 5];
            uint8_t interfaceSubclass = ptr[offset + 6];
            
            // Audio class (0x01), MIDI Streaming subclass (0x03)
            if (interfaceClass == 0x01 && interfaceSubclass == 0x03) {
                LOG("[USB] Found MIDI interface %d\n", interfaceNum);
                
                esp_err_t err = usb_host_interface_claim(
                    _clientHandle, _deviceHandle, interfaceNum, altSetting
                );
                
                if (err != ESP_OK) {
                    LOG("[USB] Interface claim failed: %d\n", err);
                    offset += descLength;
                    continue;
                }
                
                _claimedInterface = interfaceNum;
                
                // Search for IN endpoint within this interface
                uint16_t searchOffset = offset + descLength;
                while (searchOffset < totalLength) {
                    uint8_t searchLen = ptr[searchOffset];
                    if (searchLen == 0) break;
                    
                    uint8_t searchType = ptr[searchOffset + 1];
                    
                    // Stop if we hit another interface
                    if (searchType == USB_B_DESCRIPTOR_TYPE_INTERFACE) break;
                    
                    // Endpoint descriptor
                    if (searchType == USB_B_DESCRIPTOR_TYPE_ENDPOINT && searchLen >= 7) {
                        uint8_t epAddr = ptr[searchOffset + 2];
                        uint16_t maxPacketSize = ptr[searchOffset + 4] | (ptr[searchOffset + 5] << 8);
                        uint8_t interval = ptr[searchOffset + 6];
                        
                        // IN endpoint (bit 7 set)
                        if (epAddr & 0x80) {
                            LOG("[USB] Found IN endpoint 0x%02X, size %d\n", epAddr, maxPacketSize);
                            
                            // Allocate transfer
                            esp_err_t err = usb_host_transfer_alloc(maxPacketSize, 0, &_transfer);
                            if (err != ESP_OK || !_transfer) {
                                LOG("[USB] Transfer alloc failed: %d\n", err);
                                searchOffset += searchLen;
                                continue;
                            }
                            
                            // Configure transfer
                            _transfer->device_handle = _deviceHandle;
                            _transfer->bEndpointAddress = epAddr;
                            _transfer->callback = transferCallback;
                            _transfer->context = this;
                            _transfer->num_bytes = maxPacketSize;
                            
                            _pollInterval = (interval > 0) ? interval : 1;
                            _transferPending = false;
                            _ready = true;
                            
                            LOG("[USB] MIDI device ready\n");
                            return;
                        }
                    }
                    
                    searchOffset += searchLen;
                }
                
                // If we didn't find an endpoint, release the interface
                usb_host_interface_release(_clientHandle, _deviceHandle, interfaceNum);
                _claimedInterface = -1;
            }
        }
        
        offset += descLength;
    }
    
    // Fallback: try default endpoint if no MIDI interface found
    LOG("[USB] No MIDI interface found, trying fallback\n");
    
    esp_err_t err = usb_host_transfer_alloc(64, 0, &_transfer);
    if (err == ESP_OK && _transfer) {
        _transfer->device_handle = _deviceHandle;
        _transfer->bEndpointAddress = 0x81;  // Common default IN endpoint
        _transfer->callback = transferCallback;
        _transfer->context = this;
        _transfer->num_bytes = 64;
        
        _pollInterval = 1;
        _transferPending = false;
        _ready = true;
        
        LOG("[USB] Using fallback endpoint\n");
    }
}
