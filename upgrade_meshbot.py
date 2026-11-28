#!/usr/bin/env python3
"""Install v0.4.1 on verified v0.3.9 (or repair a mixed v0.4 over a verified v0.3.9 backup). Never flashes."""
from pathlib import Path
import argparse, hashlib, shutil, sys, re
from datetime import datetime
HERE=Path(__file__).resolve().parent
ENV='heltec_v4_companion_radio_ble'
BASE={'MeshBot.h':'6746c2ebf038fbd2fc8ebfa698155fa93e3e9976d9a154f6ac5b1ca8f1eead7f','DMRecovery.h':'d6516bb2e6054a4584db8dbce8275453412cd544ac105f34e06b44dd1ad5105b'}
NAMES=('MeshBot.h','DMRecovery.h','Conversation.h')
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None
def is039(d):
    return all(digest(d/n)==h for n,h in BASE.items())
def same(p,q):
    return p.is_file() and q.is_file() and p.read_bytes()==q.read_bytes()
def upgrade(source):
    source=Path(source).resolve(); d=source/'examples/companion_radio'; cpp=d/'MyMesh.cpp'; hp=d/'MyMesh.h'; ini=source/'variants/heltec_v4/platformio.ini'
    c,h,v=(p.read_text() for p in (cpp,hp,ini));b=(d/'MeshBot.h').read_text()
    # v0.3.9 changed only the service headers relative to v0.3.8. Never patch, strip or duplicate radio hooks.
    for anchor in ('meshbot.handleRemoteCLI(', 'meshbot.probeResponse(contact, data, len)', 'meshbot.probeResponse(contact, extra, extra_len)', 'meshbot.capture(', 'meshbot.replayTick(', 'meshbot.handleBotCLI(', 'meshbot.dm(', 'meshbot.heard('):
        if c.count(anchor)!=1:raise RuntimeError('Expected exactly one radio hook: '+anchor)
    for anchor in ('bool meshbotProbe(', 'void meshbotSaveContacts()', 'uint32_t meshbotUTC()', 'void meshbotSetUTC(', 'void meshbotRandom(', 'void meshbotSaveChannels()'):
        if h.count(anchor)!=1:raise RuntimeError('Missing or duplicate MyMesh helper: '+anchor)
    if 'CUSTOM_MESHBOT_V01' not in c or '_ad_hoc_relay_enabled || _prefs.isRepeatEn()' not in c or 'esp_ota_set_boot_partition(loader_partition)' in (d/'main.cpp').read_text():raise RuntimeError('Expected standalone MeshBot companion source')
    seg=v.split('[env:'+ENV+']\n',1)[1].split('\n[',1)[0]
    if 'MAX_GROUP_CHANNELS=40' not in seg or 'board_build.partitions' in seg or not re.search(r'^lib_ldf_mode\s*=\s*deep\+\s*$',seg,re.M):raise RuntimeError('Unexpected Heltec V4 build configuration')
    if all(same(d/n,HERE/n) for n in NAMES):
        print('v0.4.1 already installed; no changes.');return
    if not all(digest(HERE/'baseline039'/n)==x for n,x in BASE.items()):raise RuntimeError('Bundled baseline checksum mismatch')
    if is039(d):
        print('Verified original v0.3.9 headers (SHA-256).')
    else:
        if 'MeshBot v0.4 online.' not in b:raise RuntimeError('Not exact v0.3.9. Restore v0.3.9 or apply baseline039/upgrade_meshbot.py to an intact earlier source. No files changed.')
        previous=None
        for p in sorted(source.parent.glob('before-v04-*'),reverse=True):
            if is039(p) and same(cpp,p/'MyMesh.cpp') and same(hp,p/'MyMesh.h') and same(ini,p/'platformio.ini'):
                previous=p;break
        if previous is None:raise RuntimeError('Mixed v0.4 detected, but no matching original v0.3.9 backup with identical radio hooks. Restore the known-good source first. No files changed.')
        print('Verified v0.3.9 backup:',previous)
    backup=source.parent/('before-v041-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'));backup.mkdir()
    for p in (cpp,hp,ini,*[d/n for n in NAMES]):
        if p.is_file():shutil.copy2(p,backup/p.name)
    for n in ('firmware.bin','firmware-merged.bin','partitions.bin'):
        p=source/'.pio/build'/ENV/n
        if p.is_file():shutil.copy2(p,backup/n)
    try:
        for n in NAMES:shutil.copy2(HERE/n,d/n)
        if not all(same(d/n,HERE/n) for n in NAMES):raise RuntimeError('Installed file verification failed')
    except Exception:
        for n in NAMES:
            if (backup/n).is_file():shutil.copy2(backup/n,d/n)
            elif (d/n).exists():(d/n).unlink()
        raise
    print('SUCCESS: v0.4.1 installed on verified v0.3.9 baseline. Backup:',backup)
    print('Radio hooks unchanged. No radio flashed.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=Path,default=Path.home()/'meshbot-v01-work/source')
    try:upgrade(p.parse_args().source.expanduser())
    except (OSError,RuntimeError,IndexError) as e:sys.exit('STOP: '+str(e))
