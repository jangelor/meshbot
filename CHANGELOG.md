# APRSPH MeshBot development history

An APRSPH MESH project. This is a retrospective changelog of the local alpha source kits; not every earlier version was published or independently validated on hardware. The first public Git tag was v0.3.6-alpha. Preserve that tag and the existing main branch history.

| Version | Changes | Rationale |
|---|---|---|
| v0.1 | Standalone companion; per-channel archives, explicit ACL, LAST/CATCHUP, activity notices | Provide a room-independent history service for normal channels. |
| v0.2 | Named channels, diagnostics, configurable inactivity/cooldown, BLE TX control, guest PING/HELP | Make silent failures diagnosable and local setup less cumbersome. |
| v0.3 | Independent JOIN/approval, priority users, passive encrypted DM capture and experimental zero-hop replay | Complement room servers and ordinary DMs without requiring a shared channel. |
| v0.3.1 | Favorite contact overlay | Reuse existing companion UI for family priority. |
| v0.3.2 | Shared 64-packet pool with protected priority capacity | Fix reported static DRAM overflow (6,768 bytes); avoid preallocating 320 packet records. |
| v0.3.3 | Authenticated remote bot CLI, timestamp guard, heap diagnostics | Manage unattended nodes without physical access. |
| v0.3.4 | Channel names in subscription and missed-message notices | Remove slot-number guesswork. |
| v0.3.5 | Persistent DM cache and catch-up cursors, dynamic hashtag subscription, 10-record history, STOP | Preserve progress through restart and simplify channel registration. |
| v0.3.6 | Local clock setting and challenge-based remote synchronization | Accurate expiration and remote write validation after clock loss. |
| v0.3.7 | Per-channel explicit/Favorites/whitelist policy and remote ACL management | Make private channel deployment simpler without opening archives to community users. |
| v0.3.8 | Shared RAM observation tier, demand-driven base telemetry, passive fallback, separate DM inactivity, 2-packet default replay batch, remote Favorite/name grants and one-step hashtag enrollment | Reduce unnecessary flash writes and potential replay traffic; avoid periodic flooding while retaining support for mobile stations and standard companions. |

## v0.3.8 design decision

A station heard recently may be outside coverage moments later, while a quiet station may still receive messages. MeshCore's standard path discovery is an encrypted base-telemetry request forced to flood; a matching response proves recent two-way reachability, not reception of somebody else's DM. A timeout is ambiguous (permission, congestion, radio coverage, or loss). No third-party ACK matching is claimed. A short destination hash may collide, and distinct encrypted retry packets cannot be reliably grouped by logical message.

All eligible opaque DM candidates initially occupy the existing 64-slot pool. At the observation deadline, retain flood candidates, multiple distinct staged candidates or those lacking recent confirmed reachability. A single direct candidate with recent positive evidence and no failed probe may be discarded. This deliberately trades possible missed-message recovery for lower flash and replay load. Identical ciphertext heard via multiple repeaters is deduplicated. No extra packet pool is allocated. Pending observations are volatile until promoted; old persisted records retain their schema. CHECK is per boot; only a successful tagged probe enables subsequent event-driven probes. No probes are sent periodically. Raw replay still OFF by default and must remain OFF on normal meshes; encrypted text and CLI share a packet type.

## Estimated utilization, not RF measurements

Default observation window 120 s, reachability freshness 180 s, per-user minimum probe interval 900 s, global gap 60 s, rolling limit 10 probe attempts per hour per continuously running bot, no automatic retry. Counters reset on reboot. One request can cover several candidates for a destination. A request may itself be a flood; a path response can also flood. The cap limits originated discovery transactions, not individual repeater retransmissions or LoRa duty cycle.

Illustration: if 30 subscribers were polled every 15 minutes, that would originate 120 probes/h. The 10/h budget permits at most 10/h (91.7% fewer originated probes compared with that hypothetical polling design). With 5 repeaters forwarding each request and response once, a successful two-leg probe can cause roughly 12 RF transmissions; 10 probes can cause roughly 120 transmissions versus 1,440 in the hypothetical periodic model. Actual path lengths, flood scope, losses, collisions, duplicates, spreading factor and payload length change airtime. Multiple bots multiply the budget; no inter-bot coordination yet. The previous passive-only version sent zero probes, so this feature **adds** probe traffic compared to v0.3.7. Net savings depend on avoided recovery traffic; they are not established. The automatic experimental raw replay batch decreases from 3 to 2 packets (33% fewer raw packets per full burst; notices and routing overhead excluded). If actual replay stays off, the benefit of probes is presence evidence and selective retention, not RF replay savings. Use `bot dm presence` to compare staged/promoted/discarded, probes, responses and timeouts. Lower the probe load or turn it off on busy meshes. Measure actual channel occupancy and retransmissions with an RF logger before claiming savings.
