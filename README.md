# APRSPH MeshBot

Experimental standalone MeshCore companion firmware extension for Heltec LoRa 32 V4/V4.3. MeshBot provides optional archived channel history and best-effort encrypted DM packet recovery without a phone or Internet connection during operation.

**v0.3.6 alpha, source preview.** Not production-ready. DM replay is experimental and OFF by default. Do not enable it on a general mesh: encrypted ordinary text and remote CLI share an outer packet type, and the bot cannot distinguish them. Test only on controlled consenting radios with remote CLI permissions disabled. Recovery is not guaranteed; one-byte destination identifiers can collide, duplicates may occur, and zero-hop replay only reaches nearby receivers. Do not rely on this for critical communications. Encrypted DM capture is enabled for registered users; channel archives store decrypted text locally. Inform users and obtain consent for archiving.

## Features

- Favorites automatically receive priority DM registration; other known companions can `JOIN`, subject to policy.
- Optional self-service standard hashtag archives; private archives need explicit authorization.
- Up to ten channel history records per request; named backlog notices and persistent catch-up progress.
- Persistent 64-record shared encrypted packet cache, subscriber settings and archive ACLs.
- Authenticated remote bot CLI, heap/storage diagnostics and local or challenge-based remote clock synchronization.

## Build from fresh source

Python 3, Git and PlatformIO are required. The source-preparation script clones upstream MeshCore at `81dbae592ffad40b4212bc0b37e82b38da08f4bc` and applies the cumulative standalone patches in a separate directory. Fresh bootstrap uses the stock OLED UI, not the custom Mesh Loader UI. No script flashes the radio automatically.

```sh
python3 -m pip install platformio  # preferably inside a virtual environment
python3 prepare.py --work "$HOME/meshbot-build-v036"
python3 -m platformio run -d "$HOME/meshbot-build-v036/source" -e heltec_v4_companion_radio_ble
python3 -m platformio run -d "$HOME/meshbot-build-v036/source" -e heltec_v4_companion_radio_ble -t mergebin
```

Fresh installation: use the merged binary only after checking board revision, partition layout and backups. Existing compatible standalone installations can use the application-only update described in the operations guide. Not a dual-boot installer.

## Upgrade an existing MeshBot source tree

```sh
python3 upgrade_meshbot.py --source "$HOME/meshbot-v01-work/source"
python3 -m platformio run -d "$HOME/meshbot-v01-work/source" -e heltec_v4_companion_radio_ble
```

Supported previous source releases: v0.1 through v0.3.5. An already upgraded v0.3.6 tree does not need this step. The installer saves affected files and previous firmware binaries, if present, outside the source tree. It does not back up the radio's flash.

## Documentation and tests

- [Operations, commands, limitations and RF validation](docs/OPERATIONS.md)
- [Release notes](RELEASE_NOTES.md)

```sh
python3 tests/test_upgrade.py
c++ -std=c++17 -I tests/stubs tests/test_meshbot.cpp -o /tmp/meshbot-native-test
/tmp/meshbot-native-test
```

Native tests use simulated hardware and do not establish ESP32 linking, flash integrity or real RF recovery. Fresh upstream bootstrap and v0.3.6 hardware testing are pending. This repository contains source patches only, not a validated binary.

## Upstream and licensing

Based on [MeshCore](https://github.com/meshcore-dev/MeshCore/tree/81dbae592ffad40b4212bc0b37e82b38da08f4bc), whose README identifies it as MIT-licensed. Preserve upstream copyright and licensing notices when building or redistributing. This source preview does not include the full upstream tree. Confirm the license for the APRSPH-specific additions before public distribution.
