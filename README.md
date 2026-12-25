# Vundu Morse v0.0.4

Private messages between pocket computers over long-range radio, with every
locked message shown as Morse code. There is no phone, Wi-Fi, account or server.

Vundu Morse runs inside [Meshtastic](https://meshtastic.org) on the M5Stack
Cardputer Adv. Meshtastic moves the packets and lets units pass them on for each
other. Vundu Morse adds its own encryption between people who have checked each
other in person.

> **Status: experimental.** It compiles and its automatic checks pass, but it
> **has not been tested on real hardware**, and nobody independent has reviewed
> its security. Don't rely on it where safety depends on it.

![The Vundu Morse screens](docs/screens.png)

*Drawn on a computer by the firmware's own screen code, with example messages.*

## Contents

- [Features](#features)
- [What you need](#what-you-need)
- [Install](#install)
- [Set up your team](#set-up-your-team)
- [Using it](#using-it)
- [How it works](#how-it-works)
- [Security](#security)
- [Troubleshooting](#troubleshooting)
- [Development](#development)

## Features

- Messages only your chosen contact can read, with GPS position and time inside.
- A code two people compare before they can talk, so nobody can pose as a friend.
- Nicknames for up to 16 contacts, and a scan to find units nearby.
- Other units pass messages along (Meshtastic's mesh).
- Every message shown as hex with Morse dots and dashes under each character.

## What you need

One of each per person:

| Part | Link |
|---|---|
| M5Stack Cardputer Adv | [The Pi Hut](https://thepihut.com/products/m5stack-cardputer-adv) |
| M5Stack Cap LoRa-1262 (868 MHz, with GPS) | [The Pi Hut](https://thepihut.com/products/m5stack-cap-lora-1262-for-cardputer-adv-lora-gnss) |

**Always fit the antenna before switching on.** Running the radio without it can
permanently damage it.

The build is set for the **UK and EU**. For elsewhere, change the region in
`patches/vundu-morse.patch` and check your local radio rules.

## Install

Do this for every Cardputer. All units must run the same Vundu Morse version.

**Download mode:** side switch **OFF**, hold **G0**, plug in the USB cable, then
let go of **G0**.

### Flash a ready-made file

If a release is published, download `Vundu_Morse_v0.0.4.factory.bin` from it and
flash it at address `0x0`, for example:

```sh
esptool.py --chip esp32s3 write_flash 0x0 Vundu_Morse_v0.0.4.factory.bin
```

### Build it yourself

You need git, Python and **PlatformIO 6.2.0 or newer**. The first build downloads
several gigabytes and can take half an hour.

```sh
./build.sh              # build only
./build.sh -t upload    # build and flash
```

`build.sh` downloads Meshtastic at one fixed version into `.meshtastic/`, applies
`patches/`, copies `module/` in and builds. To use a particular PlatformIO, set
`PIO=/path/to/pio`.

## Set up your team

Each Cardputer makes its own secret key the first time it starts. Two people must
**both** add each other. Be together, or on a call where you know their voice.

1. Move to the Vundu Morse screen (arrow keys) and press **Enter**.
2. On **Nearby**, one of you presses **S**. Wait at least ten seconds. If someone
   is missing, press **S** again.
3. Each of you selects the other and presses **Enter**.
4. Compare the two codes. They must be identical. If they are, both press **Y**.
5. On **Contacts**, press **N** to give them a nickname.

**Never skip the comparison.** Scanning is open to anyone; the matching code is
what proves who you added.

## Using it

| Key | What it does |
|---|---|
| **Enter** | Start using Vundu Morse, choose, or send |
| **Esc** | Hand the keys back to Meshtastic's screens |
| **Tab** | Next tab |
| Up and down | Move (hold **Fn** while typing) |

| Tab | What is there |
|---|---|
| **Compose** | Write up to 169 characters to the contact you chose |
| **Morse** | The last message sent or received, locked, as hex and Morse. Amber is the authentication tag |
| **Chat** | The last 20 messages: received on the left, yours on the right. Cleared when switched off |
| **Contacts** | **Enter** choose who to write to, **N** name, **D** twice remove |
| **Nearby** | **S** scan, **Enter** add. Also shows your own unit's name |

The bar at the bottom says what happened, and whether there is a GPS fix.

**Only the Vundu Morse tabs add this encryption.** Meshtastic's own message
screens and phone app do not, and its default channel can be read by anyone.

## How it works

### The layers

```mermaid
flowchart LR
  A[Your text, GPS position and time] -->|Vundu Morse: AES-256-GCM| B[Locked packet]
  B -->|Meshtastic: public-key encryption| C[LoRa radio]
  C --> D[Other units pass it on]
  D --> E[Your contact's unit unlocks both layers]
```

### Keys

- On first start a unit makes an **X25519 key pair**, from the chip's hardware
  random numbers mixed with radio noise. The private half is saved in flash and
  is never sent.
- Scanning sends the **public** half. It is not secret.
- To talk, your unit combines its private key with your contact's public key.
  Theirs does the reverse and gets the same secret. Nobody who only sees the two
  public keys can work it out.
- From that secret come two AES-256 keys, one for each direction
  (SHA-256 of a label, the secret and both public keys).
- The **safety code** you compare is the first 64 bits of a SHA-256 of both
  public keys, shown as `XXXX XXXX XXXX XXXX`. It is the same on both screens
  only if both hold the same two keys, so someone in the middle would show up.

### Packets

A message, before Meshtastic wraps it (at most 210 bytes):

| Part | Size | Secret? | What it is |
|---|---|---|---|
| Type | 1 byte | no | `1` = message |
| Sender ID | 6 bytes | no | First 6 bytes of a hash of the sender's public key |
| Message number | 6 bytes | no | Counts up with every send |
| Time | 4 bytes | yes | GPS time, or 0 with no fix |
| Latitude, longitude | 8 bytes | yes | Degrees × 10,000,000 |
| Text | 1 to 169 bytes | yes | |
| Tag | 16 bytes | no | Fails if anything was changed |

Sender ID plus message number form the 12-byte AES-GCM nonce. A scan (`2`) or
reply (`3`) is the type followed by the 32-byte public key.

Nothing in a message says which contact it is for. The receiving unit tries each
contact's key and sees which one fits.

### Sending

1. Check a contact is chosen and that Meshtastic has their radio key.
2. Save the next message number to flash **first**. A number is never used twice,
   even after a crash. If it can't be saved, nothing is sent.
3. Lock the time, position and text.
4. Give the packet to Meshtastic as a private message (`PRIVATE_APP`) to that
   unit, with its public-key encryption required.

### Receiving

1. Meshtastic removes its own layer. Vundu Morse ignores anything that did not
   come with public-key encryption.
2. Try each contact's key. If none fits, ignore it.
3. Refuse a message number that is not higher than the last one from that
   contact, so a recording can't be played back. The number is saved to flash; if
   that fails, the message is rejected.
4. Show it. If its GPS time differs from yours by more than two minutes, mark it
   **TIME OFF**. It may be a delayed recording.

The message number is what blocks replays. GPS time is only supporting evidence:
GPS can be jammed or faked, and there is none indoors.

### If something is lost

The key pair and message number belong together. If either can't be read from
flash, the unit makes a **new** key, so an old nonce can never be reused. Its
contacts then have to add it again.

### Radio

Meshtastic's `EU_868` region and default `LongFast` setting: 869.4–869.65 MHz,
with a 10% limit on air time, and up to 3 hops through other units.

At each start Vundu Morse turns **position sharing off** on every Meshtastic
channel, so your location travels only inside your private messages.

### Where things are

| File | What it does |
|---|---|
| `module/VunduMorseModule.cpp` | Keys, sending, receiving, scanning; the link to Meshtastic |
| `module/message.cpp` | Key pairs, encryption, packet layout, replay memory |
| `module/storage.cpp` | What is saved in flash |
| `module/contacts.h` | Contacts and nicknames |
| `module/ui.cpp` | The five tabs |
| `module/morse.h` | The Morse table |
| `patches/vundu-morse.patch` | Starts the module inside Meshtastic and sets the region |
| `build.sh` | Fetches Meshtastic and builds |
| `test/` | Checks that run on a computer |

**Floorplan:** download [docs/floorplan.html](docs/floorplan.html) and open it in
a browser for an interactive map of these parts and how a message flows.

## Security

**Protected:** your message, position and time. Only the contact you chose can
read them. Nobody else can change them, fake them, or play back one you have
already received.

**Not hidden or prevented:**

- That you are transmitting, how long the message is, and which units are talking
  to each other. Meshtastic sends addresses in the clear.
- Your unit's name and public keys. Meshtastic announces itself regularly, and
  anyone on the default channel can see a scan.
- Anything, from someone who has your Cardputer. The keys are in ordinary flash
  and could be read over USB, including to open old messages someone recorded.
- A message you never received being recorded and delivered later. It is only
  marked if both units have a GPS fix.
- Jamming. Radio can always be drowned out.

Meshtastic's Bluetooth stays on, so a paired phone can change its settings. Turn
Bluetooth off if you don't use it.

**If a unit is lost,** everyone removes it from their contacts. Change any shared
Meshtastic channel key too.

## Troubleshooting

| You see | What to do |
|---|---|
| `No radio key from them yet` | Meshtastic hasn't swapped keys yet. Wait a minute and send again |
| `Choose who to send to in Contacts` | Select a contact and press **Enter** |
| Nobody appears after **S** | Check antennas and that both units run the same version. Press **S** again |
| `Rejected: old message repeated` | A message already received arrived again |
| `TIME OFF` | The GPS times differ by over two minutes |
| `no GPS` | Go outdoors. The first fix can take a few minutes |
| Messages never arrive | Both people must have added each other |

`Sent` means your unit handed the message to the radio. It is **not** a delivery
receipt.

## Development

```sh
sudo apt install g++ libmbedtls-dev
./test/run.sh
```

The checks cover the key exchange against the published RFC 7748 example, refusal
of any altered packet, contacts, replay protection and what survives a restart.
The controller and screens are only checked by compiling.

To move to a newer Meshtastic, change the commit in `build.sh` and fix whatever
the patch or module no longer matches.

## Credits

- [Meshtastic firmware](https://github.com/meshtastic/firmware), GPL-3.0
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls)
- Screen style inspired by MeshtasticUI

Meshtastic® is a registered trademark of Meshtastic LLC. This project is not
affiliated with or endorsed by them.

## Licence

Copyright (c) 2026 MindFarter.

[GPL-3.0](LICENSE). If you give the firmware to others, give them the source too.
