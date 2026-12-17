# Bench bring-up checklist

## 1. Verify the development board

This targets Waveshare **ESP32-P4-Module-DEV-KIT**, with C6 and TF slot, not a
bare module or a different P4 carrier. Check revision against the schematic.

| Signal | Proposed assignment |
|---|---|
| TF SDMMC slot | 0 (fixed IOMUX) |
| TF CLK / CMD | GPIO43 / GPIO44 |
| TF D0–D3 | GPIO39 / GPIO40 / GPIO41 / GPIO42 |
| TF I/O LDO | channel 4, configurable; verify revision |
| C6 SDIO slot | 1 |
| C6 CLK / CMD / D0–D3 | GPIO18 / GPIO19 / GPIO14–17 |
| C6 reset/enable | GPIO54 (verify revision) |
| UART1 TX / RX | GPIO21 / GPIO20 (proposed unused header pins) |

Verify the supported USB DEVICE connection from the schematic and jumper
settings. Board variants route high-speed OTG differently. Do not connect
two USB host ports or use a regular A-to-A host cable. Confirm self-powered
USB configuration, VBUS sensing and jumper positions before connecting a
printer. Both sides may supply 5 V. Prevent backfeed without defeating
required VBUS sensing. Do not join independently powered 5 V rails.

Use a correctly rated regulated supply via the documented board power input.
Turn off and unplug equipment before changing wiring. Check voltages before
connecting UART. Avoid powering the printer via GPIO or vice versa.

## 2. Independent Wi-Fi and SD test

- [ ] No printer connections; verify Waveshare P4/C6 Wi-Fi demo.
- [ ] Insert spare 4–32 GB microSD formatted with one FAT32 partition, not exFAT.
- [ ] Flash configured firmware; keep UART and printer controls disabled.
- [ ] Verify IP via monitor. Connect dashboard, port 8080.
- [ ] List and upload a small CTB with simple ASCII filename.
- [ ] Verify reported size and reject duplicate filenames.
- [ ] With a spare card disconnect network during a test upload; reboot in
        upload mode and verify no incomplete file appears as a CTB.
- [ ] Compare file hash with original on PC after safely removing card with
        equipment off. Firmware verifies length, not cryptographic hash.

No automatic formatting. Mount failure is reported. Back up before any
disk repair; do not use your only copy of print files.

## 3. MSC test

- [ ] With printer disconnected, switch to printer mode in dashboard.
- [ ] Confirm success via serial log.
- [ ] Using documented device connection and power arrangement, attach PC
        and confirm FAT32 drive enumeration.
- [ ] Read CTB; compare size/hash with original.
- [ ] Properly eject on computer and physically disconnect USB.
- [ ] Verify local list/upload APIs return conflict in printer mode.
- [ ] Return to upload mode. Repeat transfers/switches at least 10 times.
- [ ] Only then attach to idle Saturn S; check USB menu and previews without
        starting a print.

Mode change commits the next owner to NVS, sends HTTP 202 and reboots.
Upload mode has no active MSC; printer mode has no local FAT mount.
The host may write raw blocks. Single owner only. Default TinyUSB device
descriptors are used; physical USB disconnection is a manual requirement.
Never switch while printing, never remove the card with power on, and do
not upload while printing. If UART is configured, switching additionally
requires two confirmed idle readings; UART initialization failure blocks
switching. With UART disabled, visually confirm idle and disconnect USB.

If Wi-Fi becomes unavailable, fix network or reprogram locally with USB
physically disconnected. There is no mode switch button in v0.1. Erasing ESP
flash then reflashing resets NVS mode but deletes other internal ESP data;
backup first. This is not intended to erase the external card.

## 4. Passive J6 UART test

With both devices off and verified **3.3 V** logic compatibility:

| Saturn S wire | P4 |
|---|---|
| Yellow — GND | GND |
| Blue — printer TX (PA9) | GPIO20 RX |
| Green — printer RX (PA10) | GPIO21 TX |

Do not connect J6 5 V. GPIO numbers are not Raspberry Pi header pin numbers.
Check the actual Waveshare header. Enable SATURN_UART_ENABLE, leave
SATURN_ALLOW_CONTROLS off, rebuild and flash; 115200 8N1, no flow control.

- [ ] M4000 idle response parses D:0/0/0.
- [ ] Bare keepalive or malformed responses report Unknown, never Idle.
- [ ] Verify selected file and byte progress in a manually started print.
- [ ] Verify pause and resume; raw Z includes lift travel, not current layer.

## 5. Optional experimental controls

Enable SATURN_ALLOW_CONTROLS only after previous bench tests. Use one
known CTB in the card root. Before motion, verify plate, vat, cover and
clearance. Start uses M23 /filename, M4006 filename readback and
M6030 'filename'; pause M25, resume M24, cancel M33. These follow the
Mariner protocol, not generic FDM G-code.

Start requires confirmed idle and ready USB printer mode; pause confirmed
printing; resume confirmed paused; cancel active. Commands sent once,
no automatic retries; HTTP 202 means transmitted, not acknowledged
or executed. Check physical printer screen; use physical controls if
uncertain. Do not use this prototype unattended.

## 6. Next milestones

- Verify cross-build, C6, USB, storage, power loss, reconnection.
- Consider hardware mode button and automatic safe media handover only
  after reliable host eject/idle detection. Preserve one owner.
- CTB v4 metadata and thumbnails, layer calculation without lift-hop errors.
- Persistent print history in internal flash, NTP, uncertain outcomes.
- SDCP v3 discovery UDP 3000; WebSocket and file upload TCP 3030.
- MQTT/Home Assistant, optional camera.
