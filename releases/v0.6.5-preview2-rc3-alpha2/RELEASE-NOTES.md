# RC3 Alpha 2 release notes

Based on community v0.6.5 Preview 2 RC2. Alpha 1 adds authenticated upload-only #net reporting, a bounded persistent 64-record spool, and NTP verification. Alpha 2 adds fixed browser USB controls for NET opt-in, regional suspension/resumption and diagnostics; existing provisioning retained. Existing community credentials are intended to be preserved by a compatible app-only upgrade.

Server requires the RC3 Alpha 1 NET integration and Alpha 2 setup assets; NET approval is separate from regional RF permission. Browser flashing uses Espressif's external utility, not an integrated APRSPH flasher.

Status: compilation reported successful; end-to-end hardware, browser flashing, upgrade compatibility, NET packet deduplication with legacy gateways and runtime RF behavior remain under evaluation. Heltec V4 only. Shared network worker may delay regional exchanges during slow NET uploads. Bounded spool may fill. NET off holds pending records and an in-flight upload may finish. Do not distribute as stable firmware. Source and build provenance should accompany any public release after review, including upstream licensing and notices.
