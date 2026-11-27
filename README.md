# APRSPH MeshBot

Experimental standalone MeshCore companion firmware extension for Heltec LoRa 32 V4/V4.3. MeshBot provides optional archived channel history and best-effort encrypted DM packet recovery without a phone or Internet connection during operation.

**v0.3.8 alpha, source preview.** Not production-ready. DM replay is experimental and OFF by default. Do not enable it on a general mesh: encrypted ordinary text and remote CLI share an outer packet type, and the bot cannot distinguish them. Test only on controlled consenting radios with remote CLI permissions disabled. Recovery is not guaranteed; one-byte destination identifiers can collide, duplicates may occur, and zero-hop replay only reaches nearby receivers. Do not rely on this for critical communications. Encrypted DM capture is enabled for registered users; channel archives store decrypted text locally. Inform users and obtain consent for archiving.

## Development history

See [CHANGELOG.md](CHANGELOG.md) for the progression from v0.1, why each revision was made, and an illustrative RF utilization model. See [operations](docs/OPERATIONS.md) for full v0.3.8 details.

## Features

- Favorites automatically receive priority DM registration; other known companions can `JOIN`, subject to policy.
- Optional self-service standard hashtag archives; private archives need explicit authorization.
- Up to ten channel history records per request; named backlog notices and persistent catch-up progress.
- Persistent 64-record shared encrypted packet cache, subscriber settings and archive ACLs.
- Authenticated remote bot CLI, heap/storage diagnostics and local or challenge-based remote clock synchronization.

## New in v0.3.8

Adaptive DM staging, event-driven basic telemetry reachability checks, passive fallback, independent DM inactivity, and smaller replay batches. To use enhanced reachability, enable basic telemetry for MeshBot on your own companion and DM `CHECK`; repeat after the bot restarts. No location or remote CLI permission required. `SUBSCRIBE #hashtag` can enroll you in open mode; approval mode requires retry after approval. Operators can use `bot contacts`, `bot favorite Sofia on`, `bot dm grant Sofia`, and `bot channel Family favorites` after configuring the private channel locally. Names must be exact and unique or use the full public key. Private history access stays restricted. `bot dm presence` shows counters; no periodic polling. Probe traffic is additional to v0.3.7 and actual savings are not measured.

## Quick start for operators

MeshBot is an **APRSPH MESH** project. It runs on a dedicated companion radio. Users continue to use standard MeshCore companions and apps. No shared channel is required for DM registration.

1. Build the firmware below, or use the matching release binary if one is available. Back up the device and verify its hardware, partition layout and boot selection first.
2. Connect to MeshBot using the standard MeshCore app over Bluetooth. Set the name and matching local mesh radio parameters. Advertise the bot and add the relevant companions. Both ends must know each other's contacts.
3. Mark family or trusted companions as Favorites **in the bot's contact list**. They automatically receive priority DM registration. No JOIN is required.
4. Synchronize the clock: on a Mac or Linux terminal run `echo "bot time $(date +%s)"` and immediately paste the generated command into the bot's local CLI. Verify using `bot clock status`.
5. Enter these commands individually in the local CLI:

```text
bot on
bot dm favorites on
bot dm sync
bot dm capture on
bot dm replay off
bot dm policy closed
bot autochannel on
bot history default 5
bot history max 10
bot dm idle 1800
bot dm observe 120
bot dm batch 2
bot idle 3600
bot cooldown 7200
bot names off
set relay off
bot status
bot storage
bot dm users
```

These conservative settings use a one-hour inactivity threshold and two-hour notification cooldown. Both settings accept 10–86400 seconds. A station may be silent while online; inactivity is not proof of being offline. The closed policy prevents new community registrations, but does not remove existing grants. Use `bot dm policy open` for self-service community registration, or `bot dm policy approval` after enrolling an administrator. Inform users and obtain consent before capture or archiving. Leave raw DM replay OFF outside controlled RF trials. Channel recovery works independently of raw replay.

### Remote administration (optional)

From the bot's local Bluetooth CLI, enter `bot dm admin <64-hex-character-public-key>` with the administrator companion's full public key, followed by `bot remote on`. Enable native Remote CLI permission for that same administrator **on the bot's copy of the contact**. Grant this only to trusted administrators, because it also authorizes upstream native commands. Favorites alone do not grant admin privileges.

From the administrator companion's Remote CLI, try `bot status`, `bot memory`, `bot storage`, `bot dm pool` and `bot dm users`. For remote time synchronization, first synchronize the administrator companion with its phone. Send `bot clock sync`, then return the exact challenge command shown in the reply within 120 seconds. Clock changes are forward-only.

In approval mode, an administrator can receive best-effort JOIN notifications and send ordinary DMs `PENDING`, `YES 1` or `NO 1`, using the actual request ID. See the operations guide for the complete command allowlist and security restrictions.

## Quick start for users

Discover MeshBot and add it as a contact. The bot must know your companion as well; ask the operator to add it if necessary. Send the following as **ordinary encrypted direct messages to MeshBot, not Remote CLI commands**. Wait for replies and avoid rapid repeated commands; busy jobs and cooldowns can suppress requests.

| DM to MeshBot | What it does |
| --- | --- |
| `PING` / `HELP` | Test connectivity / show commands |
| `JOIN` | Register or request approval; Favorites are already registered |
| `CHANNELS` | List available standard hashtag archives |
| `SUBSCRIBE #meshcoreph` | Subscribe to a standard hashtag, adding it if eligible and a slot is vacant |
| `STATUS` | See authorized archives and estimated backlog |
| `LAST #meshcoreph 5` | Retrieve up to five recent archived messages |
| `LAST #meshcoreph 10` | Retrieve up to ten, subject to operator limits |
| `CATCHUP #meshcoreph 10` | Retrieve up to ten potentially missed archive records |
| `STOP` | Cancel your active ordinary retrieval job |
| `UNSUBSCRIBE #meshcoreph` | Stop notifications; existing history authorization remains |
| `MAIL` | Check candidate encrypted DM packet count and replay status |
| `LEAVE` | Remove community DM registration; channel permissions are separate |

New hashtag archives start when the bot adds them, not retroactively. Existing standard hashtags need archiving enabled. Private channels require an explicit grant, including custom-key channels named with a hashtag. Dynamic channels have limited slots and active subscription quotas. A backlog notice might say `Possibly missed: #meshcoreph [2]: 3. CATCHUP #meshcoreph`. Use the command shown or the slot if the name is ambiguous. Counts are estimates. Delivery is paced, with at least ten seconds between history transmissions; ten records can take well over a minute, especially with fragmented messages. Repeat CATCHUP to continue a backlog after the prior job finishes.

DM capture is separate from channels. Automatic DM replay is experimental and OFF by default; MAIL reports candidate packets, not confirmed missed messages. Do not request or expect raw replay on a general mesh. See the [controlled RF test instructions](docs/OPERATIONS.md#rf-test-order).

## Firmware downloads and flashing

Check the [v0.3.8 Alpha release](https://github.com/jangelor/meshbot/releases/tag/v0.3.8-alpha) for firmware assets, if available. This source tree does not contain compiled firmware. Only use a binary matching your board and release; alpha binaries are not production-validated.

| Asset (if published) | Use |
| --- | --- |
| `heltec-v4-meshbot-v0.3.8-alpha-merged.bin` | Fresh standalone installation, offset `0x0` |
| `heltec-v4-meshbot-v0.3.8-alpha-app.bin` | Compatible standalone update, offset `0x10000` only after verifying the unchanged layout and boot selection |
| `SHA256SUMS.txt` | Verify the downloaded assets with `shasum -a 256 -c SHA256SUMS.txt` on macOS, or `sha256sum -c SHA256SUMS.txt` on Linux |

Back up the radio before flashing. The merged installer is not a dual-boot installer and is not guaranteed to preserve settings on an incompatible layout. Use esptool for ESP32-S3, selecting your actual USB serial port. Do not erase all flash for an ordinary compatible application update. Example with esptool 4.x on macOS, from the directory containing the downloaded asset:

```sh
ls /dev/cu.usb*
PORT=/dev/cu.usbmodem14101  # replace with actual port
python3 -m esptool --chip esp32s3 --port "$PORT" --baud 460800 write_flash 0x0 heltec-v4-meshbot-v0.3.8-alpha-merged.bin
```

For a verified compatible application-only update, substitute `0x10000 heltec-v4-meshbot-v0.3.8-alpha-app.bin` for the final offset and filename. Close serial monitors before flashing. The release firmware is built for the standalone Heltec V4 companion target. Other board variants are not validated.

## Build from fresh source

Python 3, Git and PlatformIO are required. The source-preparation script clones upstream MeshCore at `81dbae592ffad40b4212bc0b37e82b38da08f4bc` and applies the cumulative standalone patches in a separate directory. Fresh bootstrap uses the stock OLED UI, not the custom Mesh Loader UI. No script flashes the radio automatically.

```sh
python3 -m pip install platformio  # preferably inside a virtual environment
python3 prepare.py --work "$HOME/meshbot-build-v038"
python3 -m platformio run -d "$HOME/meshbot-build-v038/source" -e heltec_v4_companion_radio_ble
python3 -m platformio run -d "$HOME/meshbot-build-v038/source" -e heltec_v4_companion_radio_ble -t mergebin
```

Fresh installation: use the merged binary only after checking board revision, partition layout and backups. Existing compatible standalone installations can use the application-only update described in the operations guide. Not a dual-boot installer.

## Upgrade an existing MeshBot source tree

```sh
python3 upgrade_meshbot.py --source "$HOME/meshbot-v01-work/source"
python3 -m platformio run -d "$HOME/meshbot-v01-work/source" -e heltec_v4_companion_radio_ble
```

Supported previous source releases: v0.1 through v0.3.7. An already upgraded v0.3.8 tree does not need this step. The installer saves affected files and previous firmware binaries, if present, outside the source tree. It does not back up the radio's flash.

## Documentation and tests

- [Operations, commands, limitations and RF validation](docs/OPERATIONS.md)
- [Release notes](RELEASE_NOTES.md)

```sh
python3 tests/test_upgrade.py
c++ -std=c++17 -I tests/stubs tests/test_meshbot.cpp -o /tmp/meshbot-native-test
/tmp/meshbot-native-test
```

Native tests use simulated hardware and do not establish ESP32 linking, flash integrity or real RF recovery. Fresh upstream bootstrap and v0.3.8 hardware testing are pending. This repository contains source patches; any compiled release assets are experimental and require hardware validation.

## Upstream and licensing

Based on [MeshCore](https://github.com/meshcore-dev/MeshCore/tree/81dbae592ffad40b4212bc0b37e82b38da08f4bc), whose README identifies it as MIT-licensed. Preserve upstream copyright and licensing notices when building or redistributing. This source preview does not include the full upstream tree. Confirm the license for the APRSPH-specific additions before public distribution.
