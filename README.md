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
| `firmware/ready-to-load/` | The compiled firmware for the Waveshare board, in one file |
| `card-tools/` | Makes the microSD card from OpenStreetMap extracts and ATLAS's `map.pmtiles` |
| `atlas/` | Patch for Atlas Control, so ATLAS tells NOMAD which Wi-Fi it is moving to |
| `sim/` | Simulator and tests: `sim/run_all.sh region.osm.pbf [patched-atlas-folder]` |

**Don't fit the battery yet.** Open battery questions are listed under "Limits and open risks" in the build guide.

## Load the firmware

- Build and load: `cd firmware && pio run -t upload`, through the USB-C port marked USB TO UART.
- Or load the ready-made file: `esptool --chip esp32p4 write_flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43.bin`.
- If the board has an older chip (revision 1.x), build with `pio run -e nomad_old_chip -t upload`. `esptool chip_id` shows the revision.

## Set up the Heltec V4

Do this over its own USB-C, with the antenna on and no battery connected. Flash Meshtastic 2.7.20 or newer (`heltec-v4`) first.

```bash
meshtastic --set lora.region US --set lora.tx_power 22
meshtastic --set position.gps_mode NOT_PRESENT --set bluetooth.enabled false --set display.screen_on_secs 10
meshtastic --set serial.enabled true --set serial.mode PROTO --set serial.baud BAUD_115200 --set serial.rxd 44 --set serial.txd 43
```

Keep `lora.tx_power` at 22. At full power the Heltec can draw 0.75 A, and the mesh switch is rated for 0.5 A.

## Test results (on a PC, 21 December 2026)

- Routing: 2,000 random trips on real Baltimore and Harrisburg roads. All matched an exact shortest-path search.
- Size: 4 million junction test network. Average trip 129 km: 185 card reads to find the route, 857 more to read every turn.
- Directions: simulated 1 Hz GPS drives with 4 m noise, one forced detour each. Both rerouted and arrived.
- City driving: with a 1 m GPS and the car 13 m to the side of the mapped road, no false reroutes.
- Compass: 200 random sensor mountings, 8,000 headings around the US. Average error 0.5°, worst 3.1°, with a simulated sensor. Walking shake: worst 13°.
- GPS settings: the second-band message matches u-blox's published bytes.
- Message sealing: matches RFC 8439 and 20,000 random messages against OpenSSL.
- Mesh switch: 2,000 random runs of switching the radio on and off. NOMAD always noticed within 0.4 s and never reported it wrong.
- Build: compiles and links for the ESP32-P4, both chip revisions (1.5 MB).
- Messages: both directions checked against Meshtastic's official Python library.
- ATLAS link: ten situations against the patched ATLAS app, including a changed Wi-Fi, a changed address, a missed switch and an impostor.
- ATLAS's own tests: same results with and without the patch (31 fail on this x86 PC both ways, because they need the Jetson).

## Licences of what this uses

Inter font: SIL OFL. Screen start-up code: MIT (ultramcu) and Apache-2.0 (Waveshare). Magnetic north: World Magnetic Model 2025, public domain. GT911 touch driver: Apache-2.0. Map data: OpenStreetMap contributors, ODbL (show the credit in the product).
The Heltec radio runs Meshtastic firmware, GPL-3.0, as a separate device. NOMAD's own code talks to it over a wire and contains none of it.
