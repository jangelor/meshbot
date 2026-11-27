# APRSPH MeshBot v0.3.6 Alpha

Source preview for the standalone Heltec V4 companion, based on MeshCore 1.18 pinned at `81dbae592ffad40b4212bc0b37e82b38da08f4bc`.

## Highlights

- Automatic priority registration from Favorite contacts; community JOIN and administrator approval.
- Passive encrypted DM cache and experimental bounded zero-hop replay.
- Optional dynamic hashtag archives, named subscription and backlog replies, five-message default and ten-message maximum retrieval.
- Flash-backed packet records, persistent attempt budgets and channel catch-up progress.
- Authenticated remote CLI and storage/heap diagnostics.
- Local `bot time <epoch>` and challenge-based remote `bot clock sync`.

## Read before deploying

This is an experimental prerelease, not a supported production service. Raw DM replay must stay OFF on the general mesh: ordinary text and remote CLI share an encrypted outer type. Test only with controlled consenting radios and remote CLI permissions disabled. Captured packets may belong to another station with the same short destination identifier; packet count is not unique message count, recovery attempts are not delivery confirmations, and replay is zero-hop only. Channel archives are plaintext on local flash. Persistent records are checksummed but not transactional, and may be lost through interrupted writes, filesystem corruption or hardware failure. Full backup/restore, multi-bot coordination and unused dynamic-channel expiry are deferred. Clock adjustments are forward-only; synchronize the clock before storage restoration.

Native regression tests and upgrade fixtures pass. The v0.3.6 ESP32 build and RF behavior have not been independently confirmed. Fresh bootstrap uses the original OLED UI. No firmware binaries are included. See the operations guide for installation, commands, and validation steps.
