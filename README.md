# NOMAD

A slim handheld for maps, turn-by-turn directions and Meshtastic messages, with no internet, no phone network and no PC. When an [Atlas](https://github.com/atlas-navigate/atlas-control) is near, NOMAD connects to it and shows its screen too.

> **Status, December 2026:** the software is complete and tested on a PC. **It has not run on the real board yet.** See [what has been tested](#what-has-been-tested).

<table><tr>
<td align="center"><img src="screens/home.png" width="200" alt="Home screen with the time, battery and unread messages"><br><sub>Home</sub></td>
<td align="center"><img src="screens/nav.png" width="200" alt="Turn-by-turn directions at night"><br><sub>Directions</sub></td>
<td align="center"><img src="screens/messages.png" width="200" alt="List of mesh conversations"><br><sub>Messages</sub></td>
<td align="center"><img src="screens/atlas_messages.png" width="200" alt="Atlas's own Messages page on NOMAD"><br><sub>Atlas's screen on NOMAD</sub></td>
</tr></table>

<sub>All pictures are drawn by NOMAD's real screen code on a PC, with made-up people and networks. Map data © <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>.</sub>

- [How to use it](#how-to-use-it): [map and directions](#map-and-directions), [messages](#messages-and-people), [Atlas](#atlas), [Scanner](#scanner), [calculator](#calculator), [settings](#settings)
- [Set it up](#set-it-up)
- [What has been tested](#what-has-been-tested)
- [What is in this folder](#what-is-in-this-folder)

## How to use it

**Getting around**

- The five tabs at the bottom open Home, Map, Messages, People and ATLAS. Home also has the Calculator, Scanner, GPS and compass, and Settings.
- **The lower side button (Action) always goes back to the map**, from anywhere. On the map it moves back to where you are.
- The bar at the top shows the time, GPS accuracy, mesh radio, Atlas or Wi-Fi, and battery.
- The screen turns off by itself, but not during directions. Touch it to wake it: that first touch does nothing else.
- The slide switch turns the mesh radio on and off. Everything else keeps working without it.

### Map and directions

<table><tr>
<td align="center"><img src="screens/map.png" width="200" alt="Map at night with two people on it"><br><sub>Map, night colors</sub></td>
<td align="center"><img src="screens/search.png" width="200" alt="Search results for highland"><br><sub>Where to?</sub></td>
<td align="center"><img src="screens/nav_day.png" width="200" alt="Directions in day colors"><br><sub>Directions, day colors</sub></td>
<td align="center"><img src="screens/steps.png" width="200" alt="List of the next turns"><br><sub>The next turns</sub></td>
</tr></table>

1. Tap **Where to?** and type a town, street or place. The nearest matches come first.
2. Tap a result, or **Go** for the first one. You can also hold your finger on the map to go to that spot.
3. Follow the arrow at the top. Tap it to see the list of turns. NOMAD finds a new way by itself if you leave the route.
4. Tap **End** to stop.

Drag to move the map, use **+** and **−** to zoom, and the round target button to come back to yourself. People from your mesh who share their position are on the map in green. Day and night map colors are under Settings, Display.

Directions need a GPS position, so start outside. The card covers the lower 48 states and Washington, D.C.

### Messages and People

<table><tr>
<td align="center"><img src="screens/chat.png" width="200" alt="A conversation with the keyboard open"><br><sub>A conversation</sub></td>
<td align="center"><img src="screens/people.png" width="200" alt="People heard on the mesh with distance"><br><sub>People</sub></td>
</tr></table>

- **Messages** has the channels, which everyone on them can read, and your private conversations. Type and tap **Send**. "Delivered" means the other radio confirmed it.
- **People** lists everyone your radio has heard: how long ago, over how many hops, and how far away. Tap someone to write to them.
- **Go to** at the top of a conversation starts directions to that person, if they share their position.

The keyboard's **123** key has numbers, and **#+=** has more signs.

### Atlas

<table><tr>
<td align="center"><img src="screens/atlas.png" width="200" alt="Connected to Atlas"><br><sub>Connected</sub></td>
<td align="center"><img src="screens/atlas_note.png" width="200" alt="Note that messages come from the radio of Atlas"><br><sub>The first time</sub></td>
<td align="center"><img src="screens/atlas_messages.png" width="200" alt="Messages page of Atlas"><br><sub>Its own page</sub></td>
</tr></table>

1. Open the **ATLAS** tab and tap **Connect to Atlas**.
2. Check that both show the same code. The owner of the Atlas taps **Allow**.

From then on NOMAD finds that Atlas by itself, also after it moves to another Wi-Fi network. Its screen opens on NOMAD when it comes near, but never over directions, a message you are typing or a calculation. Tap, drag and type as usual. The side button goes back to NOMAD.

**Messages you send on Atlas's screen come from Atlas's radio.** To write as yourself, use NOMAD's own Messages.

This needs the [patch for Atlas](atlas/README.md), and has not been tried on a real Atlas yet.

### Scanner

<table><tr>
<td align="center"><img src="screens/scanner.png" width="200" alt="Devices found nearby with signal strength"><br><sub>What is nearby</sub></td>
<td align="center"><img src="screens/scanner_tracker.png" width="200" alt="Page of an item tracker with its signal over time"><br><sub>An item tracker</sub></td>
</tr></table>

Shows Bluetooth devices, 2.4 GHz Wi-Fi networks, mesh radios and drones that announce themselves. Tap one to see its signal over the last minute: walk around, and it gets stronger as you get closer. An orange dot marks item trackers such as AirTags.

The Scanner only listens, and the list is gone when you leave. The **?** explains what it can and can't find.

### Calculator

<table><tr>
<td align="center"><img src="screens/calculator.png" width="200" alt="Calculator with an answer"><br><sub>Calculator</sub></td>
<td align="center"><img src="screens/gps.png" width="200" alt="GPS and compass page"><br><sub>GPS and compass</sub></td>
<td align="center"><img src="screens/compass_setup.png" width="200" alt="Compass setup, step 3 of 3"><br><sub>Setting up the compass</sub></td>
</tr></table>

Brackets, percent and a history: tap **History** and then a line to use it again.

**GPS and compass** shows how exact your position is. Set up the compass once, away from metal: the page guides you through three steps. Then the arrow on the map turns with you while you stand still.

### Settings

<table><tr>
<td align="center"><img src="screens/settings.png" width="200" alt="Settings list"><br><sub>Settings</sub></td>
<td align="center"><img src="screens/wifi.png" width="200" alt="Wi-Fi networks nearby"><br><sub>Wi-Fi</sub></td>
<td align="center"><img src="screens/radio.png" width="200" alt="Mesh radio settings"><br><sub>Mesh radio</sub></td>
<td align="center"><img src="screens/radio_saved.png" width="200" alt="Radio settings saved and checked"><br><sub>Saved and checked</sub></td>
</tr></table>

- **Wi-Fi:** join any 2.4 GHz network with a password or without. NOMAD works without Wi-Fi.
- **Mesh radio:** your name, region, channels and the rest. Tap **Save to the radio**: the radio restarts, and NOMAD reads everything back to check it. Every radio on your mesh needs the same region, speed and channel key. Settings that would cut the radio off are locked.
- **Transmit power stays between 1 and 22 dBm**, because of the mesh switch.
- **Battery:** charge and time left are estimates from the voltage. They get better after the battery has been used from full to nearly empty once.
- **Reset** erases what NOMAD saved. It does not touch the mesh radio or the map card.

## Set it up

**First time? Follow [docs/BRINGUP.md](docs/BRINGUP.md).** It brings up one part at a time.

**Don't fit the battery yet: use USB power.** Open battery questions are listed under "Limits and open risks" in the build guide.

### 1. Load the firmware

- Build and load: `cd firmware && pio run -t upload`, through the USB-C port marked USB TO UART.
- Or load the ready-made file: `esptool --chip esp32p4 write_flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43.bin`.
- If the board has an older chip (revision 1.x), use `nomad_waveshare_p4_43_old_chip.bin`, or build with `pio run -e nomad_old_chip -t upload`. `esptool chip_id` shows the revision.

### 2. Set up the Heltec V4

Do this over its own USB-C, with the antenna on and no battery connected. Flash Meshtastic 2.7.20 or newer (`heltec-v4`) first.

```bash
meshtastic --set lora.region US --set lora.tx_power 22
meshtastic --set position.gps_mode NOT_PRESENT --set bluetooth.enabled false --set display.screen_on_secs 10
meshtastic --set serial.enabled true --set serial.mode PROTO --set serial.baud BAUD_115200 --set serial.rxd 44 --set serial.txd 43
```

Keep `lora.tx_power` at 22. At full power the Heltec can draw 0.75 A, and the mesh switch is rated for 0.5 A.

### 3. Write the map card

You need a 64 GB microSD card marked A1 or A2, and [docs/MAP_CARD.md](docs/MAP_CARD.md). The image is 28 GB, too big for GitHub: make it with `card-tools/build_us_card.sh all`.

## What has been tested

As of 22 December 2026.

### Tested on a PC

Run `sim/run_all.sh` to repeat these. It runs NOMAD's real code against simulated parts.

| Part | How |
|---|---|
| Routing, full US card | 2,000 random routes, all as fast as an exact search of the whole country. Average 1,967 km and 2,085 card reads; worst 4,792 |
| Routes against another router | Valhalla, from the same road data: 200 city pairs in the Northeast and 246 in the Midwest. Seven differ by more than 10% in length or time. In six, NOMAD's route is at most 5% slower by Valhalla's own speeds; the seventh ends outside that Valhalla map and is still to be checked |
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
- Routes in the West and South against another router. That comparison is running.

## What is in this folder

The full guide is the "NOMAD build guide" document. This folder holds the files it refers to.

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

## Licences of what this uses

Inter font: SIL OFL. Screen start-up code: MIT (ultramcu) and Apache-2.0 (Waveshare). Magnetic north: World Magnetic Model 2025, public domain. GT911 touch driver: Apache-2.0. Map data: OpenStreetMap contributors, ODbL (show the credit in the product).
The Heltec radio runs Meshtastic firmware, GPL-3.0, as a separate device. NOMAD's own code talks to it over a wire. Its list of radio settings (`firmware/core/radio_fields.h`) is made from Meshtastic's definition files, which are GPL-3.0 too: have that checked before you sell NOMAD with closed source.
QR codes: Project Nayuki, MIT. Drone Remote ID: Open Drone ID, Apache-2.0. Bluetooth maker names: Nordic Semiconductor, BSD 3-Clause.
Map card: see `card-tools/LICENSE_MAP_DATA.txt`.
