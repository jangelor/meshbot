# MeshBot v0.5.4 Gateway preview

Experimental upgrade for a **standalone Heltec V4 already running v0.5.3**. v0.5.3 has demonstrated successful RF capture, PSRAM allocation, exclusive BLE/Wi-Fi modes and HTTPS delivery to the APRSPH MeshCore Net. v0.5.4 adds autonomous startup; it still requires an actual ESP32 build and on-device validation. Do not use this as your sole emergency communications system.

## Changes

- Fix the trial timer: in-flight work no longer resets the healthy interval. Completed, connected, clock-ready observations from uploads or periodic health probes advance it. Disconnected/clock-not-ready results reset it. After 60 seconds between qualifying observations, persist the proven marker and clear the trial. This indicates association and clock stability, not proof of Internet or server reachability.
- Persistent `bot net autostart on/off` (default OFF). A gateway boot schedules its first Wi-Fi attempt 5 seconds after the first gateway tick. Maintenance mode never automatically starts Wi-Fi. Autostart does not enable channel capture; the existing persisted `bot net on/off` controls capture and uploads. Both options must be ON for autonomous reporting. First v0.5.4 boot deliberately enters maintenance, even if v0.5.3 had a pending trial.
- Following a manual or automatic start, failed connections retry after 30, 60, 120, then at most 300 seconds between attempts (not a finite total number of attempts). The connection worker is unchanged in core affinity and stack size; driver auto-reconnect is disabled so application scheduling owns retries. Driver-init failure stops attempts until maintenance reboot. A failed TLS/HTTP acknowledgment retains the record and uses existing 30-second upload retry. Probes run every 30 seconds when the worker is available, including with pending uploads.
- Normal reset/power loss of a proven gateway preserves mode even if its current connection trial is pending. Unproven trial reset or watchdog/panic/brownout reset falls back to BLE maintenance; no watchdog is disabled. An operation outstanding for 90 seconds triggers a controlled maintenance reboot if the main loop remains responsive and NVS is writable. If the main loop is unresponsive, hardware watchdog and early USB recovery remain the fallback. There is no attempt to cancel or restart a running driver task. 
- `bot net health` reports uptime, autostart, Wi-Fi status code, connection failure backoff stage, queue count, and whether an upload was acknowledged during this boot. `bot net diag` still reports last upload age and HTTP code. No periodic server heartbeat yet; server protocol/database unchanged. A quiet gateway is not necessarily offline.
- NVS settings blob, existing `enabled` preference, scope hash, disk record layout, 64-record spool, authentication and TLS validation are unchanged. New preferences: `auto54` in `mbnet01`, `v54`/`proven54` in `mbmode52`. Old v0.5.3 source/binary can be restored without migration of data. Session counters reset on boot.

## Upgrade on the Mac

Close any serial monitor (Ctrl+] for Miniterm). Extract the zip to Downloads. Run:

```sh
cd "$HOME/Downloads/meshbot-v054"
"$HOME/meshcore-flash/bin/python" upgrade_gateway.py
```

The installer validates exact v0.5.3 headers (including forced-maintenance variant), verifies the standalone source anchors, refuses a tracked private config header, and saves a private rollback backup. It changes four files only; it does not flash or modify the local config. STOP means do not proceed until the mismatch is resolved.

```sh
cd "$HOME/meshbot-v01-work/source"
"$HOME/meshcore-flash/bin/python" -m platformio run -e heltec_v4_companion_radio_ble
```

Only after SUCCESS, confirm USB port and the same standalone partition layout as the working v0.5.3 installation. Use application-only flash (never erase). If port changed, substitute it below:

```sh
ls /dev/cu.usbmodem*
"$HOME/meshcore-flash/bin/python" "$HOME/.platformio/packages/tool-esptoolpy/esptool.py" --chip esp32s3 --port /dev/cu.usbmodem14101 --baud 921600 write_flash 0x10000 .pio/build/heltec_v4_companion_radio_ble/firmware.bin
"$HOME/meshcore-flash/bin/python" -m serial.tools.miniterm /dev/cu.usbmodem14101 115200
```

Do not use the application-only command on a different/dual-boot layout. Existing credentials and spool should survive on the same layout. First boot must show `MeshBot gateway v0.5.4: MAINTENANCE`. Verify BLE and `bot net status`. Before enabling public logging ensure the upstream connection security and server ingestion access controls are appropriate; no changes to these are made by this upgrade.

## Enable unattended operation

In the local BLE CLI, enter one command at a time:

```
bot net wifi
bot net autostart on
bot net on
bot net autostart
bot mode gateway
```

Existing valid Wi-Fi settings should be loaded. If you need to change them, use `bot net wifi ssid ...`, `bot net wifi pass ...`, `bot net wifi connect` in maintenance mode. Do not paste credentials in public logs.

After the 15-second mode-change reboot, BLE is deliberately disabled. In serial monitor observe the early 8-second recovery window and 240 MHz startup, then `NET: automatic WiFi start scheduled after 5s`. No manual start is required. Send a public `#net` test message from a different companion. Check:

```
meshbot wifi
meshbot net diag
meshbot net status
meshbot net health
meshbot status
```

Confirm a 200 ACK and that the message appears at https://aprsph.net/meshcore/net/. After at least 60 seconds of connected, clock-ready observations, expect `NET: healthy WiFi trial committed` and `mode saved`. Do not interpret `mode saved` *before* any Wi-Fi trial as proof of a healthy link. After a committed trial, test a normal power cycle, confirm it reconnects and uploads without CLI intervention, then test a Wi-Fi outage and restoration while sending a few net messages. Only then leave the test gateway unattended. Keep it on a reliable power supply. A watchdog/brownout fallback requires human intervention intentionally.

### Commands

| Local/authenticated remote CLI | Physical USB while in gateway mode | Behavior |
|---|---|---|
| `bot net autostart` | `meshbot net autostart` | Show persisted preference |
| `bot net autostart on` | `meshbot net autostart on` | Enable automatic startup on next gateway boot |
| `bot net autostart off` | `meshbot net autostart off` | Disable next-boot automatic startup; does not stop current Wi-Fi |
| `bot net health` | `meshbot net health` | Session health/uptime/backoff |
| `bot net start` | `meshbot net start` | Start or manually reconnect Wi-Fi; retries are armed |
| `bot net restart` | `meshbot net restart` | Alias for manual reconnect, not driver reinitialization |
| `bot net on` / `off` | `meshbot net on` / `off` | Persist capture/upload preference; does not turn off Wi-Fi |
| `bot net sync` | `meshbot net sync` | Schedule queued uploads |
| `bot mode maintenance` | `meshbot maintenance` | Return to BLE maintenance |

The added remote read/write commands pass through the existing authenticated admin and timestamp/replay guard. Credentials, tokens and destinations remain local-only; do not send them over the air. Remote admin writes require the MeshCore RTC to be correct; the gateway's NTP clock does not automatically set the MeshCore RTC.

## Recovery and rollback

Type `meshbot maintenance` + Enter during the 8-second boot window or normal gateway operation. If not responding, run `recovery_build.py on` from this folder, then clean and recompile the same environment, flash only the application. `recovery_build.py off` removes the forced-maintenance override for the next build. For source rollback, restore the four changed files from the private `before-net054-*` backup, recompile or use the saved matching app binary; never erase NVS/SPIFFS. See v0.5.3 notes for original platform assumptions.

## Public sharing

The upgrade kit contains source and test stubs with dummy credentials, not your personalized binary. It requires an existing v0.5.3 source tree and is not a complete standalone install for new users. Do not publish `NetGatewayConfig.local.h`, `gateway.local.json`, local Wi-Fi passwords, listener token, app/merged binaries or ELF built with personal defaults, or private backup folders. For a future public generic build use a non-provisioned header and trusted root, then provision a unique server token and Wi-Fi locally via CLI. The existing collector uploads only the configured standard public hashtag channel, not DMs or private/rekeyed channels; disclose public logging before inviting check-ins. SNR/RSSI are last-hop reception values, and station names are not verified identities. Queue capacity is 64, new entries can drop when full. This is an experimental supplement, not a replacement for established emergency communications arrangements. No new ingestion/heartbeat server changes, no public repository writes, no new binary built here.

## Host validation

Run `python -m unittest discover -s tests -p 'test_*.py'` and `g++ -std=c++11 -Itests/stubs tests/test_gateway.cpp -o /tmp/mb054test && /tmp/mb054test` and `g++ -std=c++11 -Itests/stubs tests/test_recovery.cpp -o /tmp/mb054recovery && /tmp/mb054recovery`. Four installer tests and two C++ mock executables passed. They exercise exact command dispatch changes on a representative integration fixture, simulated queue acknowledgment, persistent preferences, timer across probes and uploads, reconnect schedule, watchdog fallback, forced recovery and worker stall fallback. They do not run real Wi-Fi, LoRa, BLE, FreeRTOS scheduling, TLS, NVS or SPIFFS hardware, and do not prove field reliability. The actual local Mac checkout/toolchain was unavailable here.
