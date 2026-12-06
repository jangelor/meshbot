#!/usr/bin/env python3
"""Baseline-checked V3 hotspot candidate. Never uploads or flashes."""
import argparse, hashlib, json, pathlib, shutil, sys, datetime
P=pathlib.Path
ROOT=P(__file__).resolve().parent
ENV='heltec_v3_meshbridge_hotspot_pilot'

def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def fail(s): raise SystemExit('STOP: '+s)
def replace_once(s,old,new):
    if s.count(old)!=1: fail('Unexpected source anchor')
    return s.replace(old,new,1)
def run(source,apply=False):
    source=P(source).expanduser().resolve()
    baseline=json.loads((ROOT/'baseline.json').read_text())
    for name,expected in baseline.items():
        p=source/name
        if not p.is_file() or sha(p)!=expected: fail('Baseline mismatch: '+name+'; use the public RC3 Alpha 2 source, not the private gateway.')
    if not (source/'merge-bin.py').is_file(): fail('Full original build tree required: merge-bin.py')
    if not any((source/name).is_file() and b'Permission is hereby granted' in (source/name).read_bytes() for name in ('LICENSE','license.txt')):
        fail('Full original MIT licence required: LICENSE or license.txt')
    local=source/'examples/companion_radio/NetGatewayConfig.local.h'
    # An exact hash pins the inspected credential-free RC2 header; RC3 did not modify it.
    if not local.is_file() or sha(local)!='6d0d8553a83d3c3cd30bb3e5e41b21dccab0b7e5e8efbca0daa742f7cde7861b':
        fail('Public configuration header mismatch; review locally for credential-free defaults. Do not share the header.')
    if (source/'platformio.local.ini').exists() and (source/'platformio.local.ini').read_text().strip():
        fail('Nonempty platformio.local.ini requires review for flags and credentials; use a clean copy.')
    p=source/'examples/companion_radio/MyMesh.cpp'
    s=p.read_text()
    s=replace_once(s,'  return _ad_hoc_relay_enabled || _prefs.isRepeatEn();','''#ifdef APRSPH_V3_HOTSPOT_PILOT
  return false; // pilot does not relay other stations' traffic
#else
  return _ad_hoc_relay_enabled || _prefs.isRepeatEn();
#endif''')
    v=source/'variants/heltec_v3/platformio.ini'
    ini=v.read_text().rstrip()+'\n\n'+(ROOT/'environment.ini').read_text()
    part=source/'partitions-aprsph-v3-pilot.csv'
    if part.exists(): fail('Pilot partition file already exists; do not apply twice.')
    changes={p:s,v:ini,part:(ROOT/'partitions-aprsph-v3-pilot.csv').read_text()}
    print('Public RC3 Alpha 2 baseline OK; server-authorized regional route profile; no credentials printed.')
    if not apply:
        print('Check only; no changes made.');return
    backup=source.parent/('before-v3-pilot-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    backup.mkdir(mode=0o700)
    for f,body in changes.items():
        if f.exists():
            q=backup/f.relative_to(source);q.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(f,q)
    for f,body in changes.items(): f.write_text(body)
    manifest={str(f.relative_to(source)):sha(f) for f in changes}
    (source/'v3-pilot-patched.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print('Applied. Backup:',backup)
    print('Build environment:',ENV)
if __name__=='__main__':
    a=argparse.ArgumentParser();a.add_argument('--source',required=True);a.add_argument('--apply',action='store_true');n=a.parse_args();run(n.source,n.apply)
