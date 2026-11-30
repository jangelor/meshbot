# APRSPH MeshBot Community Preview 1

**Community Preview 1 (firmware v0.6.4-dev2).** Obtain the firmware and checksums from the matching GitHub prerelease. This guide is prepared for publication with that release; if the release is not yet available, wait for APRSPH to publish it. The preview has compiled on Heltec V4 but has not yet been validated on physical hardware. It does not exchange messages between meshes. It reports connectivity and a count of locally observed standard `#philippines` channel messages; it does not upload their contents. All internet-originated RF replay is disabled.

## 1. Prepare your equipment

Use a spare Heltec V4/V4.3 with an appropriate antenna, USB data cable, Wi-Fi access and reliable power. V4.3 compatibility is intended but must be verified on the specific revision. Other Wi-Fi-capable MeshCore hardware may be considered upon request. Never overwrite a working repeater, room server or gateway just to test this preview. Back up existing identity and settings before installing firmware. Follow the radio regulations in your location.

## 2. Flash the firmware

Download the matching assets from the [MeshBot Community Preview 1 release](https://github.com/jangelor/meshbot/releases/tag/v0.6.4-preview1) once published:

- `meshbot-v064-preview1-heltec-v4-merged.bin` for a fresh standalone installation.
- `meshbot-v064-preview1-heltec-v4-app.bin` only for a verified compatible standalone application update, with the same partition layout and boot selection.
- `SHA256SUMS.txt` to verify integrity.

The merged firmware targets an ESP32-S3 Heltec V4 with 16 MB flash. V4.3 support is intended but revision-specific validation is still pending. This is not a dual-boot installer. Do not erase all flash or install on a different board. Back up your existing radio identity, settings and flash first. A merged installation writes bootloader, partition table and boot selection data, so it may disrupt an incompatible installation. Close other serial programs and connect the antenna before powering the device.

**Windows (PowerShell):** install Python 3 and use a USB data cable. From the folder containing the downloaded files:

```powershell
Get-FileHash .\meshbot-v064-preview1-heltec-v4-merged.bin -Algorithm SHA256
py -m pip install "esptool>=4,<5" pyserial
py -m serial.tools.list_ports
py -m esptool --chip esp32s3 --port COM3 flash_id
py -m esptool --chip esp32s3 --port COM3 --baud 460800 write_flash 0x0 meshbot-v064-preview1-heltec-v4-merged.bin
```

Replace COM3 with the actual port. Verify the checksum against the release checksum file and check the reported chip and flash size before running the final command. If the board cannot enter its bootloader automatically, follow the board-specific bootloader procedure.

**macOS/Linux:** use Python 3 in an environment with esptool 4.x and pyserial installed. From the download folder:

```sh
shasum -a 256 meshbot-v064-preview1-heltec-v4-merged.bin
python3 -m serial.tools.list_ports
python3 -m esptool --chip esp32s3 --port /dev/cu.usbmodem14101 flash_id
python3 -m esptool --chip esp32s3 --port /dev/cu.usbmodem14101 --baud 460800 write_flash 0x0 meshbot-v064-preview1-heltec-v4-merged.bin
```

Replace the example port with the actual port. On Linux, `sha256sum` is an alternative to `shasum`. For a verified compatible application-only update, use `0x10000 meshbot-v064-preview1-heltec-v4-app.bin` instead of the final offset and filename. A dedicated APRSPH browser flasher is not yet available. The web USB setup page below is separate from firmware flashing.

## 3. Register and apply

Visit https://aprsph.net/meshbridge/ or https://aprsph.net/meshbridge/operator/. Sign in using the six-digit email OTP, apply and await approval. A callsign is optional. APRSPH requests a verified email address and basic operator details for deployment coordination and support. Approval does not exempt an operator from local radio rules. The preview is monitor-only even if the portal displays a different planned permission.

## 4. Configure the radio

In maintenance mode, connect to the MeshCore app. Select the community-approved and locally permitted RF configuration; the Philippine community currently uses Australia Mid pending an official preset. Create the standard lowercase hashtag channel `#philippines` using the app's automatic hashtag key. Do not use a custom channel key. Configure the node name as desired.

## 5. Provision the device

Generate a fresh eight-digit setup code from the operator dashboard (valid for five minutes, single use). Connect the radio via USB. Close other serial tools. On a compatible desktop Chrome or Edge browser open https://aprsph.net/meshbridge/setup/. Connect USB, enter the code and Wi-Fi details, save and verify the stored configuration. In maintenance mode, reset the device and connect within its 12-second setup window; reconnect if USB disappears. If a redeemed code cannot be saved, generate a new code. Do not share codes or passwords. Your Wi-Fi credentials are transferred locally to the device.

If Web Serial is unavailable, use the bundled Python utility. On Windows PowerShell in the extracted directory, with Python installed:

```powershell
py -m pip install pyserial
py meshbot_setup.py --list
py meshbot_setup.py --port COM3
```

Replace COM3 with the actual port. On macOS or Linux, use an existing Python environment with pyserial:

```sh
python3 meshbot_setup.py --list
python3 meshbot_setup.py --port /dev/cu.usbmodem14101
```

Replace the port as appropriate. The utility asks for Wi-Fi settings and the setup code interactively. Use `--status` with the port to check stored settings without redeeming a new code. If necessary, reset and retry the USB handshake during the boot window.

## 6. Start and test

After provisioning, reboot. In the MeshCore app CLI (maintenance mode), enter `bot mode gateway` to switch to gateway mode. This reboots the device and disables BLE. If already in gateway mode, reboot after provisioning. Wi-Fi and clock synchronization should start automatically. Allow time for connection and the roughly 30-second check-in cycle.

Refresh https://aprsph.net/meshbridge/operator/. Look for a recent device check-in and the local channel observation count. Send an ordinary test message on the standard channel from another companion and check that the count increases on a later heartbeat. Reboot and verify the device checks in again without re-entering credentials.

Optional USB diagnostics at 115200 baud: `meshbot status`, `meshbot bridge status`, and `meshbot net diag`. A successful heartbeat appears as `NET: op=7 ... HTTP=200`. Verify the official preview refuses `meshbot bridge flood` and `meshbot bridge test`. No web-to-RF message delivery is expected.

## 7. Report results

Send APRSPH your board model/revision, operating system, setup method, firmware version, approximate location, whether a check-in appears, whether the observation count increases, and any relevant redacted diagnostic output. Do not share API keys, OTPs, Wi-Fi credentials or message contents. A failed check-in or a reset is useful feedback too.

MeshBot and MeshBridge are independent APRSPH contributions to the MeshCore community. Native off-grid operation does not depend on APRSPH. Future regional flood authorization will require separate approval; personal hotspots will be restricted to zero-hop. Neither route is enabled in this preview.
