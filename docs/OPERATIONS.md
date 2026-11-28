# APRSPH MeshBot v0.4.1 alpha — operations addendum

The original [v0.3.9 operations manual](OPERATIONS-v039.md) is retained in full for CLI, setup, adaptive presence and hardware test details. Its earlier install instructions are superseded by the current README and strict installer. No change to the v0.3.9 file formats, radio hooks, clock synchronization, raw replay policy, or archive retrieval/ACK algorithms. This is a source-only experimental release.

## How it works

MeshBot runs as a companion on a dedicated Heltec V4/V4.3 radio. Radio settings must match the local mesh. Known contacts exchange ordinary encrypted DMs with the bot. Registered users may query candidate encrypted packets overheard by the bot. The bot does not decrypt third-party DM contents; short destination hashes can collide, a retry may occupy another slot, and a cached packet does not prove a missed message. The original sender timestamp is encrypted inside the packet. In normal deployment raw replay must remain off. Channel archives are different: the bot needs the channel key and stores decrypted messages locally. Obtain informed consent before capturing or archiving. Public hashtag subscription and private archive grants are handled by the original v0.3.9 permission logic. Favorites receive priority, but do not become administrators automatically.

Adaptive presence and retention are unchanged: one shared 64-entry packet pool, temporary observation tier, persistence for retained records with valid RTC, and event-driven basic telemetry only after the subscriber opts in via CHECK and responds. A successful probe indicates recent reachability, not message receipt. No periodic probing. Staged records, request queues and conversation context are volatile. Display timezone affects rendering only, never original UTC epochs or the remote CLI anti-replay clock.

The new English parser has a fixed vocabulary and extracts recognized intent, exact one-word channel name or numeric slot, and quantities one through ten. It does not perform general AI inference, translate text, summarize third-party DMs, or accept natural-language admin mutations. Multiword/ambiguous channels should be specified by their numeric slot. The existing command dispatcher remains authoritative. A conversation follows a single last authorized channel, keyed by the full station public key, valid for ten minutes. Access and channel fingerprint are checked before follow-up; listing scopes are rechecked at transmission. An unrelated message is left for normal companion handling, while recognized questions or explicit requests get a concise response when feasible.

## DM examples

| Ordinary DM | Result |
|---|---|
| Are you online? | PING |
| How does this work? | INFO |
| Can I join your service? | JOIN; welcome or registration outcome |
| Did I miss any messages? | BACKLOG; candidate DM packet count and authorized channel estimates |
| Did I miss anything in Family? | Estimate for authorized, subscribed Family channel |
| What groups are available? | GROUPS; authorized archives, no private names leaked to guests |
| What can you do? | HELP |
| HELP CATCHUP | Preserved detailed topic help |
| Can you send me the last five messages from Family? | LAST Family 5, newest first; no cursor movement |
| Send me the latest three from this group | LAST on remembered authorized channel |
| Catch me up on #meshcoreph | CATCHUP; newest first, ACK-safe progress |
| MORE / More please | Continue previous CATCHUP, not LAST |
| STOP | Cancel own current retrieval and pending request; already queued RF packet may still arrive |
| Do I have any private messages? | MAIL; status only |
| Please resend my missed DMs | MAIL RETRY; gated by operator policy, direct local activity and eligibility; controlled experiments only |
| CHECK | Existing basic telemetry opt-in and reachability check; repeat after reboot |
| SUBSCRIBE #meshcoreph | Existing dynamic hashtag subscription/enrollment policies |

When no notification subscription exists, no meaningful missed-message estimate is available even with archive access. Use LAST or subscribe. Never interpret zero as proof of no missed messages. For topic names or exact commands, use the original syntax. English questions that cannot be mapped may return a short HELP suggestion. No automatic affirmative reply interprets an administrative approval; YES/NO require exact request ID and authorized admin key. Commands in the ordinary DM interface do not grant remote CLI privileges.

## Queue and diagnostics

One active job, six pending requests, at most four admitted for non-priority users when reserve is needed, two reserved priority places. One pending request per full public key. Priority is reevaluated at dispatch; when eligible community work is waiting, two consecutive priority dispatches are allowed before a community request. No preemption of active delivery. Three-minute pending expiration, 15-second per-context request cooldown plus the inherited global guest/service throttle (up to 30 seconds), 5-second initial delay and 10-second ordinary transmission interval. An automatic recovery or channel notice may be delayed by sustained requests. The queue does not send a separate busy acknowledgment; this conserves airtime. Full/duplicate/expired requests are recorded locally. Pending requests and context do not survive reboot. STOP cancels only the requesting key's queued request and own active ordinary job; it is not a global raw replay cancellation. `bot off` clears transient requests/context. Existing probe/replay policies are unaffected.

| CLI | Meaning |
|---|---|
| bot status | v0.4.1 and archive status |
| bot queue | Pending count, current job, ACK, RF and BLE gate state |
| bot stats | Cumulative queued, full, expired, unknown, pending, TX, ACK and timeout counts (since reboot) |
| bot last / bot log | Latest diagnostic event |
| bot log 1 | Previous event; offset 0–19 |
| bot errors / bot errors 1 | Latest or previous error event |
| bot debug | Existing counters |
| bot dm debug / bot dm presence | Existing capture/replay/presence counters |
| bot storage / bot memory | Existing filesystem and heap diagnostics |
| bot timezone +08:00 | Set fixed display offset (preserved v0.3.9) |

Diagnostic logs store outcome strings, time since boot and two-byte key prefixes; these prefixes are not unique identities. No text of incoming requests or archived messages is logged. Read-only remote access to the new diagnostics is subject to the existing authenticated Remote CLI dual gate. No new remote write commands. Error replies can be lost; logs cannot prove remote receipt except for the ordinary bot's matched RF ACKs. Raw replay counters only mean queued transmissions, not confirmed delivery.

## Verification and RF testing

First compile and record the firmware's RAM, flash and runtime heap report. This layer adds fixed RAM structures for six requests, twelve contexts, twenty events and small counters; actual target fit has not been measured. Test PING, HELP CATCHUP, INFO, GROUPS and BACKLOG before enabling any optional archive or probe changes. Use a private test channel to validate newest-first LAST, CATCHUP, STOP, reboot/resume and display offset. Confirm a non-authorized contact receives a generic error without private data. Run concurrent requests; inspect bot queue, bot stats and bot errors. Test pending requests when a grant changes before dispatch. Compare v0.3.9 behavior using the retained operations manual. Keep raw replay OFF on the general mesh; packet type ambiguity means replay is limited to isolated controlled consenting radio tests with remote CLI permissions disabled. No production reliability or airtime savings are claimed.
