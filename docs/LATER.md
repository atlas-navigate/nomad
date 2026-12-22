# To do later

## When ATLAS (the Jetson) is within reach

Nothing has been installed on it. **Ask the owner before connecting or installing anything.**

- [ ] Run a separate test copy of the `nomad-link` branch beside the live ATLAS, without replacing it.
- [ ] Measure with Ray running, and stop if a target is missed:

  | Target | On a PC, 22 December 2026 |
  |---|---|
  | At least 8 pictures per second while scrolling | 30 |
  | Under 250 ms from touch to picture | 109 to 177 ms |
  | Under 700 MB of memory | about 460 MB |
  | Ray no more than 10% slower | not measured |

- [ ] See whether ATLAS's map page (WebGL) runs on the GPU or in software. `atlas-nomad-view.service` has `PrivateDevices=yes`, which blocks the GPU: change that for the test.
- [ ] Try a long press on a real ATLAS page.
- [ ] Install through ATLAS's own installer, then check that it works with the internet unplugged.
- [ ] Compare 200 city-to-city routes with ATLAS's own routing, and explain every difference over 10%. (Valhalla, a free router, could do this on the PC instead.)
- [ ] If the targets are missed: show the numbers and ask. The fallback is NOMAD's own screens for Home, Ray, Messages and Alerts.

## When the board is here

Follow `docs/BRINGUP.md`.
