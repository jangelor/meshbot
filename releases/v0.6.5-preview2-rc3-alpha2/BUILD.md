# RC3 Alpha 2 build

Previous MeshBot release: v0.6.5-preview2-rc1
Previous release commit: 0e4fe85

Hardware: Heltec WiFi LoRa 32 V4
PlatformIO environment: heltec_v4_companion_radio_ble
ESP32 platform: platformio/espressif32@6.11.0

Build:
pio run -e heltec_v4_companion_radio_ble

Merged image:
pio run -e heltec_v4_companion_radio_ble -t mergebin

Validation:
- Firmware compilation passed.
- Merged image packaging validation passed.
- Distribution SHA-256 verification passed.
- Wi-Fi and NET credential defaults confirmed empty.
- External hardware validation pending.

The exact upstream MeshCore revision and build
dependencies must be reconciled for reproducibility.
Private local gateway configuration is excluded.
