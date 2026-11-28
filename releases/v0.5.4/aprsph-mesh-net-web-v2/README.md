# APRSPH MESH Net — appearance update v2

The revised header uses the existing MESH page’s Message Exchange through Signal Hopping expansion and Connecting families. Supporting communities. tagline. Navigation uses APRSPH Net/Logs, APRSPH MESH, Messenger, Archives, APRSThursday, Radiogram. No LINC references.

Display preferences: Messenger Light (default), Messenger Dark, High Contrast, Warm / Low Glare, Follow device, Original Forest. The palette and browser storage key are drawn from the saved APRSPH MESH webpage; changing the appearance in either MESH page also updates the other page on the same origin. Time zone choices: Philippine time, UTC, device local time, Japan, Singapore, London, US Eastern and Pacific. All displayed timestamps change immediately; dates and monthly aggregation remain UTC. Preferences persist in local storage when available.

If the previous archive dashboard is already installed, copy this folder to the server and run `bash install_appearance.sh` as root. It backs up index.html, replaces it atomically and verifies the served page without restarting MeshNet. If the archive API is missing, use the included full `bash install.sh` instead. No changes to credentials, database, gateway or Apache configuration. Hard refresh the website to verify.

# APRSPH MESH Net — dashboard upgrade

## What changes

- APRSPH MESH Net branding, using the existing `/meshcore/aprsph-logo.png` logo. The logo is served by the existing website, not duplicated in this package.
- Responsive dashboard with station and message totals, listener counts, daily and monthly archive views, per-day activity tiles, case-insensitive station name/callsign substring search, newest/oldest ordering, and 50-message pagination.
- Expandable reception details, project navigation, and intended purposes: daily check-ins, network experimentation, contingency communications and EmComm exercises. Public logging notice included.
- UTC periods, Philippine-time message timestamps, midnight UTC/8 AM PHT rollover. Current daily view follows UTC rollover on page 1. Historical periods remain selected. Auto-refresh runs on page 1 every 30 seconds while the page is visible.
- Existing `GET /api/meshcore/net` daily JSON contract unchanged. New features are opt-in via `view=day` or `view=month` on that same endpoint. No changes to `/api/meshcore/ingest`, token authentication, database schema, service configuration, or firmware. HEAD requests now supported for GET resources.

## Deploy on APRSPH

Copy the entire extracted directory to the server, e.g. `/root/aprsph-mesh-net-web`, then run:

```bash
cd /root/aprsph-mesh-net-web
bash install.sh
```

The script checks the known original collector checksum and runs the local regression tests. It backs up the two installed files, restarts only `meshnet.service`, checks the new monthly API and page, and attempts rollback if the update fails. If the installed collector differs from the expected version, it stops; review any local changes rather than bypassing the check. The live SQLite database and `/etc/meshnet/config.json` are not replaced. Keep the backup for rollback. A brief restart can interrupt uploads; existing gateway retry logic should handle temporary unavailability.

Verify:

```bash
curl -fsS 'https://aprsph.net/api/meshcore/net?view=month'
curl -I 'https://aprsph.net/meshcore/net/'
```

Open https://aprsph.net/meshcore/net/ and test sorting, search, monthly view, and the logo. If necessary, hard refresh the browser. Test an actual new RF message to confirm ingestion remains operational. Do not expose the ingestion token. The logo and project links use existing APRSPH paths; live availability of the logo and other paths is not verified by the package.

## API examples

- Legacy daily feed: `/api/meshcore/net?day=2026-11-28`
- Daily archive: `/api/meshcore/net?view=day&day=2026-11-28&order=oldest&page=2`
- Monthly archive: `/api/meshcore/net?view=month&month=2026-11`
- Callsign/name search: `/api/meshcore/net?view=month&month=2026-11&search=DV2XXR`

Search matches the parsed, self-reported displayed station name, not an authenticated callsign or the entire message. Monthly unique station totals count distinct casefolded names across the month; daily totals count them per UTC day. A monthly search counts matching messages and stations only. The station directory shows up to 200 names; search still covers all stored records in the chosen period. Each message displays up to 20 reception reports. Listener counts reflect distinct listeners reporting selected messages, not online status. Only configured public nets are available. No private DMs are included by this update.

## Testing

`python3 -m unittest discover -s tests -v` (10 tests): original deduplication, authentication, timestamp fallback and rollover; new daily/monthly filtering, search beyond 50 records, sorting, pagination, month boundaries, unauthorized net rejection, and HTTP HEAD. JavaScript syntax validated with Node. Browser execution was blocked in the development environment, so live visual and mobile checks remain necessary.

This is an experimental public community logger. Review data retention and moderation before broad rollout; there is no new emergency dispatch function, identity verification, private report access control or gateway heartbeat in this upgrade.
