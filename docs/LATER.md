# What is left to do

As of 25 December 2026. The software is finished and tested on a PC. What is left needs the hardware, an ATLAS, or a decision.

## On the board

Nothing has run on real hardware yet, so expect some fixes. **Use USB power, with the battery unplugged.**

- [ ] Get a 32 GB microSD card marked A1 and write the map to it: [MAP_CARD.md](MAP_CARD.md).
- [ ] First power-on, from step 1 of [BRINGUP.md](BRINGUP.md).
- [ ] Add one part at a time: map card, GPS, compass, Heltec, then Wi-Fi and Bluetooth. Measure the wire to the Heltec before connecting it.
- [ ] Measure speed, memory and power use, and fix what turns up.

## Updates and ATAK

- [ ] Make the signing key: `tools/release.sh key` asks you for a passphrase. Keep a copy of both. Then commit `firmware/core/release_key.h` and build again. **Do this before the first NOMAD is loaded for real:** one that is built without the key can only be updated over USB.
- [ ] Push, and publish the first release: `tools/release.sh publish NOTES.txt`. NOMADs see nothing until then.
- [ ] Steps 14 and 15 of [BRINGUP.md](BRINGUP.md): a real ATAK phone, a real TAK Server, an update and the way back.
- [ ] The next Atlas release brings the switch "Follow Atlas to new Wi-Fi networks" (branch `nomad-wifi-switch`). Until then, following is switched on with the call in [atlas/README.md](../atlas/README.md).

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
- [ ] Whether to host the 28 GB map image. Without that, everybody builds it themselves.
- [ ] The open battery questions in the build guide, before a battery is fitted.
- [ ] Before selling: have a lawyer check the map data and Meshtastic licenses.
