# APRSPH MeshBridge Community Preview 2 RC3 Alpha 2

Invited testing release, December 4, 2026. Heltec WiFi LoRa 32 V4 only. Use spare hardware, a compatible antenna, Wi-Fi and desktop Chrome or Edge. No command line is required for operators. Obtain approval before regional RF testing. Do not use a private Antipolo build.

## Choose your installation

* New spare device: back up existing firmware, identity and settings first. Use the merged binary at address 0x0. This replaces the firmware and partition layout; existing data may not remain compatible.
* Existing RC2 gateway: ask APRSPH to confirm the existing partition layout and active application slot against FLASH-ADDRESSES.txt. Use only the app binary at the verified active-slot address. The slot populated in the merged image does not establish the active slot on an existing device. Do not erase flash or use the merged binary. Keep the known-working RC2 recovery image and backup. Do not generate a new setup code for an already configured gateway.

## Flash with a browser

1. Extract the distribution ZIP. Verify SHA256SUMS.txt using a trusted checksum utility (ask APRSPH for assistance if needed).
2. Connect the radio with a USB data cable. Close any other serial connection.
3. Open https://espressif.github.io/esptool-js/ in desktop Chrome or Edge. Connect and choose the USB serial port. If no port is visible, check the cable, drivers and device boot mode with APRSPH support.
4. Select the correct binary and enter its verified flash address. Remove any extra file entries. Program without using Erase Flash. Wait for completion, disconnect and reboot.

## New gateway enrollment

1. Apply or sign in at https://aprsph.net/meshbridge/operator/ using a verified email address. Wait for approval. An amateur radio callsign is optional.
2. Generate an eight-digit setup code for your approved gateway. It expires in five minutes; redemption rotates credentials. Never share it.
3. Open https://aprsph.net/meshbridge/setup-preview2/ and connect USB. If needed, reset and retry within the 12-second setup window.
4. Enter the code, Wi-Fi settings and locally permitted radio preset. APRSPH currently uses Australia Mid; confirm local RF requirements. Save configuration and start gateway. The firmware creates standard #net and #philippines channels.
5. Allow normal gateway boot, disconnect and reconnect USB if needed. Existing operators can skip enrollment and provisioning.

## Enable services and test

Ask APRSPH to approve NET uploads separately. In the setup page, connect after normal boot, select Read device status, then Enable NET uploads. NET defaults off until opted in. Send a #net message from another companion and check https://aprsph.net/meshcore/net/. NET is upload-only and does not retransmit to other meshes. Regional #philippines exchange requires separate server authorization and local coordination; use the resume button only when authorized. Check clock status, Wi-Fi and upload counters, then reboot and verify settings persist.

## Support and recovery

Stop testing if unexpected RF traffic, repeated errors or lost settings occur. Contact info@aprsph.net with board revision, firmware filename and redacted screenshots. Never share credentials, setup codes or Wi-Fi passwords. For an existing compatible gateway, restore its known-working application image at the verified offset without erase, with APRSPH assistance. A backup may be required if settings become incompatible. Do not assume downgrades are safe without checking.

Public hashtag messages are not confidential or proof of sender identity. Best-effort service; not emergency dispatch. MeshBridge is an independent APRSPH contribution, not official MeshCore firmware.
