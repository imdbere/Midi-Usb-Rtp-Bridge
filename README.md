# MIDI USB-RTP Bridge

A firmware for ESP32-P4 boards that bridges USB MIDI devices (keyboards, controllers, etc.) to the network via RTP-MIDI (AppleMIDI). Connect a USB MIDI device on one side and access it as a network MIDI device from your DAW on the other.

## Motivation

The only commercial product I could find that does this is the [DOREMiDi UR-1 Pro](https://www.doremidi.cn/h-pd-55.html) at ~$90, which doesn't seem to be readily available anywhere. An ESP32-P4 board costs a fraction of that and has all the required hardware built in.

## Hardware

Written for the [Waveshare ESP32-P4-NANO](https://www.waveshare.com/esp32-p4-nano.htm), but should work with any ESP32-P4 board that has Ethernet and USB Host connectivity.

Ethernet was chosen over Wi-Fi because MIDI is latency-sensitive and Wi-Fi jitter is too unpredictable for reliable real-time performance.

## Features

- Bridges USB MIDI to RTP-MIDI (AppleMIDI) over Ethernet
- DHCP for automatic network configuration
- mDNS/Bonjour advertisement as `midi-bridge-XXXX` (where `XXXX` is derived from the board's MAC address), allowing multiple bridges on the same network
- USB hot-plug/unplug support -- reconnect a USB MIDI device without resetting the board
- Ethernet reconnect support -- unplug and replug the cable and the bridge resumes operation, including re-advertising via mDNS
- Serial debug output at 115200 baud

## Host Software

- **macOS**: MIDI over network is supported natively via Audio MIDI Setup. No additional software needed.
- **Windows**: Use [rtpMIDI by Tobias Erichsen](https://www.tobias-erichsen.de/software/rtpmidi.html), a free driver that is compatible with Apple's network MIDI implementation.

## Building

The project uses PlatformIO with the Arduino framework. Since PlatformIO doesn't yet officially support ESP32-P4 boards, the [pioarduino](https://github.com/pioarduino/platform-espressif32) community fork is used as the platform.

```
pio run            # build
pio run -t upload  # flash
pio device monitor # serial monitor
```

## Dependencies

- [lathoub/AppleMIDI](https://github.com/lathoub/Arduino-AppleMIDI-Library) -- RTP-MIDI session and transport
- Arduino-ESP32 ETH and ESPmDNS libraries (included with the framework)

## Credits

The USB Host MIDI driver is a simplified rewrite based on [sauloverissimo/ESP32_Host_MIDI](https://github.com/sauloverissimo/ESP32_Host_MIDI), stripped down to the essentials for raw MIDI receive over the ESP-IDF USB Host API.

## License

MIT
