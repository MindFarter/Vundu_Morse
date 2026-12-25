# Changelog

All notable changes to Vundu_Morse are listed here.

## v0.0.4 - 2026-12-25

Has not been tried on real hardware yet. **Update every unit:** v0.0.4 cannot
talk to earlier versions.

### Changed

- Vundu Morse now runs inside Meshtastic, so other units pass messages along.
- Messages are locked twice: by Vundu Morse's own AES-256-GCM, then by
  Meshtastic's public-key encryption.
- Messages can be up to 169 characters.
- The licence is now GPL-3.0, as Meshtastic's is.

### Security

- Meshtastic's position sharing is turned off on every channel at each start.

## v0.0.3 - 2026-12-25

Has not been tried on real hardware yet. **Update every unit:** v0.0.3 cannot
talk to earlier versions.

### Added

- A key pair on every unit (X25519). A message can be read only by the contact it
  is sent to, and only comes from a contact you have added.
- Nearby screen: scan for units, compare a code, and save them as contacts.

### Removed

- The shared key, the Key screen, the microSD card and sending to Everyone.
- MAC addresses inside messages. Which key opens a message says who sent it.

### Changed

- Messages can be up to 214 characters.
- A message that is not for you, or from someone you haven't added, is ignored
  without a warning.

## v0.0.2 - 2026-12-25

Has not been tried on real hardware yet. **Update both units:** v0.0.2 and v0.0.1
cannot read each other's messages. The key carries over.

### Added

- Contacts screen: give each device a nickname, kept against its MAC address, and
  send to one device or to everyone.
- GNSS position, time and the sender's and receiver's MAC addresses, encrypted and
  covered by the authentication tag. The Inbox shows message number, time and
  position.
- A warning when a message's GNSS time is more than two minutes from the
  receiver's.

### Changed

- Messages can be up to 203 characters (was 227), to make room for the above.
- Typing on the Morse screen goes to Compose.

### Fixed

- Pressing G twice without restarting could give the same "new" key again.
- A message is now rejected if its replay record cannot be saved to flash.

### Known limits

- A message the receiver never got can be recorded and delivered later. It is
  only flagged if both units have a GNSS fix.
- Going back to an earlier key makes old messages under it acceptable again.

## v0.0.1 - 2026-12-24

First version. It compiles for the Cardputer Adv, but has not been tried on real
hardware yet.

### Added

- Typed messages of up to 227 characters, encrypted with AES-256-GCM.
- Ciphertext and authentication tag shown as hex, with the Morse dots and dashes
  under every character.
- Encrypted binary sent and received over LoRa with the Cap LoRa-1262.
- Received messages are only shown if the GCM tag is correct.
- Replay protection: a recorded message cannot be played back later, even after
  a restart.
- Random 256-bit key, made on one Cardputer and copied to the other by microSD,
  with a short key check to compare on both screens.
- UK settings: 868.3 MHz, under 25 mW, and a built-in 1% airtime limit.
- Four screens: Compose, Morse, Inbox and Key.
- Checks for the encryption, packets, Morse, replay guard and airtime limit that
  run on a computer (`test/run.sh`).
