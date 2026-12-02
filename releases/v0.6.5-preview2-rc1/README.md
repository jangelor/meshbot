# MeshBot v0.6.5 Community Preview 2 RC1

Release date: December 2, 2026
Status: Experimental release candidate
Target: Heltec V4 (ESP32-S3)

## Source baseline

Previous release: v0.6.4-preview1
Previous release commit: eaeed29

Recorded upstream MeshCore commit:
81dbae592ffad40b4212bc0b37e82b38da08f4bc

The upstream reference requires independent
reproducibility verification.

## Changes from Preview 1

- Persistent operational gateway profiles.
- PROFILE2 USB provisioning protocol.
- Selectable radio presets.
- Automatic standard channel configuration.
- Authenticated regional packet exchange.
- Server-authorized Zero-hop and Regional flood.
- Automatic gateway startup and reconnection.
- Persistent local emergency stop.

## Firmware implementation

GatewayMode.h: Gateway operating modes.
GatewayProfile.h: Persistent gateway configuration.
MyMesh.cpp: Channel and regional packet handling.
NetGateway.h: Authenticated network exchange.
RegionalJob.h: Regional transmission job parsing.
RegionalStartup.h: Automatic startup policy.
SetupUSB.h: USB provisioning protocol.

## Build

This directory is a firmware overlay, not a
standalone MeshCore source tree.

Use the matching MeshCore baseline and apply the
overlay files to examples/companion_radio/.
The platformio.ini belongs at the project root.

Build environment:
heltec_v4_companion_radio_ble

Commands:

    python3 -m platformio run \
      -e heltec_v4_companion_radio_ble

    python3 -m platformio run \
      -e heltec_v4_companion_radio_ble -t mergebin

Verify SOURCE-SHA256SUMS.txt before building.

## Server dependencies

Requires the APRSPH MeshBridge regional server,
portal permission management and Preview 2 setup
endpoint.

The complete server implementation is not included
in this firmware overlay.

## Validation

ESP32 firmware compilation: Passed.
Merged firmware generation: Passed.
Public configuration template checksum: Passed.
Physical RF interoperability: Pending.
Browser USB provisioning: Pending.
Independent clean-source reproduction: Pending.
Complete credential and security audit: Pending.

## Known limitations

- Antipolo and Telegram regional integration incomplete.
- Optional #net reporting not yet implemented.
- Browser firmware flashing not yet available.
- Regional transmissions require coordinated testing.
- No guarantee of RF delivery.
- No production or emergency communications assurance.

The standard hashtag channels are public channels.

MeshBridge is an independent APRSPH MESH
contribution to the MeshCore community.
