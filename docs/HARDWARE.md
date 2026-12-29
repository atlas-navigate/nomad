# The hardware

NOMAD's case, GPS, wiring and battery. The battery is 10,000 mAh and lies flat in the back, behind a tray that carries the boards. The GPS board is the SparkFun NEO-F10N, which uses two GPS bands. Its antenna, a Waveshare Q23, screws straight onto that board through the top of the case.

**Nobody has built or tested this.** Have someone qualified check the design before you order parts, print it or carry it.

<p align="center"><img src="../renders/nomad_exploded_labelled.png" width="760" alt="Every part of the phone pulled apart and named, from the back shell to the front shell"></p>

| | |
|---|---|
| Size | 140 x 78 x 35 mm. The antennas add about 50 mm on top |
| Weight | About 446 g, estimated on a computer |
| Parts | About $193 before shipping and tax: [NOMAD_BOM.csv](../hardware/NOMAD_BOM.csv) |
| Wiring | [NOMAD_schematic.pdf](../hardware/NOMAD_schematic.pdf), three sheets: see [Wiring](#wiring) |
| Print files | [case/](../case) |
| 3D model to change | [case/model/](../case/model) |

<p align="center"><img src="../renders/nomad_inside_labelled.png" width="560" alt="Inside the phone with the back shell, the battery and the board tray taken off: the GPS antenna screwed onto the GPS board, with the mesh radio and the accelerometer and compass board beside and below it"></p>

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
- Fit a 45 °C cut-out in its + lead, before the lead splits. It must be normally closed and rated for at least 3 A (KSD9700 type). It lies on the battery, inside the opening low on the left of the tray.
- Check + and - of its plug with a meter before you connect it: checks 11 to 14 on sheet 3 of the [wiring drawing](../hardware/NOMAD_schematic.pdf).
- Tape it flat on the back shell's floor, leads toward the bottom, with thin foam in the gap at each side. Leave the gap in front of it empty, because it needs room to swell.
- In NOMAD's settings, type 10000 under Battery size, so that its time left fits.
- **Don't fit the battery without the cut-out.** Test from USB until then.

<p align="center"><img src="../renders/nomad_battery_labelled.png" width="560" alt="The phone with the back shell off: the battery covers the board tray, below the two antennas"></p>

## GPS

| Part | What to buy |
|---|---|
| Receiver | SparkFun GNSS L1/L5 Breakout, NEO-F10N, SMA (GPS-24114), $41.50 |
| Antenna | [Waveshare Q23](https://www.waveshare.com/gnss-helical-antenna.htm) helical, L1/L2/L5, SMA male, 23 x 56 mm. The page lists four sizes at $15.99 to $17.99: pick **Q23** |

The antenna screws straight onto the GPS board's own socket, with no adapter and no lead. It goes through a round opening in the top of the case, on the left, and the case holds its sides. Turn it by hand only, and take it off before you open the case.

**Try this before you print:** screw the antenna onto the bare board. Its base is flat, with the nut inside, so it has to tighten fully before it touches the edge of the board. About 0.6 mm should be left between them. If it touches first, the case won't fix that.

**Never swap the two antennas.** The mesh radio's signal could damage the GPS board, and the radio must never send without its own antenna.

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

## Wiring

[NOMAD_schematic.pdf](../hardware/NOMAD_schematic.pdf) has three sheets, and they use the same wire numbers:

1. The schematic, with every pin that is used and every pin beside it that must stay empty.
2. The real boards, with the hole each wire goes in.
3. The wire list, and 14 polarity and wiring checks with the reading each one must give.

<p align="center"><img src="../hardware/NOMAD_wiring.png" width="900" alt="The phone opened like a book: the back of the screen board on the left, the GPS, compass and mesh radio boards on the right, and 19 numbered wires between them, with close-ups of both battery sockets and the three-pin mesh switch"></p>

**The mesh switch has three pins.** Battery + goes to the middle pin, the top pin goes to the mesh radio, and the bottom pin stays empty. Lever up is on.

**Battery sockets.** Go by the + and - printed on the boards, not by the colors of a ready-made lead.

| Socket | + | - |
|---|---|---|
| BAT on the screen board (MX1.25) | The contact nearer the 40-pin header | The contact nearer the USB sockets |
| Bat on the Heltec (SH1.25) | The contact nearer the middle of the board | The contact nearer the board's edge |

- The screen board's drawing shows no protection against a reversed battery. Do checks 11 to 14 on sheet 3 before you connect one.
- Two sockets look like the right ones and are not: RTC on the screen board, and Sol on the Heltec.
- Pins 1 and 3 of the 40-pin header carry 5 V, right beside the 3.3 V of pin 2. No wire goes there.

The pins come from the makers' own files: Waveshare's [schematic](https://files.waveshare.com/wiki/ESP32-P4-WIFI6-Touch-LCD-4.3/ESP32-P4-WIFI6-Touch-LCD-4.3-schematic.pdf) and [pin table](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-4.3), Heltec's [datasheet](https://resource.heltec.cn/download/WiFi_LoRa_32_V4/datasheet/WiFi_LoRa_32_V4.2.0.pdf) with its pin map and board photo and its V4.2 and V4.3 schematics, and SparkFun's and Adafruit's board files. That the switch's middle pin is the common one comes from [a seller's page](https://protosupplies.com/product/miniature-slide-switch/), so check 1 tests it. If a name printed on your board differs from the drawing, the board wins.

## Motion sensor

The accelerometer and the compass are one chip, the LSM303AGR, on the Adafruit 4413 board. It sits on pegs on the board tray, below the GPS board and left of the mesh radio, with its parts toward the screen. Calibrate the compass after the case is closed, because the boards and the battery near it affect it. The battery is right behind it. Twist each red battery wire together with its black one and keep them away from the board. Check the heading with the screen on and with the mesh radio sending.

## Mesh antenna lead

The short one that comes in Rokland's kit should do, because the jack is only about 40 mm from the radio's antenna socket. The jack needs at least 13 mm of thread. The seller gives no lengths, so measure it. If it's too short, look for one with a longer thread.

## Room for the wiring

| Place | Room |
|---|---|
| Between the screen board and the divider, over the 40-pin pads | 5.1 mm deep |
| Between the divider and the board tray, where the wires run | 6.6 mm deep |
| Empty pocket below the boards, for spare wire and the battery's plug | About 70 x 30 mm, 6.6 mm deep |
| Left of the GPS board, for its four wires | 5.4 mm wide |
| Openings in the divider | 8 x 50 mm and 8 x 18 mm at the left, 3 x 17 mm at the right |

All 16 wires and the mesh antenna's lead were routed in the 3D model, and none of them runs through a part. That is with no spare length. The pocket is there for the spare: leave about 80 mm on each wire, so that the case can open like a book. 
<p align="center"><img src="../renders/nomad_wiring.png" width="560" alt="The open phone from the front, with the screen and the divider taken off: the wires run to the GPS board, the compass board, the mesh switch and the mesh radio"></p>

## Print

- PETG, solid infill, no supports. About 146 g.
- Front shell and back shell: outside face down. Board tray: smooth side down.
- `case/nomad_print_set-plate-1.3mf` and `-plate-2.3mf` hold all the printed parts, for a 256 x 256 mm printer.
- Screws are M3 x 18, with M3 x 6 x 4 brass inserts.
- Measure the screen board, the battery, the GPS antenna's width and the mesh antenna's jack first, change the 3D model to match, and only then print. `case/nomad_assembly.step` opens in any CAD program.

Strength was only estimated on a computer, for a typical print and a brief push. Each part was meant to hold at least 2 times its load:

| Push | Estimated margin |
|---|---|
| 50 N on the front, above the screen | 5.5 times |
| 12 N on the mesh antenna's tip | 2.2 times |
| 12 N on the GPS antenna's tip | 2.7 times |
| 60 N on the back, over the battery | 3.3 times |

The GPS figure counts on the case alone to hold the antenna, not the GPS board. A poor print could break at the mesh antenna at about 8 N, and at the GPS antenna just below 12 N. A fall was not estimated: the antennas would take much of it, so take them off before you pack the phone.

## Firmware

Use NOMAD 1.3.1 or newer: [the ready-to-load files](../firmware/ready-to-load) have it. At its first start it finds the GPS board at its factory gain setting, writes the low-gain setting into it once, and restarts it. After that it only checks. The message is u-blox's own published one, but it hasn't been tried on a real board.

## Before you rely on it

- **Test the GPS outdoors** with the mesh radio sending. The two antennas are about 38 mm apart, and nobody has measured how much they disturb each other.
- **Don't fit the battery yet.** It still needs the cut-out and a meter check, as under [Battery](#battery).
- **Wi-Fi:** the GPS board and the battery stand behind the screen. Check the Wi-Fi range on the bench with everything in place.
- Never plug in the Heltec's own USB-C while a battery is connected. Its battery lead goes in the socket marked Bat, not Sol.
