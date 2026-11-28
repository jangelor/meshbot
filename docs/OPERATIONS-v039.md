# APRSPH MeshBot v0.3.9 alpha (history usability)

Experimental source upgrade for standalone Heltec V4/V4.3, pinned MeshCore 1.18 commit `81dbae592ffad40b4212bc0b37e82b38da08f4bc`. Upgrade directly from the existing v0.1, v0.2, v0.3, v0.3.1, v0.3.2, v0.3.3, v0.3.4, v0.3.5, v0.3.6, v0.3.7 or v0.3.8 working tree. No need to compile v0.2 first. No radio is flashed by the script.

## New in v0.3.9: local timestamps, newest-first history and help

- `bot timezone` reports the display offset. `bot timezone +08:00` uses Philippine time; `bot timezone UTC` resets to UTC. Fixed offsets between -12:00 and +14:00 are accepted, with minute precision. These settings persist independently in NVS and can be changed via authenticated Remote CLI (normal write guards apply). No RTC, expiry, stored archive or original encrypted DM timestamp is changed. Channel history displays the sender timestamp with the offset; replay summaries display capture timestamps with the offset. Invalid timestamps show unknown. This is a bot-wide display preference, not a per-user timezone or automatic DST. `bot clock status` continues to report UTC for troubleshooting.
- Both LAST and CATCHUP return the newest retained archive records first, based on archive sequence. Fragments within one record are sent in normal order. CATCHUP decrements the upper end of the existing pending range after the last fragment is acknowledged. STOP cancels the caller's active job without advancing unacknowledged records, including across reboot. LAST is a read-only history query. Existing cursor files remain compatible. If another inactivity period extends the contiguous range, previously acknowledged records may be included again rather than risk skipping new or old unread records. The estimated backlog is not a read receipt. An acknowledgment confirms RF receipt by the companion, not that the human has read it.
- `HELP` lists commands; `HELP LAST`, `HELP CATCHUP`, `HELP SUBSCRIBE`, `HELP UNSUBSCRIBE`, `HELP CHECK`, `HELP JOIN`, `HELP MAIL`, `HELP STATUS`, `HELP CHANNELS`, `HELP STOP`, `HELP LEAVE` and `HELP PING` give one concise reply each. Available to known contacts before registration; existing busy and cooldown limits apply. Unknown topics show usage. Private archive permissions are unchanged.
- Native regression and sanitizer tests cover reverse order, stop and resume after reboot, timestamp display persistence, timezone range validation, remote authorization and guest topic help. Installer fixtures include v0.3.8 to v0.3.9 without double-patching the probe hooks. Actual ESP32 compilation and RF validation still pending.

## New in v0.3.8: adaptive presence and easier enrollment

- Default adaptive mode: candidate packets first occupy temporary slots in the existing 64-entry pool, not a second large allocation. After a default 120-second observation window, a single directly routed packet with recent confirmed reachability and no failed probe can be dropped. Flooded packets, multiple distinct candidates and uncertain reachability are retained in flash; multiple receptions of identical ciphertext are not independent retries. Dropping low-suspicion packets can lose recoverable messages. Staged packets are lost on power interruption. MAIL/pool counts include staged candidates; staged candidates cannot be replayed. Previous flash records retain their format. No reliable third-party ACK correlation.
- Enhanced probing: on the subscriber's radio, add MeshBot as a contact and enable only base telemetry for it (location, environmental telemetry and Remote CLI not required). Send ordinary DM `CHECK` once registered, then `CHECK` again later to inspect success. Probe consent and verified capability are per boot, deliberately not persisted; repeat CHECK after bot restart. The bot sends a tagged stock-style flooded base telemetry request after ordinary bot/RF work permits. A matched authenticated response confirms current reachability. A user must have responded successfully to CHECK before automatic event-driven probing. No periodic heartbeats, no probing of all registered users, no automatic retries. If permission is unavailable or a probe fails, use passive fallback. The probe is not delivery confirmation. No probe response is not proof of being offline.
- Global cap 10 attempts/rolling hour per continuously running bot, 60-second global gap, per-user cooldown defaults to 900 seconds; default freshness 180 seconds. The budget includes CHECK and failed queue attempts. Timeout uses stock estimate capped at 120 s plus 2 s. A denied/deferred probe need not delay promotion. Probe consent/counters reset at reboot. Probes can generate flood traffic; `bot dm probe off` disables all additional requests.
- Separate DM inactivity defaults to 1800 s; channel inactivity remains `bot idle` (existing settings retained). Automatic experimental raw replay batch defaults to 2 (1–3 configurable), no change to safety restrictions, zero-hop only. Keep raw replay OFF on general meshes. `bot dm mode legacy` is local-only and restores immediate flash capture and previous replay batch/idle behavior for comparison; switching to legacy promotes staged entries. `bot dm mode adaptive` restores the adaptive policy.
- `bot dm presence` shows staging and flash-promotion counters, low-suspicion discards, probes, successes, timeouts and pending probe index. `bot dm mode` and `bot dm probe` show current configuration. Set via local or authenticated Remote CLI: `bot dm probe on/off`, `bot dm observe 120` (30–300 seconds), `bot dm fresh 180` (60–1800), `bot dm probegap 900` (60–3600), `bot dm idle 1800` (60–86400), `bot dm batch 2` (1–3). These settings persist. Remote writes retain the clock and administrator guard.
- `bot contacts [offset]` and `bot favorites [offset]` list known chat contacts. `bot favorite Sofia on/off` changes native Favorite flag and saves contacts; `bot dm grant Sofia` or `bot grant Family Sofia` and corresponding revoke resolve exact unique contact names (case insensitive). For duplicate names or names with spaces use full 64-hex key. Contact names are not verified identities: verify public keys out of band before granting private access. Favorite mutation can authorize any archive using a Favorite or whitelist policy. Native Remote CLI flags and admin authority are unchanged. Remote Favorite management requires authenticated administrator permission.
- `SUBSCRIBE #hashtag` now enrolls a known nonregistered user automatically if open, or creates a registration request if approval mode; retry the subscription after approval. Closed mode rejects new registration. No private-channel self-service access. There is no atomic transaction across DM registration and channel creation; if archive setup fails, DM registration may still succeed. A user already authorized by a private ACL does not gain additional access from joining.
- For more history and estimated traffic, read CHANGELOG.md. Native regression, adaptive and installer fixture tests pass; actual ESP32 build, RF telemetry probing, native app Favorite sync, and field airtime measurements are pending.

## New in v0.3.7: private channels made simple

1. From the normal MeshCore app connected to MeshBot, create a private channel (random key) or import your existing channel using its exact shared configuration. Share its key with the intended participants through the normal app, not in a public channel. The bot needs the same key. No raw key provisioning over RF has been added.
2. Add intended companions to the bot's contacts and mark them as Favorites. Alternatively, maintain the priority whitelist using `bot dm grant <full 64-hex public key>`.
3. In the local CLI or authenticated Remote CLI, enable the archive with `bot archive Family on`, then select `bot channel Family favorites` or `bot channel Family whitelist`. Use a slot number if the name has spaces or is ambiguous. Verify `bot channel Family`.
4. Each authorized companion sends an ordinary encrypted DM to MeshBot: `SUBSCRIBE Family` for notifications, `LAST Family 10` for history, or `CATCHUP Family 10` for estimated missed messages. No separate JOIN or individual archive grant is required when eligible under the policy. Notifications still require SUBSCRIBE. Users must be in the bot contact database. The 32 channel-user slots remain shared, allocated on demand; a full table may prevent service.

| Policy | Automatic access (in addition to explicit grants) |
| --- | --- |
| `bot channel Family explicit` | None; individual `bot grant` permissions only (default) |
| `bot channel Family favorites` | Chat contacts starred on the bot itself |
| `bot channel Family whitelist` | Favorites and manually priority-granted DM users, with matching known chat contact |

Policies are saved separately in NVS and bound to the channel key fingerprint. Existing ACLs are retained. Changing policy or un-starring a contact removes the automatic permission and associated notification if no explicit grant remains; any already transmitted or queued RF packet cannot be recalled. Explicit grant/revoke remains independent. The DM Favorite synchronization toggle governs DM recovery only; the two channel policies check actual contact stars. A manual priority grant to the DM service can authorize *all* archives explicitly configured with whitelist policy, so choose favorites or explicit if that is too broad. A changed channel key blocks access; re-enabling after key replacement must be done locally and resets old archive, grants, and policy. Private channel content is decrypted and saved in local flash; obtain consent and secure the device. A channel archive grant provides access to stored messages through encrypted bot DMs, not the actual group channel key.

Authenticated remote CLI now permits `bot archive <name/slot> on/off`, `bot channel <name/slot> [explicit/favorites/whitelist]`, `bot grant <name/slot> <64hex>`, `bot revoke <name/slot> <64hex>`, `bot dm grant <64hex>`, `bot dm revoke <64hex>` and named slot inspection. Both administrator public key and native Remote CLI permission, local `bot remote on`, fresh timestamps, and the persistent anti-replay guard are required. Remote `archive on` refuses a changed existing key or stale archive that would require destructive reset. `bot erase`, changing admin enrollment, activating experimental replay, and capture OFF remain local-only. No new private-channel self-service approval workflow or key transfer protocol; those are deferred. Dynamic public hashtag self-grants cannot bypass a configured channel policy. Existing explicit grants are intentionally preserved even on a policy-controlled hashtag. Keep raw replay OFF outside controlled tests.

Native tests cover policy persistence, removal, queued history cancellation, explicit ACL retention, whitelist access and authenticated remote writes, including key-change refusal. Existing tests and upgrade fixtures pass; ESP32 compilation and real RF testing remain pending. The policy overlay adds about 1 KiB of static data; no cache capacity increase or partition layout change.

## New in v0.3.6

- `bot time` and `bot clock status`: display the companion RTC as UTC and Unix epoch. A plausible timestamp is not proof of accurate time; compare with your phone or computer.
- Local Bluetooth/USB rescue CLI: generate `echo "bot time $(date +%s)"` on the Mac, then immediately paste the result into the local CLI. Forward-only adjustment follows the stock companion protocol. No timezone adjustment is needed.
- Remote CLI: with the existing administrator public-key enrollment, native Remote CLI permission and `bot remote on`, send `bot clock sync`. Copy the returned `bot clock sync <16-hex-character nonce>` command into Remote CLI within 120 seconds. The authenticated sender timestamp sets the bot RTC, provided it is plausible, not behind the bot clock, and newer than the persistent admin write watermark. The nonce is random, bound to the admin public key, single-use and not persisted. The initial challenge is permitted even when the bot clock is unset; ordinary remote writes still require the original freshness checks. A remote clock sync is accurate only to the sending companion's clock and radio latency. Synchronize the administrator companion with its phone first.
- Explicit epoch setting is local-only. Neither path allows backwards adjustment, and no command clears the persistent replay watermark. If the bot is ahead, use local diagnostics and investigate the RTC rather than lowering time while old records exist. The RTC value itself is not guaranteed to survive total power loss.
- No storage schema changes, no startup changes, no modifications to the v0.3.5 packet replay safeguards. Existing settings remain compatible. Native logic and upgrade fixture tests, including sanitizers, pass. Actual ESP32 compile and live time synchronization are not verified.

## New in v0.3.5

- Encrypted DM records are persisted individually in SPIFFS (`/mbdmNN.dat`), with full subscriber public key, capture UTC, payload, checksum and attempt counter. The existing 64-record shared pool stays in RAM as well, so this is not a reduction in RAM use. Restore checks the full key against current registrations and Favorites, validates checksums, and expires records using the device clock. A corrupt record is discarded independently. Replay attempts are persisted before transmission so reboot does not reset the budget. A failed queue operation can consume an attempt. Capture requires a valid RTC and mounted filesystem; after reboot a clock earlier than a saved capture time delays restoration until time synchronization. No queued jobs or live last-heard states are restored. The first eligible returning activity can trigger old cached packets using their reconstructed age.
- Channel catch-up progress (baseline, pending range, ACKed cursor) is checkpointed per user with full key and per-channel key fingerprints. A fresh post-reboot activity can conservatively mark messages since the checkpoint as possibly missed. The pending count remains an estimate. Acknowledged complete messages advance the cursor. A torn checkpoint may lose progress; it cannot intentionally grant access to a new channel. Checkpoints are written only when changed. Existing archives and ACL formats remain compatible.
- Flash writes use bounded individual checksummed records, not a transactional journal. Power failure during a write can lose that record or checkpoint; filesystem-level corruption or upstream automatic format behavior can cause additional loss. No guarantee against hardware death. Flash writes consume endurance and need real-device testing. `bot storage` reports cache restore state, SPIFFS usage and write/read errors. `bot dm pool` shows the 64 shared slots. Back up the actual device separately before upgrades if its data is important.
- `SUBSCRIBE #hashtag` by an active DM subscriber or Favorite can self-grant access to an existing enabled standard hashtag archive, or create a new standard hashtag in a vacant slot 10–39. The first ten slots are reserved from automatic creation; no existing slot or stale archive is overwritten. Only ASCII letters/digits/hyphens/underscores (plus initial #), up to 31 bytes total, are accepted. The key is the first 16 bytes of SHA-256 of the exact hashtag including #, zero padded to 32 internally. An existing channel must match this derived key exactly and already have archiving enabled. A custom-key channel, even if named with #, is not automatically opened. Case variants/duplicate names are rejected. New channels are saved through the companion's normal channel store, then archive permissions through existing NVS; interrupted creation can leave a configured channel requiring local archive enable. The standard channel key algorithm and actual BLE channel persistence should be verified on real devices.
- Auto hashtag subscriptions are enabled by default, capped at 3 active hashtag notifications per community user and 10 per priority user. `bot autochannel off` disables new automatic grants and creation, but retains existing authorizations. `UNSUBSCRIBE` stops notifications and retains history authorization, so does not release the radio's channel slot. `LEAVE` removes DM registration independently of existing channel permissions. Automatic slot expiry/deletion and a separate per-user lifetime creation quota are deferred; slots can fill. `CHANNELS [slot]` lists enabled standard hashtag archives for registered users, without listing private ones. No automatic private-channel access.
- History defaults to five messages, hard max ten. `LAST #fresh 10` and `CATCHUP #fresh 10` request up to ten original archive records; split text may use up to twenty RF messages. `STOP` cancels the requester's active ordinary bot job (cannot retract already queued packets). A completed catch-up batch reports remaining estimated backlog if nonzero. The default and max are persistent: `bot history default 5`, `bot history max 10`, `bot history`. The 10-second transmission spacing remains unchanged. No 20-record priority history override in this version.
- `bot storage`, `bot history`, `bot autochannel` are authenticated remote reads. `bot history default N`, `bot history max N`, `bot autochannel on/off` are authenticated remote writes, with existing clock/anti-replay rules. Experimental raw replay activation remains local-only and must stay off in general-mesh operation.

### Reboot test

Synchronize clocks, confirm `bot storage` says DM flash ready, leave replay OFF, mark a test receiver as Favorite and power it off. Send test DMs to it from a known consenting sender. Check `bot dm pool`, power-cycle the bot, recheck `bot storage` and the same cached count (subject to expiry). Separately subscribe to a new hashtag, send messages while the subscribed station is inactive, use `CATCHUP #hashtag 10`, power-cycle, and check remaining progress. For actual raw replay, use the isolated test precautions below.

## Named channel replies in v0.3.4

- Subscription and unsubscription confirmations identify the channel by name and slot, e.g. `Subscribed to Family [2]. Use CATCHUP Family or LAST Family 5.`
- A single-channel backlog notice includes the exact retrieval command: `Possibly missed: Family [2]: 3. CATCHUP Family`. Multi-channel notices include per-channel estimates and slots; if too long, show an omitted count and direct the user to `STATUS`.
- `STATUS` shows estimated backlog per authorized archive; `STATUS <slot>` continues a paginated listing. Names with spaces, duplicates or ambiguous numeric names use slot numbers for commands. Counts remain estimates, not proof of missed delivery.
- Unsubscribing disables notifications only, not history authorization. No changes to channel archive schema, RF replay safeguards, or remote management.

## Remote management in v0.3.3

Remote bot CLI is OFF by default. Set it up locally via BLE or USB rescue CLI:

```
bot dm admin <your full 64-hex public key>
bot remote on
bot remote
```

On the MeshBot companion itself, enable native Remote CLI permission for that same administrator contact. Enable it on the bot's copy of the contact, not merely on the administrator's own radio. Do not grant this native permission to untrusted contacts: native non-bot CLI commands remain governed by upstream MeshCore, not by the new bot-specific allowlist. Remote bot commands require BOTH native permission and the registered full administrator public key, plus the local enable switch. Favorites and ordinary subscribers do not confer administrator privileges. The existing single admin and ordinary DM approval workflow are retained. The permission and remote-enable flag survive reboot. `bot remote off` locally disables the bot CLI remotely.

From the administrator companion, open the native Remote CLI for MeshBot and try `bot status`, `bot dm status`, `bot dm pool`, `bot dm debug`, `bot debug`, `bot queue`, `bot memory`, `bot remote`, `bot dm users`, `bot users`, `bot channels`, `bot slot 0`, `bot seen 0`, `bot idle`, and `bot cooldown`. Paginated user and channel lists accept numeric indices. `bot memory` displays available heap, minimum heap, largest allocatable heap block and free PSRAM (bytes); these are runtime diagnostics, not guarantees of stability.

Remote writes allowed: `bot on`, `bot off`, `bot idle 60`, `bot cooldown 60`, `bot dm sync`, `bot dm policy open/approval/closed` (choose one), `bot dm capture on`, `bot dm replay off`, `bot names on/off`, `bot ble on/off`. Remote writes require synchronized clocks (no more than 120 seconds old or 30 seconds ahead); the timestamp must advance for successive writes. Wait at least a second between writes. A persistent high-water timestamp for the current admin guards against replayed writes, including after reboot. This is a bounded safeguard, not a change to the upstream security of other remote commands. Invalid command arguments may consume a write timestamp. Reads do not require timestamp freshness. If clocks have been set incorrectly, recover locally; do not bypass the clock check.

Historically in v0.3.3 these operations were local-only. In v0.3.7 routine archive changes and grants/revocations are remotely allowed as described above; admin enrollment, remote enable/disable, deletion, Favorite synchronization toggle, capture OFF (clears cache), and replay ON remain local-only. Unknown bot commands fail closed. Unauthorized callers get no bot reply. Native Remote CLI can still expose other upstream commands for contacts with that permission, including sensitive device controls. Keep permissions narrow. Leave raw DM replay OFF on the general mesh; the timestamp safeguard only protects these bot CLI writes, not other stations or other encrypted command types. Permanent USB text console is deferred; upstream CLI Rescue remains available.

## Memory fix in v0.3.2

Replaces 320 statically allocated DM packet records with a shared 64-record cache, reserving 16 packet slots for priority traffic. Community traffic can occupy up to 48 records and never evicts priority records. Priority traffic can use all 64 records and evicts community records first when full. Individual 10/5 record quotas are upper limits, not guaranteed allocations. `bot dm pool` reports cache use and eviction counters. Subscriber count and persistent configuration schema are unchanged. Native tests do not verify ESP32 link or RF behavior.

## Build

Extract the ZIP in Downloads. With the existing working source and PlatformIO environment:

```sh
cd "$HOME/Downloads/meshbot-v039"
"$HOME/meshcore-flash/bin/python" upgrade_meshbot.py
"$HOME/meshcore-flash/bin/python" -m platformio run -d "$HOME/meshbot-v01-work/source" -e heltec_v4_companion_radio_ble
```

The upgrade checks source anchors and makes a timestamped backup of affected source and existing binaries under `~/meshbot-v01-work/`. It retains v0.2's diagnostics, archive format and channel ACL schema, and uses an independent NVS registration table. The ESP32 dependency/macro fixes are included. The partition layout is not changed.

After successful compilation, only for an existing standalone v0.1/v0.2/v0.3 installation with the exact same partition layout and boot selection (factory/first app at 0x10000), use the application-only update. Confirm the actual port and keep a backup of settings and firmware. Not suitable for dual-boot or the old room partition layout without verification.

```sh
ls /dev/cu.usb*
PORT=/dev/cu.usbmodem14101
"$HOME/meshcore-flash/bin/python" "$HOME/.platformio/packages/tool-esptoolpy/esptool.py" --chip esp32s3 --port "$PORT" --baud 921600 write_flash 0x10000 "$HOME/meshbot-v01-work/source/.pio/build/heltec_v4_companion_radio_ble/firmware.bin"
```

## First configuration

Configure ordinary radio parameters and name in the standard app. Make sure the bot and testers discover one another and are in each other's contact lists. No channel setup is needed for DM recovery. Existing bot enablement is preserved; fresh installs default to enabled. CLI:

```
bot on
bot dm status
bot dm favorites
bot dm policy open
bot dm capture on
bot idle 60
bot ble on
set relay off
```

The fresh DM registration policy defaults to open, capture ON, replay OFF. `JOIN` registers a known contact without any channel access. `SUBSCRIBE DM` is an alias. This grants no access to existing private archives; those continue to use the earlier per-channel ACLs. A shared limit of 32 DM registrations (8 reserved for priority, up to 24 community/pending). Priority 10 packets, community 5; TTL 7 days/24 hours, including elapsed wall time across reboot when the RTC is correct. Registration and cached packets persist; live activity and in-flight jobs do not. Capture does not imply delivery failure. Records may be retries of one original message. A one-byte destination hash can collide even with unregistered stations. Known registered hash collisions suppress capture and replay. Scoped packets are excluded, to avoid stripping scope; only unscoped v1 text-type encrypted packets are considered. No decryption or key sharing.

**Automatic replay safety gate:** The outer text packet type also includes encrypted remote CLI messages, which the bot cannot distinguish. Keep `bot dm replay off` on general mesh deployments until this has been addressed. Test only with consenting controlled radios, remote CLI permissions disabled, preferably isolated from normal mesh traffic. Enable once locally with `bot dm replay on` for the controlled trial. Thereafter all registered users are automatically eligible, no separate subscription or polling required. A fresh locally observed signed advertisement or zero-hop flood DM to the bot after configured inactivity can trigger a batch. Ordinary routed activity may update last-heard but does not prove direct RF reachability. No flood replays, at most 2 queued per return by default in adaptive mode (1–3 configurable), 10-second minimum interval between raw replays, oldest first, max 2 community/3 priority attempts per packet. Replays are unconfirmed; the bot sends a best-effort summary after queuing them, with capture UTC range if its RTC is valid. Payload and original sender timestamp remain unchanged. Actual client rendering, duplicate rejection and delivery are not established. No ability to guarantee receipt or match third-party ACKs.

## Favorite contacts (new in v0.3.1)

Enabled by default. From the standard MeshCore app connected to the bot, add companion contacts and mark them as Favorites. The bot reads the actual device contact flag (ContactInfo::isFav(), chat contacts only). No JOIN, public-key grant or channel configuration needed. Favorites work even when community registration is closed. Synchronization runs on startup/active service loop (at most once per second) and on CLI request. The flags in the saved contact list are the source of truth; Favorite-only registration is not written to the DM registration table. The separate persistent switch `bot dm favorites off` disables this overlay. Use `bot dm sync` to refresh immediately and show admitted/missing-slot counts. `bot dm users` marks Favorite entries `r3F` and shows a short contact name. Manual priority grants show `r3` without F.

An unstarred or deleted Favorite-only contact loses service and its cached packets. If a user previously joined or has an explicit manual grant, that underlying permission remains. Demoting a Favorite to ordinary community service clears its packet cache and queued replay state to enforce the lower quota. The 32-slot total, 8 reserved priority slots, and 10/5 packet limits are unchanged; excess Favorites are reported as `no slot`, not silently accepted or used to evict existing subscribers. The 8 reserved slots are a minimum protected capacity, not the maximum priority count. To revoke a Favorite entirely, unstar/delete it and revoke any independent grant. No automatic admin or private channel access. The operator replay gate is unchanged.

## User commands (ordinary encrypted DMs)

- `PING` / `HELP` (known contacts, rate limited)
- `JOIN` or `SUBSCRIBE DM` (register/request approval)
- `MAIL` (candidate packet count, replay status)
- `MAIL RETRY` (request a bounded recovery attempt, requires recent local activity/advertisement; same attempt limits)
- `LEAVE` (community/pending registration removal; priority users ask admin)
- `PENDING`, `YES 1`, `NO 1` (registered administrator only)
- `LAST <channel> [count]`, `CATCHUP <channel> [count]`, `SUBSCRIBE <channel>`, `UNSUBSCRIBE <channel>`, `CHANNELS [slot]`, `STOP`.

Single active normal DM job; busy requests and global probe cooldown may suppress replies. Retry after the previous job has finished. Admin and replay notices are best effort, not durable queued receipts. Pending requests persist until processed/revoked, and have no automatic expiration yet. The admin sees advertised name plus short key; authorization uses the full public key. An approval notification is attempted after next applicant activity; approval itself is persistent even if notice fails.

## Local CLI commands

```
bot remote
bot memory
bot dm status
bot dm debug
bot dm users
bot dm users 8
bot dm favorites
bot dm favorites on
bot dm favorites off
bot dm sync
bot dm capture on
bot dm capture off
bot dm replay on
bot dm replay off
bot dm policy open
bot dm policy approval
bot dm policy closed
bot dm admin <64 hex public key>
bot dm grant <64 hex public key>
bot dm revoke <64 hex public key>
bot idle 60
bot status
bot debug
bot queue
```

`bot dm grant` creates a priority user without channel setup. Existing channel grants are intentionally not auto-migrated into independent DM registration; use JOIN or grant once. `bot dm admin` is one administrator, configured locally; it does not automatically grant DM recovery. Approval mode sends a best-effort DM to that admin, e.g. `DM JOIN 1: Alice [A1B2C3D4]. YES 1 or NO 1`. Confirm identity out of band before approval. `closed` prevents new requests, not existing services; `capture off` clears the packet cache in RAM and flash. `replay off` cancels pending recovery. Global `bot off` stops services. Policy changes do not revoke earlier grants. Family priority applies to reserved capacity, packet quota/retention and ordering of pending recovery batches; not a full preemptive queue for ordinary commands. Existing relay flag remains independent.

## RF test order

1. Start with no archived channels. Connect to bot via BLE; confirm `bot status`, `bot dm status`, `bot debug`, `bot dm debug`, relay OFF.
2. Mark receiving companion B as a Favorite in the bot’s contact list, and verify `bot dm sync` and `bot dm users` show it as r3F. No JOIN needed. Alternatively, from a non-Favorite B, DM `PING`, then `JOIN` (wait for reply/cooldown). Bot knows both A and B; A and B know each other. B advertises once. Set `bot dm idle 60` and `bot dm observe 30` for test.
3. Power B off. A sends ordinary DM to B. Wait for retry/flood if necessary. Check bot's capture count via BLE; no replay yet.
4. With controlled radios and remote CLI disabled, enable `bot dm replay on`. Wait until B inactive >=65 seconds. Power B on, manually send a local advertisement. Observe trigger and replay counters. The bot sends up to three packets; check B's original conversation with A and compare timestamps. A's earlier failed delivery may not change. A counter increment only means queued to radio, not delivered.
5. Check duplicate behavior (including retry variants), reboot behavior, access/approval, and that existing channel archive functions still work. Restore `bot dm idle 1800` and `bot dm observe 120` after test, and leave replay OFF outside isolated validation. No flash erase needed for normal upgrade.

## Validation and limits

Native C++ tests (including AddressSanitizer and UndefinedBehaviorSanitizer) cover dynamic hashtag creation, private-key isolation, ten-record retrieval, STOP, persistent catch-up, checksum rejection and persistent replay attempt limits; existing tests cover existing channel history, ACLs, key changes, BLE gating, registration with no channels, capture/dedup, bounded local replay, priority reservation, approval flow and persistence of registration. Native tests also cover Favorite-only service with closed registration, demotion, reloading, separate admin authority, non-chat filtering, and disabling the Favorite overlay. Native tests additionally cover remote admin and native permission checks, correlation prefixes, allowlist rejection, timestamp freshness and persistent duplicate-write rejection. Python fixture tests cover v0.1/v0.2 and simulated v0.3.2, v0.3.3 and v0.3.4 upgrades and refuse duplicate patches. These do not emulate full ESP32 runtime or RF. ESP32 build, actual packet capture/replay, archive filesystem and NVS on real hardware remain to be tested. Dedicated web dashboard, automatic dynamic channel expiry, full device backup/restore, multiple admins, durable approval notifications and distributed recovery are deferred. No repository change or firmware binary provided.
