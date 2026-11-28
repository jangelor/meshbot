# APRSPH MESH guide v2.3

Adds MESH Net to the saved 17 November 2026 v2.2 community guide. Preserves original page content, coverage information, contact form, logo reference, scripts, and appearance presets. Adds a radio-to-web flow, public net participation, UTC rollover, archive features, privacy guidance, practical use cases, project links and FAQ entries. No changes to MeshBot, Apache, collector or database. Gateway autonomous startup and dedicated incident dashboards are not described as validated features.

`index.html` is a full preview based on the saved v2.2 guide. Prefer `update.py` to patch the actual current live HTML, preserving any unrelated local edits. It stops if unique structural anchors are missing or the update has already been applied. It backs up outside the public web root by default in `/var/backups/aprsph-mesh/` and atomically replaces only the selected file.

## Deploy

Upload this directory to the server. Inspect the Apache vhost to identify the actual document root or alias for `/meshcore/`:

```
grep -nEi 'DocumentRoot|Alias.*meshcore' /etc/apache2/sites-available/aprsph.net.conf
find /var/www -type f -path '*/meshcore/index.html'
```

Pass the confirmed live HTML path to the script. Example only (replace path if different):

```
python3 update.py /var/www/html/meshcore/index.html --apply
```

To generate a non-destructive preview first:

```
python3 update.py /path/to/meshcore/index.html --output /tmp/mesh-guide-preview.html
```

If needed, restore the exact backup printed by the installer, preserving metadata with `cp -p BACKUP LIVE_INDEX`. No service restart should be needed for a static HTML page. Hard refresh https://aprsph.net/meshcore/ and test the MESH Net links and themes on desktop/mobile. The MESH Net archive feature descriptions assume the separately provided Net website v2 has been deployed. If not, install that update first.

Validation: HTML structure, all original element IDs and scripts, appearance options, inserted links, JavaScript syntax, exact backup, atomic install, duplicate-install rejection and missing-anchor rejection. Live website could not be fetched in the development environment; no live changes performed, browser appearance and live paths not verified.
