# The hardware

NOMAD's case, GPS, wiring and battery. The battery is 10,000 mAh and lies flat in the back, behind a tray that carries the boards. The GPS board is the SparkFun NEO-F10N, which uses two GPS bands. Its antenna is hidden under the flat top.

**Nobody has built or tested this.** Have someone qualified check the design before you order parts, print it or carry it.

<p align="center"><img src="../renders/nomad_exploded_labelled.png" width="760" alt="Every part of the phone pulled apart and named, from the back shell to the front shell"></p>

| | |
|---|---|
| Size | 148.2 x 78 x 43.8 mm, plus the mesh antenna |
| Weight | About 506 g, estimated on a computer |
| Parts | About $218 before shipping and tax: [NOMAD_BOM.csv](../hardware/NOMAD_BOM.csv) |
| Wiring | [NOMAD_schematic.pdf](../hardware/NOMAD_schematic.pdf) |
| Print files | [case/](../case) |

<p align="center"><img src="../renders/nomad_inside_labelled.png" width="560" alt="Inside the phone with the back shell, the battery and the board tray taken off: the GPS antenna under the top edge, the GPS board beside the mesh radio, and the accelerometer and compass board behind it"></p>

## Battery

| | |
|---|---|
| Size to buy | 1260110: 12 x 60 x 110 mm, 3.7 V, 10,000 mAh, with a protection board |
| Largest that fits | 12 x 64 x 115 mm, protection board included |
| Screen on | About 12 hours, an estimate |
| Mesh radio only | About 5 days, an estimate |
| Full charge | Could take more than two days, because the screen board's drawing sets charging to about 0.2 A |

- Buy a cell whose own data sheet allows 2 A charging. One misprinted digit on that drawing would make the charging 2 A.
- Fit a 45 °C cut-out in its + lead. It lies on the cell, inside the opening low on the left of the tray.
- Tape the cell flat on the back shell's floor, leads toward the bottom. Leave the 1.6 mm gap in front of it empty, because the cell needs room to swell.
- In NOMAD's settings, type 10000 under Battery size, so that its time left fits.
- Measure the cell before you print, and change the 3D model to match.
- **Don't fit a battery until you have both the right cell and the cut-out.** Test from USB until then.

<p align="center"><img src="../renders/nomad_battery_labelled.png" width="560" alt="The phone with the back shell off: the battery covers the board tray, below the GPS antenna"></p>

## GPS

| Part | What to buy |
|---|---|
| Receiver | SparkFun GNSS L1/L5 Breakout, NEO-F10N, SMA (GPS-24114), $41.50 |
| Antenna | Taoglas AGVLB.25A.07.0060A, 25 x 25 x 12 mm, $30.77. Get the **25A**. The 25B is 35 mm wide, so it doesn't fit |
| Adapter | Molex 73386-0850, SMA plug to U.FL jack, $6.73 |

Wire the board's row marked External Serial:

| GPS board | Screen board, P1 pin |
|---|---|
| 3V3 | 18 (3.3 V) |
| GND | 19 |
| RX (its input) | 20 |
| TX (its output) | 22 |

**Cut two links before you wire it.** They are on the back of the GPS board, marked USB-TX and USB-RX. SparkFun says to cut them when you connect something other than its own USB socket.

**Test it first.** Run the board from 3.3 V with the antenna connected, and get a position outdoors before you print.

The receiver powers the antenna. Taoglas gives the antenna's amplifier 11 to 13 dB of gain and 10 mA, and u-blox's data sheet lists 15 dB and 50 mA for the receiver's default setting, so that setting suits it.

Taoglas tuned the antenna on a 70 x 70 mm metal plate. There is none in this phone, so expect a weaker signal than its data sheet shows.

Hold the phone upright or tilted for the best view of the sky. Flat on a table, the antenna looks sideways.

## Motion sensor

The accelerometer and the compass are one chip, the LSM303AGR, on the Adafruit 4413 board. It sits on pegs on the board tray, behind the GPS board, with its parts toward the screen. Calibrate the compass after the case is closed, because the boards and the battery near it affect it. The battery is right behind it, so check the heading with the screen on and with the mesh radio sending.

## Mesh antenna lead

It has to be about 150 mm long, because the radio's antenna socket is at its lower end. The jack needs at least 15 mm of thread. Adafruit doesn't list the thread length of the lead in the parts list, so measure it.

## Print

- PETG, solid infill, no supports. About 180 g.
- Front shell and back shell: outside face down. Board tray: smooth side down.
- `case/nomad_print_set-plate-1.3mf` and `-plate-2.3mf` hold all the printed parts, for a 256 x 256 mm printer.
- Screws are M3 x 18, with M3 x 6 x 4 brass inserts.
- Measure the screen board, the battery, the GPS antenna and its adapter first, change the 3D model to match, and only then print. `case/nomad_assembly.step` opens in any CAD program.

Strength was only estimated on a computer, for a typical print and a brief push. Each part was meant to hold at least 2 times its load:

| Push | Estimated margin |
|---|---|
| 50 N on the front, over the GPS antenna | 3.7 times |
| 50 N on the back, behind the GPS antenna | 12 times |
| 12 N on the mesh antenna's tip | 2.7 times |
| 60 N on the back, over the battery | 2.9 times |

A poor print could fail just below the last two loads. A fall was not estimated, and the heavy battery makes a fall harder on the case.

## Firmware

NOMAD's firmware needs no change for this GPS board. Its GPS settings were written for the DAN-F10N, which is from the same u-blox F10 family. They haven't been tried on this board.

## Before you rely on it

- **Test the GPS outdoors** with the mesh radio sending. The two antennas are about 41 mm apart, and nobody has measured how much they disturb each other.
- **Don't fit the battery yet.** It still needs the right cell and the cut-out, as under [Battery](#battery).
- **Wi-Fi:** the mesh radio stands behind the screen board's Wi-Fi antenna. Check the Wi-Fi range on the bench with the boards in place.
- Never plug in the Heltec's own USB-C while a battery is connected. Its battery lead goes in the socket marked Bat, not Sol.
