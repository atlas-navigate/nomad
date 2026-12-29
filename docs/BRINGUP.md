# First power-on

This firmware has only been tested on a PC. This list brings up the real hardware **one part at a time**. Do the steps in order, and go on only when a step shows what it should.

**USB power only. The battery stays unplugged for every step.** The battery is not safe to fit yet.

You need: a USB-C cable that carries data, a multimeter, and a computer with Python. A USB power meter helps.

## Read this first

- Unplug USB before you connect or disconnect any wire.
- Before you solder, do checks 1 to 4 on sheet 3 of the [wiring drawings](../hardware/NOMAD_schematic.pdf). Do checks 8 to 10 when all the wires are on. Sheet 2 shows where each wire goes.
- Stop and unplug if anything gets hot or smells.
- The Heltec must never transmit without its antenna.
- Watch the serial port in every step: `pio device monitor -b 115200` in the `firmware` folder. Use the USB-C port marked **USB TO UART**.
- NOMAD prints a report when it starts, then one line every 10 seconds. It never prints passwords, keys, positions or messages.

Keep notes: the date, the step, and the serial lines. Only output from the real board counts as "tested on the board".

## 1. The bare board

Nothing is connected but USB. No card, no GPS, no Heltec, no battery.

1. `pip install esptool`, then `esptool chip-id`. Note the chip revision.
2. Load the matching file. This replaces what is on the board:

   | Revision | File |
   |---|---|
   | 3.1 or newer | `firmware/ready-to-load/nomad_waveshare_p4_43.bin` |
   | 1.x | `firmware/ready-to-load/nomad_waveshare_p4_43_old_chip.bin` |

       esptool --chip esp32p4 write-flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43.bin

3. Open the monitor and press reset. Expect something like:

       NOMAD 1.0, chip revision 3.1, built for revision 3 and newer
       memory:  400 KB fast, 28000 KB large
       screen:  ok
       card:    none, or not a NOMAD card
       roads:   none
       map:     none
       compass: not found

   The memory numbers will differ. Note them.

| If | Then |
|---|---|
| `esptool` finds no board | Hold BOOT while you plug in USB. Try another cable |
| It restarts again and again | Wrong file for the chip revision. If it is the right one, keep the text above each restart |
| `large` is 0 | The large memory did not start. Stop here |
| Text is right but the screen is dark | Keep the serial text. The backlight or the panel start-up is wrong |

## 2. Screen, touch and button

1. The home screen shows `--:--` and "Insert the NOMAD card".
2. Tap each tab. It must open the one under your finger, not one beside it or mirrored.
3. Open Messages or Search and type `qp` and `zm`: the corners of the keyboard.
4. Press the lower side button (Action). The map page opens.
5. Settings, Display: change the brightness. Leave it for a minute: the screen turns off. A touch turns it on again and does nothing else.

6. Settings, Display, Colors: try each background and highlight color. Then drag a long page, such as Settings, What do these words mean?. Note whether it follows your finger or lags behind.

If colors are swapped (orange looks blue), note it and go on.

## 3. The mesh wire, before the Heltec is connected

This matters most. NOMAD's wire into the Heltec has no resistor, so it must be let go while the radio is off.

1. The status line must say `mesh: power off, wire GPIO28 let go`.
2. Measure the voltage between header pin 16 (GPIO28) and ground.

| Reading | Meaning |
|---|---|
| Near 0 V, or drifting | Right |
| Steady 3.3 V | **Stop. Do not connect the Heltec.** NOMAD is driving the wire |

3. Press reset while you measure. It must not go to 3.3 V for longer than a blink.

## 4. The map card

1. Write the card as in [MAP_CARD.md](MAP_CARD.md). Unplug USB, put it in, plug in.
2. Expect:

       card:    ok
       roads:   ok, 51700101 junctions, Lower 48 and DC
       map:     ok

3. Open the map, drag it and zoom. Then type a street near you in **Where to?**.
4. Type only two letters, such as `no`. The list may take about a second. The rest must stay responsive.

| If | Then |
|---|---|
| `card: none` | Take it out, put it in, try another card. Then check the image's checksum |
| `card: ok` but `roads: none` | Write the card again |
| The map appears slowly | Note how long. An A1 or A2 card should show it within a second or two |

## 5. GPS

1. **Measure before you connect.** The header also has 5 V, and that can destroy the GPS and NOMAD's data pins. With the GPS still off, plug in USB and measure the end of the wire that goes to the GPS's power pin (header pin 18) against the ground wire (pin 19). Don't let a probe touch two pins at once.

   | Reading | Meaning |
   |---|---|
   | 3.2 to 3.4 V | Right |
   | About 5 V | **Stop.** The wire is on the wrong pin |
   | Below 0 V | **Stop.** Power and ground are swapped |
   | Anything else | Stop, and check the wire and the solder joint |

2. Unplug USB. On the back of the GPS board, cut the two links marked **USB-TX** and **USB-RX**, and screw on its antenna: the thick one, by hand, straight onto the board's gold socket. Then connect the GPS at its row marked **External Serial**: 3V3 to pin 18, GND to pin 19, TX to pin 22 (GPIO30), RX to pin 20 (GPIO29). Don't use its 5V pin. Plug in USB.
3. The status line changes from `gps: silent` to `gps: talking` within 10 seconds.
4. Go outside, or to a window. Within a few minutes: `position ok`, and the clock on the home screen is right.
5. GPS and compass shows the accuracy. Outside it should fall below 10 ft.

If it stays `silent`: unplug USB, check that both links are cut through, and swap the two data wires. Then plug in and measure 3.3 V again, at the module.

6. Settings, GPS and compass: switch **China (BeiDou)** off. The number of satellites drops, and the position comes back within a minute or two. Unplug USB, plug it in again and look: the choice is still there. Then switch it on again.

## 6. Compass

1. **Measure before you connect,** as in step 5: the compass's power wire (header pin 2) against its ground wire (pin 5). It must read 3.2 to 3.4 V. This pin is at the end of the header where the 5 V is.
2. Unplug USB. Connect the compass: 3.3 V, ground, SDA to pin 4, SCL to pin 6. Plug in USB.
3. The report says `compass: ok`. **Touch must still work**, because both share those wires.
4. GPS and compass, "Set up the compass". Follow the steps, then compare with a phone's compass.

## 7. The Heltec on its own

Antenna on. Use the Heltec's own USB-C. It is not connected to NOMAD yet.

1. Load Meshtastic 2.7.20 or newer and set it up as in the README.
2. Read it back: `meshtastic --get lora.tx_power --get serial`. The power must be **22**, never more. Serial must be on, `PROTO`, 115200, pins 44 and 43.

## 8. The Heltec and NOMAD

1. Unplug everything. With the meter, check that the **4.7 kΩ resistor** sits between the Heltec's TX (GPIO43) and pin 31 (GPIO32).
2. Connect ground, then that wire, then Heltec GPIO44 to pin 16 (GPIO28). Leave the mesh switch **off**.
3. Plug in NOMAD. The line must say `mesh: power off, wire GPIO28 let go`.
4. Measure GPIO28 again. **It must not sit at 3.3 V.** Also measure the Heltec's 3.3 V pin: it should be near 0 V. More than about 0.5 V means current is leaking into the unpowered radio: stop and note it.
5. Switch the mesh radio on. "Mesh radio on" appears, and within about 20 seconds:

       mesh: power on, wire GPIO28 attached, radio answers

6. Switch it off. "Mesh radio off" appears at once, the line says `let go`, and GPIO28 drops.
7. Do step 5 and 6 ten times. Then switch it off right after you send a message.

| If | Then |
|---|---|
| `power off` with the switch on | The resistor wire is loose, or on the wrong pin |
| `attached, no answer` | Serial settings on the Heltec (step 7), or the wire to GPIO44 |

## 9. One harmless radio setting

1. Settings, Mesh radio, Short name. Note the old one, and set `TST1`.
2. **Save to the radio.** The radio restarts. Expect: "Saved. NOMAD read the settings back and they match."
3. Check it from outside: unplug NOMAD, connect the Heltec's own USB, and run `meshtastic --info`. The short name is `TST1`, and `tx_power` is still 22.
4. Set the old name back the same way.

If NOMAD says the radio has not come back, follow what it shows. Do not change any other radio setting until this step works.

Then send a message to a second Meshtastic radio, and one back.

## 10. Wi-Fi, Bluetooth and the Scanner

1. The status line shows a version after `wifi chip:`. NOMAD is made for 2.12.11. If it is older, the update is under Settings, Wi-Fi and Bluetooth chip. It is the one step that could leave that chip unusable, so decide it on its own day, and do not switch off during it.
2. Settings, Wi-Fi: join your network. A wrong password must be reported as wrong.
3. Without GPS, the clock takes its time from the internet.
4. Scanner: Wi-Fi networks and Bluetooth devices appear. Leave it: the list is gone.

## 11. Battery reading, still without a battery

1. Home should say **No battery**. The status line shows the voltage NOMAD reads. Note it: with USB only, the board's charger may put a voltage there, and then NOMAD could show a percentage.
   **More than 4400 mV is too high.** Unplug USB, note the number, and don't connect a battery until the cause is known. NOMAD says **Voltage too high** on the screen. Version 1.1.0 only says No battery, so look at the number there. NOMAD can only warn: it can't switch the charger off.
2. If you have a USB power meter, note the current with the screen on, with it off, with the mesh radio on, and while it sends. NOMAD's time-left estimate needs these numbers.

## 12. Routes and directions

1. With a position, ask for a route a few miles away. Note how long it takes.
2. Ask for one across the country. The first turn must appear within seconds, and the rest loads while you use NOMAD.
3. Walk or ride along a short route. A passenger should hold NOMAD, not the driver.
4. During directions, switch the mesh radio off and on. The directions must not stop.
5. Tap **Where to?** and type `main street springfield il`. The list must keep up with your typing: note it if a letter takes longer than about half a second.
6. Hold your finger on the map. A pin and a card appear. Save it as Home, unplug USB, and plug it in again. Home must still be on the map and under Where to?.

## 13. Games

No other parts are needed.

1. Flappy and Snake: they must move evenly, and Flappy must react as soon as the finger comes down.
2. Chess, **Hard**: play five moves. Each answer must come within about two seconds, and the screen must react to touches meanwhile. After each move the serial port prints a line such as `game: 60000 positions in 1500 ms`. Note the first number: on a PC it is about 2 million, and Hard plays better the higher it is.
3. Start directions, then open a game. The next turn must appear over it, and the position must stay up to date.

## 14. Passcode

1. Settings, Passcode: set one. Note how long NOMAD needs after the last digit. It should be well under a second.
2. Let the screen turn off and touch it. The lock screen must appear at once, without a glimpse of the page before.
3. Unplug USB and plug it in again: it must be locked.
4. Type five wrong passcodes, then unplug USB during the wait and plug it in again. The wait must start again.
5. While it is locked, press the side button. Nothing may open.
6. On a NOMAD with nothing worth keeping: **Forgot the passcode?**, and erase. It must start as if new, and the mesh radio must still have its name.

## 15. Sharing between two NOMADs

Needs two complete NOMADs with working mesh radios on the same channel.

1. On both, open People and wait until each shows the other.
2. On the first: Share location, **A friend with a NOMAD**, and pick the second one, for 1 hour. If it says that your radio doesn't have the key yet, leave both on near each other.
3. The second must show the first one's pin on its map within a few minutes, and the first must say **Arrived**.
4. A third Meshtastic radio on the same channel must **not** get this position. To be sure, first set every channel under **Who can see me** to share nothing.
5. **Stop sharing** on the first. The pin must leave the second one's map.
6. **Make a Friends group**, scan the code with the Meshtastic app on another radio, and check that it shows the first NOMAD.

## 16. ATLAS

Later, when ATLAS is within reach: see [LATER.md](LATER.md). Pairing and the Wi-Fi handoff come first, then ATLAS's screen.

The picture decoder has never run. If colors on ATLAS's screen are swapped, change `JPEG_DEC_RGB_ELEMENT_ORDER_BGR` to `..._RGB` in `firmware/src/atlas_screen.h`.

## 17. ATAK

Needs a phone with ATAK on the same Wi-Fi. A TAK Server is optional.

1. The status line says `atak: off`. Note both `free` numbers.
2. Settings, ATAK: switch **ATAK on this Wi-Fi** on. The status line changes to `on this wifi`, and the ATAK phone shows NOMAD's callsign within a minute. NOMAD shows the phone on its map and in People.
3. Write both ways: to everyone, and privately. NOMAD's private message must become **Delivered**. Some Wi-Fi routers do not pass these broadcasts on (often called "AP isolation" or "guest network"): try a phone's hotspot before you look for a fault in NOMAD.
4. Start and cancel an emergency in ATAK, after telling everybody who can see it. NOMAD's screen must light up.
5. TAK Server: connect, and compare the fingerprint. **Time the sign-in:** NOMAD makes its own key, and this has never been measured on the chip. The map must stay usable meanwhile.
6. When the server is connected, note both `free` numbers again. The fast memory must not keep falling.
7. Switch the Wi-Fi router off and on. Both ways must come back by themselves.

## 18. An update over Wi-Fi

Needs a published release with a higher version than the one on NOMAD. The ready-to-load files have the project's key, so they can update themselves.

If NOMAD already has the newest version, go back to an older one first: load the USB file from [release 1.1.0](https://github.com/atlas-navigate/nomad/releases/tag/v1.1.0) as in step 1. This erases what NOMAD saved.

1. The `program:` line at the start says which slot is used. Note it.
2. Settings, Software update: install. The status line must show `wire GPIO... let go` while it writes.
3. After the restart, `program:` shows the other slot and `ON TRIAL`. Do not touch it for a minute. After another restart it says `kept`.
4. Settings, messages, saved places and the map must still be there.
5. **The way back, on purpose:** install once more, and pull the USB plug within the first minute after the restart. When power returns, the old version must start, and Settings, Software update must say that the new one did not start properly.

## 19. Leave it running

Overnight, on USB, with everything connected. In the morning, the seconds in the status line show that it never restarted, and both `free` numbers should be about what they were after the first minute.
