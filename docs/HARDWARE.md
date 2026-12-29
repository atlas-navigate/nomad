# The hardware

NOMAD's case, GPS, wiring and battery. The GPS board is the SparkFun NEO-F10N, which uses two GPS bands. Its antenna is hidden under the flat top.

**Nobody has built or tested this.** Have someone qualified check the design before you order parts, print it or carry it.

<p align="center"><img src="../renders/nomad_exploded_labelled.png" width="760" alt="Every part of the phone pulled apart and named, from the back plate to the front shell"></p>

| | |
|---|---|
| Size | 148.2 x 78 x 28.8 mm, plus the mesh antenna |
| Parts | About $216 before shipping and tax: [NOMAD_BOM.csv](../hardware/NOMAD_BOM.csv) |
| Wiring | [NOMAD_schematic.pdf](../hardware/NOMAD_schematic.pdf) |
| Print files | [case/](../case) |

<p align="center"><img src="../renders/nomad_inside_labelled.png" width="560" alt="Inside the phone with the back plate off: the GPS antenna under the top edge, the GPS board beside the mesh radio, the accelerometer and compass board behind it, and the battery at the bottom"></p>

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

The accelerometer and the compass are one chip, the LSM303AGR, on the Adafruit 4413 board. It sits on pegs on the back plate, behind the GPS board, with its parts toward the screen. Calibrate the compass after the case is closed, because the other boards near it affect it.

## Mesh antenna lead

It has to be about 150 mm long, because the radio's antenna socket is at its lower end. The jack needs at least 15 mm of thread. Adafruit doesn't list the thread length of the lead in the parts list, so measure it.

## Print

- PETG, solid infill, no supports. About 130 g.
- Front shell and back plate: outside face down.
- Screws are M3 x 18, with M3 x 6 x 4 brass inserts.
- Measure the screen board, the GPS antenna and its adapter first, change the 3D model to match, and only then print. `case/nomad_assembly.step` opens in any CAD program.

Strength was only estimated on a computer, for a typical print and a brief push. Each part was meant to hold at least 2 times its load:

| Push | Estimated margin |
|---|---|
| 50 N on the front, over the GPS antenna | 3.7 times |
| 50 N on the back, behind the GPS antenna | 2.4 times |
| 12 N on the mesh antenna's tip | 2.7 times |
| 60 N on the back, over the battery | 2.1 times |

A poor print could fail below the last three loads. A fall was not estimated.

## Firmware

NOMAD's firmware needs no change for this GPS board. Its GPS settings were written for the DAN-F10N, which is from the same u-blox F10 family. They haven't been tried on this board.

## Before you rely on it

- **Test the GPS outdoors** with the mesh radio sending. The two antennas are about 41 mm apart, and nobody has measured how much they disturb each other.
- **Don't fit the battery yet.** The case takes one of about 5000 mAh, up to 9.6 x 58 x 68 mm. It still needs a cell whose maker allows 2 A charging, and a 45 °C cut-out in its + lead.
- **Wi-Fi:** the mesh radio stands behind the screen board's Wi-Fi antenna. Check the Wi-Fi range on the bench with the boards in place.
- Never plug in the Heltec's own USB-C while a battery is connected. Its battery lead goes in the socket marked Bat, not Sol.
