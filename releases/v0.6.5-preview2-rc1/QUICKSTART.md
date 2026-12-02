# APRSPH MeshBridge Community Preview 2 RC1

**Invited development test only.** Heltec WiFi LoRa 32 V4 (ESP32-S3), standalone companion firmware. Compiled successfully, but not yet validated on physical hardware. Do not replace a working repeater, room server, or gateway. Do not rely on this for emergency communications.

## What this build is for

- Provision a community gateway with its own approved account and credentials.
- Configure Wi-Fi, selectable radio presets and standard `#philippines` and `#net` channels without Bluetooth or manual device commands.
- Test automatic gateway startup and authenticated regional packet exchange.
- Under coordinated server authorization, test Zero-hop or Regional flood for `#philippines` only.

Regional exchange must remain stopped until APRSPH coordinates testing. Integration with the existing Antipolo/Telegram bridge and `#net` reception reporting are not complete. The presence of `#net` on the device does not mean reports are uploaded. Other channels and direct messages are not bridged. Standard hashtag channels are not private; their keys are publicly derivable.

## 1. Prepare and flash

Use a spare compatible Heltec V4, appropriate antenna, USB data cable, reliable power and a computer with a compatible desktop browser (Chrome or Edge with Web Serial). Check that the selected radio profile and hardware are permitted in your location. Back up any existing firmware, identity and data before flashing.

The supplied `meshbot-v065-preview2-rc1-heltec-v4-merged.bin` is a standalone fresh-install image for flash offset `0x0`. The `-app.bin` file is only for an administrator-approved application update of a verified compatible partition layout (offset `0x10000`); do not use it for a fresh installation. Neither is a dual-boot installer. Verify the SHA-256 checksums before use. The APRSPH setup page configures an already-flashed radio; it does not flash firmware.

Ask APRSPH for assisted flashing if you have not flashed a Heltec before. Experienced operators can use a compatible esptool installation after verifying the board and flash layout. Example with esptool 4.x (replace PORT with the actual serial device; close serial monitors first):

```
python3 -m esptool --chip esp32s3 --port PORT --baud 460800 write_flash 0x0 meshbot-v065-preview2-rc1-heltec-v4-merged.bin
```

On Windows, use the actual COM port and `py` instead of `python3` if appropriate. Do not erase the entire flash unless a deliberate fresh reset has been agreed and a backup exists.

## 2. Provision from the website

1. Sign in using your verified email at https://aprsph.net/meshbridge/login/.
2. Open https://aprsph.net/meshbridge/operator/ and generate a fresh eight-digit setup code. This rotates the gateway key; use only the intended test gateway account/device. Do not provision two devices with the same credentials.
3. Open https://aprsph.net/meshbridge/setup-preview2/ while signed in. Do not use the old `/setup/` link for this build.
4. Connect the flashed device over USB, close other serial tools, and click **Connect USB**. If the handshake fails in maintenance mode, reset the radio and reconnect/retry during the 12-second boot window.
5. Enter the code, Wi-Fi name and password. Select the locally appropriate radio preset (Australia Mid is the current APRSPH community default) or custom parameters. Confirm the radio settings are locally permitted.
6. Click **Save configuration and start gateway**. The device should save its profile, configure the standard channels, and restart in gateway mode. Wi-Fi credentials travel locally over USB; do not share them, your API key, or setup code.
7. Check the operator dashboard for recent check-ins. Reboot normally and verify it reconnects without entering settings again. If a redeemed code cannot be saved, generate a fresh one.

No Bluetooth pairing or manual channel creation is required by the intended setup flow. This workflow still needs live USB validation. Older browsers without Web Serial may require assisted setup; the Preview 1 Python configurator is not a substitute for this new PROFILE2 protocol.

## 3. Coordinate the first RF test

Do not manually arm RF transmission. APRSPH will enable regional exchange and individual permissions for an agreed test window. The initial test verifies a single short `#philippines` message, correct destination, no echo, remote suspension and reboot recovery. Zero-hop reaches nearby radios directly; Regional flood can propagate via repeaters. Neither mode implies guaranteed delivery. Report a failed test rather than repeatedly sending messages.

## 4. Report results

Contact info@aprsph.net with board revision, computer/browser, firmware filename, logical mesh ID, whether USB provisioning succeeded, dashboard check-in and reboot results, and any redacted error messages. Do not share credentials or private message contents.

Community information: https://aprsph.net/meshbridge/ and https://aprsph.net/meshcore/.
