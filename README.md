# NOMAD

A slim handheld for maps, turn-by-turn directions and Meshtastic messages, with no internet, no phone network and no PC. When an [Atlas](https://github.com/atlas-navigate/atlas-control) is near, NOMAD connects to it and shows its screen too. With Wi-Fi, it also works with [ATAK](#atak) teams and [updates itself](#updating-later).

> **Status, December 2026:** the software is complete and tested on a PC. **It has not run on the real board yet.** See [what has been tested](#what-has-been-tested).

<table><tr>
<td align="center"><img src="screens/home.png" width="200" alt="Home screen with the time, battery and unread messages"><br><sub>Home</sub></td>
<td align="center"><img src="screens/nav.png" width="200" alt="Turn-by-turn directions at night"><br><sub>Directions</sub></td>
<td align="center"><img src="screens/messages.png" width="200" alt="List of mesh conversations"><br><sub>Messages</sub></td>
<td align="center"><img src="screens/atlas_messages.png" width="200" alt="Atlas's own Messages page on NOMAD"><br><sub>Atlas's screen on NOMAD</sub></td>
</tr><tr>
<td align="center"><img src="screens/share.png" width="200" alt="List of the people, channels and teams that can see where you are"><br><sub>Share my location</sub></td>
<td align="center"><img src="screens/chess.png" width="200" alt="A game of chess against NOMAD"><br><sub>Chess</sub></td>
<td align="center"><img src="screens/colors.png" width="200" alt="Four backgrounds and six highlight colors to choose from"><br><sub>Your colors</sub></td>
<td align="center"><img src="screens/lock.png" width="200" alt="Lock screen with the time and a keypad"><br><sub>Passcode</sub></td>
</tr></table>

<sub>All pictures are drawn by NOMAD's real screen code on a PC, with made-up people and networks. Map data © <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>.</sub>

- [How to use it](#how-to-use-it): [map and directions](#map-and-directions), [messages](#messages-and-people), [sharing your location](#share-my-location), [Atlas](#atlas), [ATAK](#atak), [Scanner](#scanner), [calculator](#calculator), [games](#games), [settings](#settings), [passcode](#passcode)
- [The hardware](#the-hardware)
- [Deploy it: firmware, radio and map card](#deploy-it)
- [What has been tested](#what-has-been-tested)
- [What is in this folder](#what-is-in-this-folder)

## How to use it

**Getting around**

- The five tabs at the bottom open Home, Map, Messages, People and ATLAS. Home also has the Calculator, Scanner, GPS, Games, Share location and Settings.
- **The lower side button (Action) always goes back to the map**, from anywhere. On the map it moves back to where you are.
- The bar at the top shows the time, GPS accuracy, mesh radio, Atlas or Wi-Fi, and battery.
- The screen turns off by itself, but not during directions. Touch it to wake it: that first touch does nothing else. With a [passcode](#passcode), NOMAD also locks.
- The slide switch turns the mesh radio on and off. Everything else keeps working without it.

### Map and directions

<table><tr>
<td align="center"><img src="screens/map.png" width="200" alt="Map at night with two people on it"><br><sub>Map, night colors</sub></td>
<td align="center"><img src="screens/search.png" width="200" alt="Search results for highland"><br><sub>Where to?</sub></td>
<td align="center"><img src="screens/place.png" width="200" alt="A place on the map with the buttons Directions and Save"><br><sub>A place</sub></td>
<td align="center"><img src="screens/steps.png" width="200" alt="List of the next turns"><br><sub>The next turns</sub></td>
</tr></table>

1. Tap **Where to?** and type where you want to go. The nearest and most important matches come first.
2. Tap a result to see it on the map, then **Directions**. Or tap **Go** on the keyboard to start directions to the first one at once. You can also hold your finger on the map to pick that spot.
3. Follow the arrow at the top. Tap it to see the list of turns. NOMAD finds a new way by itself if you leave the route.
4. Tap **End** to stop.

You can type a place the way you would say it:

| Type | For example |
|---|---|
| A town, street or place | `Seattle`, `Wisconsin Avenue`, `Starbucks` |
| With its town, its state or both | `main st springfield il`, `Portland, Maine` |
| Short forms | `sunset blvd los angeles`, `k st nw washington dc`, `mt vernon ny` |
| An address | `1600 pennsylvania ave nw washington dc`, `31-10 thomson ave long island city` |
| Coordinates | `38.8977, -77.0365` |

**House numbers need a map card made with version 1.3.0 or later.** Where the National Address Database knows a house, NOMAD goes to its real place. Elsewhere the Census Bureau only says which numbers a block has, so NOMAD works out where on the block yours should be: usually the right part of the street, not always the right door. If the number is not on the card, NOMAD shows the street and says so. Of 55,002 real addresses, NOMAD found 95% with their number, half of them within 2 meters and 1.7% more than 1 km off. It is weaker in some states, such as Georgia and Louisiana (70%) and Idaho (75%). New housing developments are the most likely to be missing. The search does not correct spelling, and places that OpenStreetMap only has as a building or an area, such as some malls and hospitals, are not in it.

#### Saved places

<table><tr>
<td align="center"><img src="screens/map_places.png" width="200" alt="Map with Home, Work and two other saved places"><br><sub>On the map</sub></td>
<td align="center"><img src="screens/place_save.png" width="200" alt="Choosing Home, Work or a name of your own"><br><sub>Saving a place</sub></td>
<td align="center"><img src="screens/places.png" width="200" alt="List of saved places with distances"><br><sub>The list</sub></td>
</tr></table>

- Tap a search result or hold your finger on the map, then tap **Save**: as **Home**, as **Work**, or with a name of your own.
- Saved places are on the map in yellow. Tap one for directions, or tap **Change** to rename or delete it.
- **Where to?** shows Home, Work and **Saved places** before you type. Typing part of a name finds it too.
- **Saved places** also has **Save where I am now**, for example for a parked car.

NOMAD keeps up to 200 places, also through updates. They never leave it.

Drag to move the map, use **+** and **−** to zoom, and the round target button to come back to yourself. People from your mesh who share their position are on the map in green. Day and night map colors are under Settings, Display.

Directions need a GPS position, so start outside. Searching and saving work without one. The card covers the lower 48 states and Washington, D.C.

### Messages and People

<table><tr>
<td align="center"><img src="screens/chat.png" width="200" alt="A conversation with the keyboard open"><br><sub>A conversation</sub></td>
<td align="center"><img src="screens/people.png" width="200" alt="People heard on the mesh with distance"><br><sub>People</sub></td>
</tr></table>

- **Messages** has the channels, which everyone on them can read, and your private conversations. Type and tap **Send**. "Delivered" means the other radio confirmed it.
- **People** lists everyone your radio has heard: how long ago, over how many hops, and how far away. Tap someone to write to them.
- **Go to** at the top of a conversation starts directions to that person, if they share their position.

The keyboard's **123** key has numbers, and **#+=** has more signs.

### Share my location

<table><tr>
<td align="center"><img src="screens/share.png" width="200" alt="List of the people, channels and teams that can see where you are"><br><sub>Who can see me</sub></td>
<td align="center"><img src="screens/share_until.png" width="200" alt="For 1 hour, until midnight, until I stop it, or stop sharing"><br><sub>For how long</sub></td>
<td align="center"><img src="screens/map_friend.png" width="200" alt="A friend who shares their position, on the map"><br><sub>A friend (BASE) on the map</sub></td>
</tr></table>

**Share location** on Home shows everybody who can see where you are: people, channels and ATAK. **Stop sharing with everyone** ends all of it at once. There are two ways to share with chosen people only:

- **A friend with a NOMAD:** pick the person, and for how long: 1 hour, until midnight, or until you stop it. Up to eight people. Each message is locked with that person's own key, so nobody else can read it. If your radio doesn't have the key yet, NOMAD sends nothing and says so.
- **Friends with any other Meshtastic radio:** tap **Make a Friends group**. NOMAD makes a private channel with a new key and shows a code that your friends scan with the Meshtastic app. Everyone in the group sees you.

A friend gets your position every 15 minutes, and sooner when you move, but at most every 2 minutes. When you stop, their NOMAD removes your pin.

- **A private friend does not switch your channels off.** The list warns you in orange when a channel that strangers can read still shows where you are. Tap it to change that.
- Others can always see *that* your radio sends something to a friend's radio, but not what.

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

This needs an Atlas with [NOMAD support](atlas/README.md), which came with [release 0.1.4](https://github.com/atlas-navigate/atlas-control/releases/tag/v0.1.4). It has not been tried on a real Atlas yet.

### ATAK

<table><tr>
<td align="center"><img src="screens/atak_map.png" width="200" alt="Map with ATAK people in their team colors"><br><sub>Their people on your map</sub></td>
<td align="center"><img src="screens/atak_people.png" width="200" alt="People list with TAK marks and one emergency"><br><sub>People</sub></td>
<td align="center"><img src="screens/atak_chat.png" width="200" alt="Private conversation with somebody on ATAK"><br><sub>A conversation</sub></td>
<td align="center"><img src="screens/atak_connected.png" width="200" alt="ATAK settings page"><br><sub>Settings, ATAK</sub></td>
</tr></table>

NOMAD can join a team that uses ATAK, the Team Awareness Kit. You see each other on the map in your team colors and write to each other, and an emergency alert from ATAK lights NOMAD's screen. It is off until you switch it on under **Settings, ATAK**. There are two ways, and you can use both:

- **TAK Server:** tap **Connect to a TAK Server** and type its address, your user name and your password. The password is used once and not saved: NOMAD gets its own certificate, and the connection is always encrypted. If NOMAD can't check the server by itself, it shows the server's fingerprint and asks **before** it sends the password. Compare it with what the server's owner tells you.
- **ATAK on this Wi-Fi:** finds ATAK phones on the same Wi-Fi without a server. This way has no encryption of its own: **everyone on that Wi-Fi can see your name, position and messages.**

Set your callsign, team color and role on the same page. With **Share my position** off, others see your name but not where you are.

- What you write to somebody marked **TAK** never goes over the mesh radio, and mesh messages never go to ATAK.
- The server must hand out certificates itself (enrollment, ports 8446 and 8089). One that only gives you a data package file does not work.
- ATAK's markers, routes, drawings, files and video are not shown.

It has not been tried with a real ATAK phone yet.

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

### Games

<table><tr>
<td align="center"><img src="screens/games.png" width="200" alt="Chess, checkers, Snake and Flappy"><br><sub>Games</sub></td>
<td align="center"><img src="screens/games_setup.png" width="200" alt="Choosing the level and the color"><br><sub>Four levels</sub></td>
<td align="center"><img src="screens/chess.png" width="200" alt="A game of chess against NOMAD"><br><sub>Chess</sub></td>
<td align="center"><img src="screens/checkers.png" width="200" alt="A game of checkers against NOMAD"><br><sub>Checkers</sub></td>
</tr><tr>
<td align="center"><img src="screens/snake.png" width="200" alt="The snake on its way to the next dot"><br><sub>Snake</sub></td>
<td align="center"><img src="screens/flappy.png" width="200" alt="A bird between two pillars"><br><sub>Flappy</sub></td>
</tr></table>

- **Chess and checkers** have the full rules. Play against NOMAD, or against a friend on the same screen. Before each game you choose how good NOMAD is: **Very easy**, **Easy**, **Medium** or **Hard**. Touch a piece, and dots show where it can go. **Take back** undoes your last move.
- **Checkers** has the American rules: who can jump must jump.
- **Snake:** swipe to steer. **Flappy:** touch to fly. NOMAD keeps your best scores.

Directions go on during a game: the next turn appears over it, and the side button goes to the map. An unfinished game of chess or checkers waits for you until NOMAD is switched off.

### Settings

<table><tr>
<td align="center"><img src="screens/settings.png" width="200" alt="Settings list"><br><sub>Settings</sub></td>
<td align="center"><img src="screens/wifi.png" width="200" alt="Wi-Fi networks nearby"><br><sub>Wi-Fi</sub></td>
<td align="center"><img src="screens/radio.png" width="200" alt="Mesh radio settings"><br><sub>Mesh radio</sub></td>
<td align="center"><img src="screens/radio_saved.png" width="200" alt="Radio settings saved and checked"><br><sub>Saved and checked</sub></td>
</tr><tr>
<td align="center"><img src="screens/gps_settings.png" width="200" alt="GPS settings: how you move and which satellites to use"><br><sub>GPS</sub></td>
<td align="center"><img src="screens/advanced.png" width="200" alt="All radio settings, by subject"><br><sub>All mesh settings</sub></td>
<td align="center"><img src="screens/words.png" width="200" alt="List that explains words such as channel and callsign"><br><sub>What words mean</sub></td>
<td align="center"><img src="screens/colors.png" width="200" alt="Four backgrounds and six highlight colors to choose from"><br><sub>Colors</sub></td>
</tr></table>

- **Wi-Fi:** join any 2.4 GHz network with a password or without. NOMAD works without Wi-Fi.
- **Mesh radio:** your name, region, channels, and how many hops a message may take. Tap **Save to the radio**: the radio restarts, and NOMAD reads everything back to check it. Every radio on your mesh needs the same region, speed and channel key.
- **Mesh radio, All settings:** how often your position goes out and what goes with it, and everything else. 149 of the radio's 201 settings can be changed, each with a plain name and an explanation. The other 52 are locked, with the reason next to them: they would cut the radio off, need extra current that nobody has measured yet, need a ham license, or are the radio's identity. NOMAD also shows Meshtastic's own name for each setting, so that guides on the internet still help.
- **GPS and compass:** how you move (walking, by car, by boat and so on), the second GPS signal, and which countries' satellites to use.
- **What do these words mean?** explains hop, channel, dBm, MQTT and others.
- **Display, Colors:** four backgrounds and six highlight colors.
- **Transmit power stays between 1 and 22 dBm**, because of the mesh switch.
- **Battery:** charge and time left are estimates from the voltage. They get better after the battery has been used from full to nearly empty once. NOMAD also warns when the voltage is too high (above 4.4 V). NOMAD can't switch the charger off, so unplug USB then.
- **Software update** shows the version NOMAD has and installs a newer one: see [Updating later](#updating-later).
- **Reset** erases what NOMAD saved. It does not touch the mesh radio or the map card.

### Passcode

<table><tr>
<td align="center"><img src="screens/lock.png" width="200" alt="Lock screen with the time and a keypad"><br><sub>Locked</sub></td>
<td align="center"><img src="screens/lock_wait.png" width="200" alt="The lock screen after too many wrong tries"><br><sub>After wrong tries</sub></td>
<td align="center"><img src="screens/passcode.png" width="200" alt="Passcode settings"><br><sub>Settings, Passcode</sub></td>
</tr></table>

Set 4 to 8 digits under **Settings, Passcode**. NOMAD then locks when it starts and when the screen turns off: at once, or after 1, 5 or 15 minutes. It stays open during directions, because the screen stays on. The lock screen shows how many new messages there are, but not what they say.

After five wrong tries you have to wait: 30 seconds, then 1, 5 and 15 minutes. Switching NOMAD off and on doesn't shorten that.

**If you forget it,** the only way in is **Forgot the passcode?** on the lock screen. It asks twice and then erases what NOMAD saved: settings, messages and places.

> **What a passcode can't do:** it keeps out people who pick NOMAD up. It does not stop somebody who opens it and reads its memory with a computer, because that memory is not encrypted. The mesh radio inside is a device of its own: it keeps its name, channels and keys, also after NOMAD was erased. The map card is not locked either.

## The hardware

<table><tr>
<td align="center"><img src="renders/nomad_front.png" width="250" alt="The phone from the front, with the mesh antenna and the thicker GPS antenna on top"><br><sub>Front</sub></td>
<td align="center"><img src="renders/nomad_inside_labelled.png" width="380" alt="Inside the phone with the back, the battery and the board tray off, and every part named"><br><sub>Inside, from the back</sub></td>
</tr></table>

A printed case of 140 x 78 x 35 mm holds a 10,000 mAh battery, the screen board, a Heltec V4 mesh radio, a SparkFun NEO-F10N GPS board and an accelerometer and compass board. The GPS uses two bands, which helps between tall buildings. Its antenna screws straight onto that board, through the top of the case.

<table><tr>
<td align="center"><img src="renders/nomad_exploded_labelled.png" width="380" alt="Every part of the phone pulled apart and named, from the back shell to the front shell"><br><sub>Every part</sub></td>
<td align="center"><img src="renders/nomad_wiring.png" width="250" alt="The open phone from the front, with the wires running to the GPS board, the compass board, the mesh switch and the mesh radio"><br><sub>The wires inside</sub></td>
</tr></table>

<p align="center"><a href="hardware/NOMAD_schematic.pdf"><img src="hardware/NOMAD_wiring.png" width="900" alt="Wiring drawing: which hole each of the 19 numbered wires goes in on the real boards, with close-ups of both battery sockets and the three-pin mesh switch"></a><br><sub>Where each wire goes. The <a href="hardware/NOMAD_schematic.pdf">PDF</a> also has the schematic and 14 polarity and wiring checks</sub></p>

**Nobody has built it yet.** What to buy, how to wire and print it, and what to check first: [docs/HARDWARE.md](docs/HARDWARE.md).

## Deploy it

This puts the software on a NOMAD, from nothing to a working map. You need:

| | |
|---|---|
| Hardware | The parts in [hardware/NOMAD_BOM.csv](hardware/NOMAD_BOM.csv), wired as in the [wiring drawings](hardware/NOMAD_schematic.pdf), which include the polarity checks. Read [docs/HARDWARE.md](docs/HARDWARE.md) first |
| Map card | A 64 GB microSD card marked A1, and a card reader. The map with its house numbers takes 31.5 GB. A larger card works too |
| Cable | USB-C, one that carries data |
| Computer | Windows, Mac or Linux for the firmware and the card. **Making the map image needs Linux** |
| Programs | [Python 3](https://www.python.org/downloads/), [Git](https://git-scm.com/downloads) and [balenaEtcher](https://etcher.balena.io) |

> **Use USB power, and leave the battery unplugged.** It is not safe to fit yet.
>
> **Is this the first time this hardware is switched on?** Follow [docs/BRINGUP.md](docs/BRINGUP.md) instead. It has the same steps, with a measurement after each one that protects the parts.

### Step 1: Get the files

```bash
git clone https://github.com/atlas-navigate/nomad.git
cd nomad
python3 -m pip install esptool meshtastic
```

On Windows, type `py` where it says `python3`. If Linux refuses with "externally managed environment", run `python3 -m venv .venv && source .venv/bin/activate` first, and use that window for the rest.

### Step 2: Load the firmware

1. Connect the Waveshare board through the USB-C port marked **USB TO UART**.
2. Ask which chip it has:

   ```bash
   python3 -m esptool chip-id
   ```

3. Load the file for that chip revision. Everything NOMAD had saved is erased.

   Revision **3.1 or newer**:

   ```bash
   python3 -m esptool --chip esp32p4 write-flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43.bin
   ```

   Revision **1.x**:

   ```bash
   python3 -m esptool --chip esp32p4 write-flash 0x0 firmware/ready-to-load/nomad_waveshare_p4_43_old_chip.bin
   ```

4. NOMAD restarts and shows its home screen with "Insert the NOMAD card".

| If | Then |
|---|---|
| No port or board is found | Hold the lower side button (BOOT) while you plug in USB, then let go. Try another cable |
| "Permission denied" on Linux | `sudo usermod -aG dialout $USER`, then log out and in |
| More than one port | Add `--port COM5` (Windows), `--port /dev/ttyUSB0` (Linux) or `--port /dev/cu.usbserial-…` (Mac) after `esptool` |
| It restarts again and again | It is probably the file for the other chip revision |

### Step 3: Set up the mesh radio

**Screw the antenna on first.** Connect the Heltec V4 through its own USB-C port.

1. Load Meshtastic 2.7.20 or newer for `heltec-v4` with the [Meshtastic web flasher](https://flasher.meshtastic.org).
2. Send these settings. `US` must be the region you are in:

   ```bash
   meshtastic --set lora.region US --set lora.tx_power 22
   meshtastic --set position.gps_mode NOT_PRESENT --set bluetooth.enabled false --set display.screen_on_secs 10
   meshtastic --set serial.enabled true --set serial.mode PROTO --set serial.baud BAUD_115200 --set serial.rxd 44 --set serial.txd 43
   ```

3. Check them: `meshtastic --get lora.tx_power --get serial`

**Never set `lora.tx_power` above 22.** At full power the Heltec can draw 0.75 A, and NOMAD's mesh switch is rated for 0.5 A.

### Step 4: Get the map image

The image, `nomad-us-map.img`, holds the roads, the search with its house numbers and the drawn map of the lower 48 states and Washington, D.C. It is 31.5 GB, so it is not on GitHub. If somebody gave you the image, put it in a folder `dist` together with its `SHA256SUMS` and go on with step 5.

To make it yourself you need Linux on an ordinary (x86-64) PC, about 170 GB of free disk and 9 GB of free memory. It downloads about 43 GB.

1. Install what it needs (Ubuntu or Debian):

   ```bash
   sudo apt install g++ zlib1g-dev python3 curl unzip
   ```

   On Fedora: `sudo dnf install gcc-c++ zlib-ng-compat-devel python3 curl unzip`

2. Get the map cutting tool:

   ```bash
   mkdir -p work/pmtiles
   curl -L https://github.com/protomaps/go-pmtiles/releases/download/v1.31.2/go-pmtiles_1.31.2_Linux_x86_64.tar.gz | tar xz -C work/pmtiles
   ```

3. Make the image:

   ```bash
   card-tools/build_us_card.sh all
   ```

It downloads the newest data, builds the road network, cuts out the map, collects the house numbers, packs everything, and then tests the result with 2,000 routes. On a small laptop, the building took about an hour and the testing about 25, on top of the downloads. If it stops for any reason, run the same command again: it continues where it was. The result is in `dist/`: the image, its checksum, and `MAP_CONTENTS.md`, which says what is in it.

### Step 5: Write the map card

**This erases the card.**

1. Check the image, in the folder `dist`:

   | | |
   |---|---|
   | Linux | `sha256sum -c SHA256SUMS` |
   | Mac | `shasum -a 256 -c SHA256SUMS` |
   | Windows PowerShell | `Get-FileHash nomad-us-map.img`, and compare it with the line in `SHA256SUMS` |

2. In balenaEtcher choose **Flash from file** and `nomad-us-map.img`, then **Select target** and your card, then **Flash!** Check the size of the target twice.
3. Wait until Etcher has also checked the card.
4. **Your computer now says the card is unreadable and offers to format it. Answer no.** The card has NOMAD's own format.

More help, and a way without Etcher: [docs/MAP_CARD.md](docs/MAP_CARD.md).

### Step 6: Start NOMAD

1. Unplug USB. Put the card in NOMAD, then plug USB in again.
2. To see what NOMAD finds, watch its serial port at 115200, for example with `python3 -m serial.tools.miniterm - 115200`. It should say:

   ```
   card:    ok
   roads:   ok, 51700101 junctions, Lower 48 and DC
   map:     ok
   ```

   Another build of the map has another number of junctions.
3. Go outside until the bar at the top shows the GPS accuracy. The clock sets itself.
4. Slide the mesh switch on. The bar shows **Mesh** in green.
5. Open **Map**, tap **Where to?** and type a street near you.
6. Open Settings, Mesh radio, and give your radio a name.

NOMAD is ready: see [How to use it](#how-to-use-it).

### Step 7: Connect an Atlas (optional)

The Atlas needs release 0.1.4 or newer, and a browser that is added once: [atlas/README.md](atlas/README.md). Then open the **ATLAS** tab on NOMAD and tap **Connect to Atlas**. This has not been tried on a real Atlas yet.

### Updating later

- **NOMAD's software, over Wi-Fi:** join a Wi-Fi network with internet. NOMAD looks for a new release here on GitHub when it connects, then once a day, and shows **Update available** on Home. Tap it, read what is new, and tap **Install**. Nothing installs by itself. Your settings, messages, saved places and the map stay.

  NOMAD only accepts a version that is signed with this project's key and is newer than its own. If the new version does not start properly and run for a minute, the old one comes back by itself. It needs a charger, or a battery with at least 30%, and it does not start during directions.

- **Over USB:** only needed for the first version, or when a NOMAD says under Settings, Software update, that it can't update itself: then it was built without this project's key. The ready-to-load files have the key, but loading them erases the settings and saved places. To keep them, use [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html):

  ```bash
  git pull
  cd firmware
  pio run -e nomad -t upload            # chip revision 3.1 or newer
  pio run -e nomad_old_chip -t upload   # chip revision 1.x
  ```

- **Map:** make a new image and write the card again. Your settings, messages and saved places are not on the card. To use newer data, first move the folders `work/osm` and `work/us` away, because finished steps are not repeated.

### Publishing a new version

For whoever looks after this project. Releases are made and signed on your own PC, and the private key never leaves it.

1. The signing key exists since 25 December 2026. Its public half is in `firmware/core/release_key.h`, and the private half is in `~/nomad-keys/` on the PC of the person who made it with `tools/release.sh key`. **Keep a copy of the key and the passphrase somewhere safe:** without them, no NOMAD can ever be updated over Wi-Fi again.
2. Raise `NOMAD_VERSION` in `firmware/core/update.h`, commit and push.
3. Write what is new in a text file, in a few plain lines. NOMAD shows them.
4. `tools/release.sh try NOTES.txt` tests, builds and signs, and uploads nothing.
5. `tools/release.sh publish NOTES.txt` does the same, uploads a draft, downloads and checks it, and asks before it becomes public.

## What has been tested

As of 29 December 2026, version 1.4.0.

### Tested on a PC

Run `sim/run_all.sh` to repeat these. It runs NOMAD's real code against simulated parts.

| Part | How |
|---|---|
| Routing, full US card | 2,000 random routes, all as fast as an exact search of the whole country. Average 1,967 km and 2,085 card reads; worst 4,792 |
| Routes against another router | 841 routes between cities all over the lower 48, against [Valhalla](https://github.com/valhalla/valhalla) with the same road data. Typical difference in length: 0.2% or less. [Every difference over 10% is explained](docs/ROUTE_CHECK.md) |
| US card image | Every byte read back. A city, the nearest Main Street and a route in each of the 48 states and D.C. 50 places drawn at four zooms, no missing tiles |
| Search, full US card | 98 cities typed with their state, and 37 lines such as `main st springfield il`, each checked by position. Typed letter by letter: 12 card reads per key on average and 92 at most. Version 1.1.1 needed 13 and 80 |
| House numbers | Files made for the test, with corners, numbers that go down, flats and damaged data. The way from the source files to a typed address. On the full US card: 55,002 addresses from OpenStreetMap, 95% found with their number |
| Saved places | Saving, renaming and deleting through the real screens, broken files, a full list |
| Directions | Simulated drives with 4 m of GPS noise and a forced detour. No false reroutes with the car 13 m beside the mapped road |
| Mesh wire protection | Random switching of the radio's power. The wire is let go within 0.4 s, also in the middle of a message |
| Messages and radio settings | Against Meshtastic's official Python library. A locked setting or a power above 22 is never sent |
| Settings in plain words | Every radio setting, section and choice has a plain name and an explanation, and no abbreviation is left unexplained |
| Sharing your location | Two simulated NOMADs and a stranger: only the chosen friend gets the position. Open, fake, repeated and changed messages are refused, as is a friend whose key changed. The messages are also compared with Meshtastic's official library |
| Passcode | Every touch, drag, button and pop-up while locked, and ATLAS's screen. The waits after a restart. The passcode itself is in nothing that NOMAD saves |
| Chess and checkers | The number of possible moves in six chess positions and nine depths of checkers, against published numbers. NOMAD against itself: each level beats the one below it, Hard against Medium with 93% of the points. 36,000 random touches |
| Colors | Text can be read in all 24 combinations |
| Wi-Fi, clock, battery, calculator, compass, Scanner | Simulated networks, discharge curves, sensors and radio packets |
| Message sealing | RFC 8439, and random messages against OpenSSL |
| Link with ATLAS | Against the real ATLAS app: changed Wi-Fi, changed address, an impostor |
| ATLAS's screen on NOMAD | The real ATLAS app, nginx and browser: 29 pictures per second, 109 to 205 ms from touch to picture, back on NOMAD in under 2 s when ATLAS disappears |
| Updates over Wi-Fi | The real release script with a throwaway key, NOMAD's real updater, and a web server that redirects like GitHub. A changed file, another key, an older version, the other chip's file and a broken download are all refused before anything is written |
| ATAK, same Wi-Fi | Two copies of NOMAD's code and a pretend ATAK phone on a network of their own. Messages compared both ways with [takproto](https://github.com/snstac/takproto). 100,000 broken messages under a memory checker |
| ATAK, TAK Server | Two copies of NOMAD's code on [OpenTAKServer](https://github.com/brian7704/OpenTAKServer) 1.8.4: sign-in, positions, messages, receipts, and somebody leaving. Also on a server of our own that plays tricks: another server in its place, a wrong authority, 3,000 people at once, a certificate that runs out. Repeat the first with `python3 sim/test_tak.py work/test/tak_host ots` (needs podman) |
| ATLAS's own tests | The same 7 fail on this PC with and without the patch. Installer and migration tests pass in Ubuntu 24.04 |
| Screens | About 200 pictures, each looked at when it was new or changed. Everything that can be tapped is at least 48 pixels |
| Firmware | Builds for both chip versions |

### Tested on the board

Nothing yet.

### Not tested

- Everything in `firmware/src/`: screen, touch, card reader, GPS, compass, the mesh wire, Wi-Fi, Bluetooth, the JPEG decoder and TLS on the real chip.
- Speed and memory on the real chip, and how long a route takes from a real card.
- Whether a little current leaks into the Heltec while it is off, and what NOMAD draws.
- Battery percentage and time left on a real battery.
- Saved places after a power cut on the real chip, and holding a finger on the real touch screen.
- How smooth the new look and the games are on the real chip, how long NOMAD thinks about a move, and how good Hard is there. The chip is much slower than a PC.
- Sharing between two real NOMADs, and the passcode after a power cut.
- The choice of satellites on the real GPS board.
- An update over Wi-Fi and the way back from a bad one, on the real chip and from the real GitHub.
- A real ATAK phone, and the TAK Server that the US government publishes.
- The update of the Wi-Fi and Bluetooth chip, and drones that use long-range Bluetooth.
- ATLAS's screen on a real Jetson: speed, memory, and its effect on Ray. See [docs/LATER.md](docs/LATER.md).

## What is in this folder

The full guide is the "NOMAD build guide" document. This folder holds the files it refers to.

| Folder | What is in it |
|---|---|
| `case/` | STL files, print set (3MF), the assembly (STEP), and the editable 3D model in `case/model/` |
| `renders/`, `screens/` | Pictures of the phone, and its real screens drawn by the firmware code |
| `hardware/` | Wiring drawings (schematic, positions on the boards, polarity checks: PDF, SVG, PNG) and parts list (CSV) |
| `firmware/core/` | Portable code: routing, directions, map, messages, sharing, passcode, games, ATLAS link, ATAK, updates, screens. Tested on a PC |
| `firmware/src/`, `firmware/lib/` | The part that touches real hardware. It compiles for the ESP32-P4, but **has not run on one yet** |
| `firmware/ready-to-load/` | The compiled firmware for the Waveshare board, one file for each chip version |
| `card-tools/` | Makes the map card. `build_us_card.sh all` builds the whole US from fresh data |
| `dist/` | The finished US map card image, its checksum, contents and license. Not in git: 31.5 GB |
| `docs/` | [The hardware](docs/HARDWARE.md), [first power-on](docs/BRINGUP.md), [writing the map card](docs/MAP_CARD.md), [what is left to do](docs/LATER.md) |
| `atlas/` | Patch for Atlas Control: the link with NOMAD, and ATLAS's own screen on NOMAD |
| `tools/` | Makes, signs and publishes a new version |
| `sim/` | Simulator and tests: `sim/run_all.sh region.osm.pbf [patched-atlas-folder]` |

## Licences of what this uses

Inter font: SIL OFL. Screen start-up code: MIT (ultramcu) and Apache-2.0 (Waveshare). Magnetic north: World Magnetic Model 2025, public domain. GT911 touch driver: Apache-2.0. Map data: OpenStreetMap contributors, ODbL (show the credit in the product).
The Heltec radio runs Meshtastic firmware, GPL-3.0, as a separate device. NOMAD's own code talks to it over a wire. Its list of radio settings (`firmware/core/radio_fields.h`) is made from Meshtastic's definition files, which are GPL-3.0 too: have that checked before you sell NOMAD with closed source.
QR codes: Project Nayuki, MIT. Drone Remote ID: Open Drone ID, Apache-2.0. Bluetooth maker names: Nordic Semiconductor, BSD 3-Clause.
Map card: see `card-tools/LICENSE_MAP_DATA.txt`.
