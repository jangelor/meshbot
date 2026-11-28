#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
[[ $EUID -eq 0 ]] || { echo 'Run as root (sudo bash install.sh).'; exit 1; }
DEST=/opt/meshnet
OLD_HASH='b932f1088285de9bf8a4a693872b01b2ea830a0609395b4f09e082db62f24001'
NEW_HASH='f419477359ef17043bb95dc40fed542438338aac40557b76be6988db6f5ca0c7'
[[ -f "$DEST/collector.py" && -f "$DEST/index.html" ]] || { echo 'STOP: Existing collector not found.'; exit 1; }
actual=$(sha256sum "$DEST/collector.py" | cut -d' ' -f1)
[[ "$actual" == "$OLD_HASH" || "$actual" == "$NEW_HASH" ]] || { echo 'STOP: Installed collector differs from the known baseline. Preserve it and review before replacing.'; echo "Installed collector SHA256: $actual"; exit 1; }
[[ $(sha256sum server/collector.py | cut -d' ' -f1) == "$NEW_HASH" ]] || { echo 'STOP: Package checksum mismatch.'; exit 1; }
python3 -m unittest discover -s tests -q
systemctl is-active --quiet meshnet || { echo 'STOP: meshnet service is not currently active.'; exit 1; }
backup=$(mktemp -d /root/meshnet-web-backup-XXXXXXXX)
cp -a "$DEST/collector.py" "$DEST/index.html" "$backup/"
echo "Previous files saved to $backup"
# Do not copy, modify or roll back the live database or configuration.
rollback(){
  echo "Update failed; restoring previous collector and page from $backup" >&2
  cp -a "$backup/collector.py" "$backup/index.html" "$DEST/"
  systemctl restart meshnet || true
}
trap 'rollback' ERR
install -m 644 server/collector.py "$DEST/collector.py"
install -m 644 server/index.html "$DEST/index.html"
systemctl restart meshnet
ok=0
for i in $(seq 1 15); do
  if curl -fsS --max-time 3 'http://127.0.0.1:8767/api/meshcore/net?view=month' > "$backup/health.json"; then ok=1; break; fi
  sleep 1
done
[[ "$ok" == 1 ]]
python3 - "$backup/health.json" <<'PY'
import json,sys
with open(sys.argv[1]) as f: d=json.load(f)
assert d['view']=='month' and 'days' in d and 'pages' in d
PY
curl -fsS --max-time 5 'http://127.0.0.1:8767/meshcore/net/' > "$backup/health.html"
grep -q 'APRSPH MESH Net' "$backup/health.html"
systemctl is-active --quiet meshnet
trap - ERR
echo 'APRSPH MESH Net web upgrade installed. Existing database and credentials were not replaced.'
echo "Rollback: cp -a '$backup/collector.py' '$backup/index.html' '$DEST/' && systemctl restart meshnet"
