# NOMAD

Mesh phone: maps, turn-by-turn routing and Meshtastic messages with no internet, no PC and no ATLAS. Links to ATLAS when it is near.
The full guide is the "NOMAD build guide" doc. This folder holds the files it refers to.

| Folder | What is in it |
|---|---|
| `case/` | STL files, print set (3MF) and the assembly (STEP) |
| `renders/`, `screens/` | Pictures of the phone, and its real screens drawn by the firmware code |
| `hardware/` | Wiring schematic (PDF, SVG) and parts list (CSV) |
| `firmware/core/` | Portable code: routing, directions, map, messages, ATLAS link, screens. Tested on a PC |
| `firmware/src/`, `firmware/lib/` | The part that touches real hardware. It compiles for the ESP32-P4, but **has not run on one yet** |
| `firmware/ready-to-load/` | The compiled firmware for the Waveshare board, one file for each chip version |
| `card-tools/` | Makes the map card. `build_us_card.sh all` builds the whole US from fresh data |
| `dist/` | The finished US map card image, its checksum, contents and license. Not in git: 28 GB |
| `docs/` | [First power-on](docs/BRINGUP.md), [writing the map card](docs/MAP_CARD.md), [to do later](docs/LATER.md) |
| `atlas/` | Patch for Atlas Control: the link with NOMAD, and ATLAS's own screen on NOMAD |
| `sim/` | Simulator and tests: `sim/run_all.sh region.osm.pbf [patched-atlas-folder]` |

**First time? Follow [docs/BRINGUP.md](docs/BRINGUP.md).**

**Don't fit the battery yet.** Open battery questions are listed under "Limits and open risks" in the build guide.

## Load the firmware

- Build and load: `cd firmware && pio run -t upload`, through the USB-C port marked USB TO UART.
- Or load the ready-made file: `esptool --chip esp32p4 write_flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43.bin`.
- If the board has an older chip (revision 1.x), use `nomad_waveshare_p4_43_old_chip.bin`, or build with `pio run -e nomad_old_chip -t upload`. `esptool chip_id` shows the revision.

## Set up the Heltec V4

Do this over its own USB-C, with the antenna on and no battery connected. Flash Meshtastic 2.7.20 or newer (`heltec-v4`) first.

```bash
meshtastic --set lora.region US --set lora.tx_power 22
meshtastic --set position.gps_mode NOT_PRESENT --set bluetooth.enabled false --set display.screen_on_secs 10
meshtastic --set serial.enabled true --set serial.mode PROTO --set serial.baud BAUD_115200 --set serial.rxd 44 --set serial.txd 43
```

Keep `lora.tx_power` at 22. At full power the Heltec can draw 0.75 A, and the mesh switch is rated for 0.5 A.

## What has been tested

As of 22 December 2026.

### Tested on a PC

Run `sim/run_all.sh` to repeat these. It runs NOMAD's real code against simulated parts.

| Part | How |
|---|---|
| Routing, full US card | 2,000 random routes, all as fast as an exact search of the whole country. Average 1,967 km and 2,085 card reads; worst 4,792 |
| US card image | Every byte read back. A city, the nearest Main Street and a route in each of the 48 states and D.C. 50 places drawn at four zooms, no missing tiles |
| Directions | Simulated drives with 4 m of GPS noise and a forced detour. No false reroutes with the car 13 m beside the mapped road |
| Mesh wire protection | Random switching of the radio's power. The wire is let go within 0.4 s, also in the middle of a message |
| Messages and radio settings | Against Meshtastic's official Python library. A locked setting or a power above 22 is never sent |
| Wi-Fi, clock, battery, calculator, compass, Scanner | Simulated networks, discharge curves, sensors and radio packets |
| Message sealing | RFC 8439, and random messages against OpenSSL |
| Link with ATLAS | Against the real ATLAS app: changed Wi-Fi, changed address, an impostor |
| ATLAS's screen on NOMAD | The real ATLAS app, nginx and browser: 30 pictures per second, 109 to 177 ms from touch to picture, back on NOMAD in under 2 s when ATLAS disappears |
| ATLAS's own tests | The same 7 fail on this PC with and without the patch. Installer and migration tests pass in Ubuntu 24.04 |
| Screens | About 140 pictures, each looked at. Everything that can be tapped is at least 48 pixels |
| Firmware | Builds for both chip versions |

### Tested on the board

Nothing yet.

### Not tested

- Everything in `firmware/src/`: screen, touch, card reader, GPS, compass, the mesh wire, Wi-Fi, Bluetooth, the JPEG decoder and TLS on the real chip.
- Speed and memory on the real chip, and how long a route takes from a real card.
- Whether a little current leaks into the Heltec while it is off, and what NOMAD draws.
- Battery percentage and time left on a real battery.
- The update of the Wi-Fi and Bluetooth chip, and drones that use long-range Bluetooth.
- ATLAS's screen on a real Jetson: speed, memory, and its effect on Ray. See [docs/LATER.md](docs/LATER.md).
- Routes against another router.

## Licences of what this uses

Inter font: SIL OFL. Screen start-up code: MIT (ultramcu) and Apache-2.0 (Waveshare). Magnetic north: World Magnetic Model 2025, public domain. GT911 touch driver: Apache-2.0. Map data: OpenStreetMap contributors, ODbL (show the credit in the product).
The Heltec radio runs Meshtastic firmware, GPL-3.0, as a separate device. NOMAD's own code talks to it over a wire. Its list of radio settings (`firmware/core/radio_fields.h`) is made from Meshtastic's definition files, which are GPL-3.0 too: have that checked before you sell NOMAD with closed source.
QR codes: Project Nayuki, MIT. Drone Remote ID: Open Drone ID, Apache-2.0. Bluetooth maker names: Nordic Semiconductor, BSD 3-Clause.
Map card: see `card-tools/LICENSE_MAP_DATA.txt`.
