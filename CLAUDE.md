# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

An Arduino sketch for an ESP32 that exposes a physical sensor as a **Matter** occupancy/presence sensor. Designed for integration with Yandex Smart Home via the Matter protocol over Wi-Fi.

## Build & Flash

This is a standard Arduino project. Build and upload using either:

**Arduino IDE 2.x**
- Board: `ESP32` family (e.g. *ESP32 Dev Module*)
- Required libraries: `Matter` (Silicon Labs / arduino-matter), `WiFi` (bundled with ESP32 core)
- Sketch → Upload (`Ctrl+U`)

**arduino-cli**
```bash
arduino-cli compile --fqbn esp32:esp32:esp32 Matter_Sensor
arduino-cli upload  --fqbn esp32:esp32:esp32 -p <PORT> Matter_Sensor
arduino-cli monitor -p <PORT> -c baudrate=115200   # serial monitor
```

There are no automated tests — validation is done by observing Serial output at 115200 baud.

## Architecture

Single-file sketch (`Matter_Sensor.ino`) with three logical stages that run sequentially in `setup()`:

1. **Wi-Fi** (`connectWiFi`) — scans for networks, connects, blocks until IPv4 is obtained. Uses an event callback (`onWiFi`) to detect `GOT_IP`.
2. **Matter endpoint init** — `IOState.begin()` + `IOState.onChange(onChangeFromMatter)` must happen *before* `Matter.begin()`.
3. **Matter commissioning** (`connectMatter`) — calls `Matter.begin()`, then blocks until the device is commissioned. Pairing code / QR URL are printed to Serial.

`loop()` handles two independent concerns:
- **Decommission** (factory reset): hold BOOT button > 5 s → `Matter.decommission()`.
- **Sensor debounce**: reads `sensePin`, applies 30 ms debounce, toggles the Matter OnOff state on the *rising edge* (contact closed), mirrors state to the LED.

## Hardware Pin Map

| Pin | Role |
|-----|------|
| 0 (BOOT) | Decommission button (INPUT_PULLUP, active-low) |
| 2 | Status LED (OUTPUT) |
| 4 | Sense input — contact/button (INPUT_PULLUP, active-low) |

## Important Notes

- **Wi-Fi credentials** live in `secrets.h` (git-ignored). Copy `secrets.h.example` → `secrets.h` and fill in your network details before building.
- `MatterOccupancySensor` reports state via `setOccupancy(bool)`; `false` = clear, `true` = presence detected. It is a read-only sensor — the Matter controller cannot push state to it, so there is no `onChange` callback.
- Matter commissioning state is stored in ESP32 NVS (non-volatile storage). To re-commission, hold BOOT ≥ 5 s or erase NVS via `esptool.py`.
