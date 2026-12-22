# Baseline, before any change (22 December 2026)

Everything here ran on a PC. Nothing has run on the board.

| Check | Result |
|---|---|
| Road compiler, Washington DC (Geofabrik, 21 Dec 2026) | 42,779 junctions, 101,678 roads, 10,185 places, 7.8 MB |
| Routing, 2,000 random routes against an exact search | 0 wrong, 0 unreachable. Worst: 63 card reads to find a route, 165 to unpack it |
| Directions with a simulated GPS, 4 m noise | Arrived, 1 forced reroute, 0 false reroutes |
| Directions, 1 m noise, driving 13 m beside the mapped road | Arrived, 1 forced reroute, 0 false reroutes |
| Radio line, message sealing, compass, Meshtastic protocol | All passed |
| Screens | 12 pictures drawn |
| ATLAS link, 11 situations against ATLAS `ce94387` with the patch | All passed |
| ATLAS's own tests without the patch | 479 passed, 26 failed |
| ATLAS's own tests with the patch | 491 passed, 25 failed. The one that differs (`test_internet_cut_pauses_and_the_download_resumes_with_range`) failed without the patch |
| Firmware `nomad` | Builds, 3 warnings |
| Firmware `nomad_old_chip` | Builds, 2 warnings |

The old `sim/run_all.sh` built `test_guide` but never ran it, and ran 1,000 routes, not the 2,000 in the README. The numbers above come from running them directly.
