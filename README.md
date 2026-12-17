# Saturn P4 — experimental ChiTu printer network bridge

**v0.1.0 source prototype. NOT production-ready or flashed firmware.**

An independent native ESP-IDF implementation for the Waveshare
ESP32-P4-Module-DEV-KIT (SKU 30560 family, P4 plus C6), intended initially
for Kevin's Elegoo Saturn S with the confirmed J6 USART connection.
Keep the working Raspberry Pi / Mariner installation separate.

## Implemented in this revision

- ESP-IDF/FreeRTOS build project, C6 Wi-Fi STA via ESP-Hosted/ESP-WiFi-Remote.
- Dedicated high-speed TinyUSB MSC using the onboard microSD.
- Two mutually exclusive, persistent storage modes: upload mode mounts FAT32
  locally without USB MSC; printer mode exposes raw blocks only, without
  mounting that card in the application. Mode changes require restart.
- Local web dashboard on port 8080; key-protected API requests.
- Root-level CTB listing and streaming upload, with browser progress and
  separate saving phase, size verification and no overwrite.
- Passive ChiTu M4000 / M4006 status polling, byte progress and raw Z
  monitoring (NOT completed layers or time remaining).
- Optional experimental start, pause, resume and cancel, **disabled by default**.
  Each action checks a fresh printer state, requires explicit confirmation,
  sends once and reports transmission, not execution.
- Host-side parser tests and GitHub Actions build workflow.

Not yet implemented: SDCP v3, UVTools network compatibility, MQTT,
persistent print history, CTB thumbnail/layer parsing, camera, TLS,
seamless concurrent upload/printing, or unattended control. These are
subsequent milestones after hardware verification. Byte offset is NOT a
completed exposure layer.

## Build on Windows

Install ESP-IDF v5.5.2 using Espressif's installer or VS Code ESP-IDF
extension. Select ESP32-P4/RISC-V tools and open an ESP-IDF command prompt.
Extract this archive, open its SaturnP4 directory, then run:

    idf.py set-target esp32p4
    idf.py menuconfig

In **Saturn P4 controller**, set your 2.4 GHz Wi-Fi SSID, password and a unique
16–128 character dashboard key. Keep UART and experimental controls disabled
initially. Save configuration. The credentials are compiled into your local
firmware; do not publish that build or its sdkconfig. This project targets
the ESP-IDF 5.5 series; don't migrate to 6.x without checking dependencies.

Confirm ESP-Hosted slave ESP32-C6, SDIO slot 1, 4-bit bus, CLK18/CMD19,
D0–D3=14–17, reset GPIO54. Onboard microSD is assigned slot 0. Verify the
actual board revision, SD LDO, flash/PSRAM and OTG jumper configuration. If
C6 firmware is missing/incompatible, first run Waveshare's Wi-Fi example
and follow its C6 flashing procedure. Do not erase/flash the C6 blindly.

With the printer disconnected, connect the P4 programming port to your PC
and check Device Manager for the actual COM number:

    idf.py build
    idf.py -p COM5 flash monitor

Substitute your actual COM port. Monitor should print the assigned IP
address. Open http://P4-IP:8080/ (substitute the address) and enter the key.

Initial mode is upload. Use a spare FAT32-formatted card. With Wi-Fi
disabled, "First boot USB printer mode" in menuconfig allows a standalone
MSC enumeration test on the first boot. A saved NVS mode takes precedence.

No secrets are supplied. Wi-Fi / HTTP require valid credentials. The
interface is plain HTTP on a trusted private LAN only. Do not port-forward
it or expose it to the internet or an untrusted network.

## Hardware and bring-up

Read docs/BRINGUP.md before connecting any printer wires. The board
variant, OTG routing, VBUS isolation/sensing, C6 firmware and SD LDO
setting need confirmation on the actual hardware.

## Source layout

| Path | Purpose |
|---|---|
| main/storage.c | FAT ownership, SDMMC and MSC, NVS mode |
| main/network.c | Wi-Fi station via C6 |
| main/protocol.c | Pure ChiTu parser and command validation |
| main/printer.c | Serialized UART and optional controls |
| main/web.c | Authenticated HTTP API and streaming staging writes |
| main/index.html | Embedded standalone web dashboard |
| main/Kconfig.projbuild | Configuration menu, controls default off |
| tests/run_tests.sh | Host parser and dashboard JS checks |
| .github/workflows/build.yml | Host tests and ESP-IDF build on GitHub Actions |

## Validation

Run ./tests/run_tests.sh on Linux (or WSL) with gcc, Python and optionally
Node. When LeakSanitizer is incompatible with the process sandbox use
ASAN_OPTIONS=detect_leaks=0 ./tests/run_tests.sh; ASan/UBSan still run.

The host tests and dashboard JS syntax were run in development. An optional
Playwright mock-browser smoke test is included (tests/dashboard-smoke.cjs);
the local browser executable was unavailable so that test was not run. The full
ESP-IDF cross-build, flashing, actual C6 Wi-Fi, USB enumeration, SD access
and physical printer controls remain unverified. The included GitHub Actions
workflow can build on GitHub but has not yet been executed. No firmware binary
is supplied. Treat as an initial development branch.

## References

- https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT
- https://github.com/espressif/esp-idf/tree/v5.5.2/examples/peripherals/usb/device/tusb_msc
- https://components.espressif.com/components/espressif/esp_tinyusb
- https://github.com/espressif/esp-hosted-mcu
- https://github.com/espressif/esp-wifi-remote
- https://github.com/mariner3d/mariner — serial command behavior referenced;
  the source here is an independent implementation.
