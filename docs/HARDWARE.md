# The hardware

NOMAD's case, GPS, wiring and battery. The battery is 10,000 mAh and lies flat in the back, behind a tray that carries the boards. The GPS board is the SparkFun NEO-F10N, which uses two GPS bands. Its antenna, a Waveshare Q23, screws on top beside the mesh antenna.

**Nobody has built or tested this.** Have someone qualified check the design before you order parts, print it or carry it.

<p align="center"><img src="../renders/nomad_exploded_labelled.png" width="760" alt="Every part of the phone pulled apart and named, from the back shell to the front shell"></p>

| | |
|---|---|
| Size | 140 x 78 x 41.3 mm. The antennas add about 58 mm on top |
| Weight | About 472 g, estimated on a computer |
| Parts | About $207 before shipping and tax: [NOMAD_BOM.csv](../hardware/NOMAD_BOM.csv) |
| Wiring | [NOMAD_schematic.pdf](../hardware/NOMAD_schematic.pdf) |
| Print files | [case/](../case) |

<p align="center"><img src="../renders/nomad_inside_labelled.png" width="560" alt="Inside the phone with the back shell, the battery and the board tray taken off: both antennas on top, the GPS board beside the mesh radio, and the accelerometer and compass board behind it"></p>

## Battery

| | |
|---|---|
| Battery | MakerFocus 10,000 mAh, 3.7 V, with a protection board and a PH2.0 plug: [its page](https://www.makerfocus.com/products/makerfocus-3-7v-lipo-battery-10000mah-lithium-rechargeable-battery-9065115-with-micro-ph2-0-plug-for-raspberry-pi-ups-board), [on Amazon](https://www.amazon.com/Battery-10000mAh-Lithium-Rechargeable-Raspberry/dp/B093WS6C66) |
| Its size | 8.8 x 65 x 112 mm, give or take 2 mm |
| Space in the case | 9.5 x 67 x 117 mm, protection board included, plus 1.6 mm for swelling |
| Screen on | About 12 hours, an estimate |
| Mesh radio only | About 5 days, an estimate |
| Full charge | Could take more than two days, because the screen board's drawing sets charging to about 0.2 A |

- **Measure it before you print.** If it is thicker than 9.5 mm, change the 3D model's battery thickness: the back gets deeper by the same amount.
- MakerFocus gives 0.2C as its standard charge, which works out to 2 A. It has to allow that, because one misprinted digit on the screen board's drawing would make the charging 2 A.
- Its page says the protection cuts off at about 1.8 to 2.1 A. On the bench, run the screen, Wi-Fi and the mesh radio together and check that it doesn't.
- Fit a 45 °C cut-out in its + lead. It lies on the battery, inside the opening low on the left of the tray.
- Check + and - of its plug with a meter before you connect it.
- Tape it flat on the back shell's floor, leads toward the bottom, with thin foam in the gap at each side. Leave the gap in front of it empty, because it needs room to swell.
- In NOMAD's settings, type 10000 under Battery size, so that its time left fits.
- **Don't fit the battery without the cut-out.** Test from USB until then.

<p align="center"><img src="../renders/nomad_battery_labelled.png" width="560" alt="The phone with the back shell off: the battery covers the board tray, below the two antennas"></p>

## GPS

| Part | What to buy |
|---|---|
| Receiver | SparkFun GNSS L1/L5 Breakout, NEO-F10N, SMA (GPS-24114), $41.50 |
| Antenna | [Waveshare Q23](https://www.waveshare.com/gnss-helical-antenna.htm) helical, L1/L2/L5, SMA male, 23 x 56 mm. The page lists four sizes at $15.99 to $17.99: pick **Q23** |
| Lead | Adafruit 851, U.FL to SMA panel jack, 150 mm, $3.95. The same part as the mesh antenna's lead |
| Adapter | Molex 73386-0850, SMA plug to U.FL jack, $6.73 |

The antenna screws on top of the case, at the right. Inside, its lead clips to the adapter on the GPS board.

**Never swap the two antennas or their leads.** The mesh radio's signal could damage the GPS board, and the radio must never send without its own antenna.

Wire the board's row marked External Serial:

| GPS board | Screen board, P1 pin |
|---|---|
| 3V3 | 18 (3.3 V) |
| GND | 19 |
| RX (its input) | 20 |
| TX (its output) | 22 |

**Cut two links before you wire it.** They are on the back of the GPS board, marked USB-TX and USB-RX. SparkFun says to cut them when you connect something other than its own USB socket.

**Test it before you print.** Run the board from 3.3 V with the antenna connected, and get a position outdoors. Waveshare rates the Q23 from 3.3 V. The receiver powers it, and u-blox only promises 0.1 V less than the receiver's own supply, so about 3.2 V. It will probably work, but only the test shows it.

The Q23's amplifier gives 28 dB. The receiver takes up to 25 dB as it leaves the factory and up to 35 dB in its low-gain mode, so NOMAD 1.3.1 switches it to low gain by itself. A Q25 gives 37 dB, which is too much for that setting.

## Motion sensor

The accelerometer and the compass are one chip, the LSM303AGR, on the Adafruit 4413 board. It sits on pegs on the board tray, behind the GPS board, with its parts toward the screen. Calibrate the compass after the case is closed, because the boards and the battery near it affect it. The battery is right behind it, so check the heading with the screen on and with the mesh radio sending.

## Antenna leads

Both are the same part. The mesh antenna's has to be about 150 mm long, because the radio's antenna socket is at its lower end. The GPS antenna's has length to spare: lay the rest in one loose loop. The jacks need at least 15 mm of thread. Adafruit doesn't list the thread length, so measure it.

## Print

- PETG, solid infill, no supports. About 165 g.
- Front shell and back shell: outside face down. Board tray: smooth side down.
- `case/nomad_print_set-plate-1.3mf` and `-plate-2.3mf` hold all the printed parts, for a 256 x 256 mm printer.
- Screws are M3 x 18, with M3 x 6 x 4 brass inserts.
- Measure the screen board, the battery, both antenna jacks and the adapter first, change the 3D model to match, and only then print. `case/nomad_assembly.step` opens in any CAD program.

Strength was only estimated on a computer, for a typical print and a brief push. Each part was meant to hold at least 2 times its load:

| Push | Estimated margin |
|---|---|
| 50 N on the front, above the screen | 7.8 times |
| 12 N on the mesh antenna's tip | 2.9 times |
| 12 N on the GPS antenna's tip | 2.6 times |
| 60 N on the back, over the battery | 3.3 times |

A poor print could break at the antennas just below 12 N. A fall was not estimated: the antennas would take much of it, so take them off before you pack the phone.

## Firmware

Use NOMAD 1.3.1 or newer: [the ready-to-load files](../firmware/ready-to-load) have it. At its first start it finds the GPS board at its factory gain setting, writes the low-gain setting into it once, and restarts it. After that it only checks. The message is u-blox's own published one, but it hasn't been tried on a real board.

## Before you rely on it

- **Test the GPS outdoors** with the mesh radio sending. The two antennas are about 46 mm apart, and nobody has measured how much they disturb each other.
- **Don't fit the battery yet.** It still needs the cut-out and a meter check, as under [Battery](#battery).
- **Wi-Fi:** the mesh radio stands behind the screen board's Wi-Fi antenna. Check the Wi-Fi range on the bench with the boards in place.
- Never plug in the Heltec's own USB-C while a battery is connected. Its battery lead goes in the socket marked Bat, not Sol.
