#ifndef ESP32_PIN_CONFIG_H
#define ESP32_PIN_CONFIG_H

// USB Pin Configuration for ESP32-P4
// The ESP32-P4 has dedicated USB pins that don't need explicit configuration
// USB_DP and USB_DN are fixed on the chip

// These defines are kept for compatibility with the library but
// the ESP32-P4 uses dedicated USB peripheral pins
#define USB_DP_PIN  -1  // Not configurable on ESP32-P4
#define USB_DN_PIN  -1  // Not configurable on ESP32-P4

#endif // ESP32_PIN_CONFIG_H
