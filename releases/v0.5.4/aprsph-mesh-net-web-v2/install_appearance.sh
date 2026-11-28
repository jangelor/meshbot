#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
[[ $EUID -eq 0 ]] || { echo 'Run as root.'; exit 1; }
dest=/opt/meshnet/index.html
[[ -f "$dest" ]] || { echo 'STOP: dashboard not installed.'; exit 1; }
# Verify archive API is present; otherwise use full installer.
curl -fsS --max-time 5 'http://127.0.0.1:8767/api/meshcore/net?view=month' | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d.get("view")=="month" and "days" in d' || { echo 'STOP: Archive API not ready. Use bash install.sh instead.'; exit 1; }
backup=$(mktemp -d /root/meshnet-appearance-backup-XXXXXXXX)
cp -a "$dest" "$backup/index.html"
tmp=$(mktemp /opt/meshnet/.index.XXXXXXXX)
trap 'rm -f "$tmp"' EXIT
install -m 644 server/index.html "$tmp"
mv -f "$tmp" "$dest"
if ! curl -fsS --max-time 5 http://127.0.0.1:8767/meshcore/net/ > "$backup/health.html" || ! cmp -s server/index.html "$backup/health.html"; then
  echo 'Health check failed; restoring previous page.' >&2
  cp -a "$backup/index.html" "$dest"
  exit 1
fi
echo 'APRSPH MESH Net appearance updated. No service restart or database changes.'
echo "Backup: $backup/index.html"
