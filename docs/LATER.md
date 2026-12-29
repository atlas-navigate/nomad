# What is left to do

As of 29 December 2026. The software is finished and tested on a PC. What is left needs the hardware, an ATLAS, or a decision.

## On the board

Nothing has run on real hardware yet, so expect some fixes. **Use USB power, with the battery unplugged.**

- [ ] Get a microSD card marked A1, 64 GB because of the house numbers, and write the map to it: [MAP_CARD.md](MAP_CARD.md).
- [ ] Before printing the case: get a position outdoors with the SparkFun NEO-F10N board and its antenna at 3.3 V, and measure the parts listed in [HARDWARE.md](HARDWARE.md).
- [ ] First power-on, from step 1 of [BRINGUP.md](BRINGUP.md).
- [ ] Add one part at a time: map card, GPS, compass, Heltec, then Wi-Fi and Bluetooth. Measure the wire to the Heltec before connecting it.
- [ ] Measure speed, memory and power use, and fix what turns up.

## Updates and ATAK

- [x] Make the signing key, commit its public half and build again. Done on 25 December 2026: the ready-to-load files have it.
- [ ] Keep a copy of `~/nomad-keys/release.pem` and its passphrase away from this PC. Without them, no NOMAD can be updated over Wi-Fi again.
- [x] Publish the first release. Version 1.1.0 is on GitHub since 25 December 2026.
- [x] Publish version 1.1.1, which warns when the battery voltage is too high. On GitHub since 26 December 2026.
- [x] Publish version 1.2.0, with saved places and the better search. On GitHub since 26 December 2026.
- [x] Publish version 1.3.0, with house numbers. On GitHub since 27 December 2026. The map card for it is not on GitHub.
- [x] Publish version 1.3.1, which sets the GPS board up for the Waveshare Q23 antenna. On GitHub since 29 December 2026.
- [ ] Publish version 1.4.0: the glass look, settings in plain words, sharing your location, the passcode and the games. It is ready: `tools/release.sh publish dist/NOTES-1.4.0.txt`.
- [ ] Steps 13 to 15 of [BRINGUP.md](BRINGUP.md): the games, the passcode, and sharing between two NOMADs.
- [ ] Steps 17 and 18 of [BRINGUP.md](BRINGUP.md): a real ATAK phone, a real TAK Server, an update and the way back.
- [x] Measure the time from touch to picture on ATLAS's screen again, on a quiet PC. Done for 1.2.0 on 26 December 2026: 115 to 168 ms in three runs, under the limit of 250 ms.
- [ ] The next Atlas release brings the switch "Follow Atlas to new Wi-Fi networks" (it is in Atlas's `main`, but newer than 0.1.4). Until then, following is switched on with the call in [atlas/README.md](../atlas/README.md).

## When ATLAS (the Jetson) is within reach

Nothing has been installed on it. **Ask the owner before connecting or installing anything.**

- [ ] Run a separate test copy of the `nomad-link` branch beside the live ATLAS, without replacing it.
- [ ] Measure with Ray running, and stop if a target is missed:

  | Target | On a PC, 25 December 2026 |
  |---|---|
  | At least 8 pictures per second while scrolling | 29 |
  | Under 250 ms from touch to picture | 109 to 205 ms |
  | Under 700 MB of memory | about 460 MB |
  | Ray no more than 10% slower | not measured |

- [ ] See whether ATLAS's map page (WebGL) runs on the GPU or in software. `atlas-nomad-view.service` has `PrivateDevices=yes`, which blocks the GPU: change that for the test.
- [ ] Try a long press on a real ATLAS page.
- [ ] Install through ATLAS's own installer, then check that it works with the internet unplugged.
- [x] Compare city-to-city routes with another router. Done on the PC with Valhalla: [ROUTE_CHECK.md](ROUTE_CHECK.md).
- [x] Put the changes into Atlas Control's `main` branch.
- [x] Publish a signed Atlas release with NOMAD support: 0.1.4.
- [ ] Look for work on the Jetson that was never pushed to GitHub, then install 0.1.4 and add the browser. See [atlas/README.md](../atlas/README.md).
- [ ] If the targets are missed: show the numbers and ask. The fallback is NOMAD's own screens for Home, Ray, Messages and Alerts.

## To decide

- [ ] A license for this repository. The list of radio settings comes from Meshtastic's GPL-3.0 files, which may limit the choice.
- [x] Whether the next map card gets house numbers: yes (27 December 2026), from the National Address Database and the Census Bureau, because OpenStreetMap has too few. A larger card is fine if it is needed.
- [x] Make the map card with house numbers: 31.5 GB (27 December 2026). It needs a 64 GB card.
- [ ] On the board: how long the list takes after typing an address. NOMAD reads the card up to about 430 times for its house numbers, and the screen stands still meanwhile. If that is too long, lower `MOST_READS` in `firmware/core/houses.h`.
- [ ] `test_tak_net` allows 20 seconds to sign in. On 27 December 2026 that was once too short, while the firmware was being compiled on the same PC. By itself it passed 3 of 3 times. Another time the test program was ended by a write to a closed connection. It now ignores that signal, as the phone does.
- [ ] Whether the next map card gets places that are drawn as buildings or areas, such as some malls and hospitals.
- [ ] Whether to host the 31.5 GB map image. Without that, everybody builds it themselves.
- [ ] The open battery questions in the build guide, before a battery is fitted.
- [ ] Before selling: have a lawyer check the map data and Meshtastic licenses.
