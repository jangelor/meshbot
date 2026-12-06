#!/usr/bin/env python3
"""Package locally compiled fresh-install image; no credentials or source bundled."""
import argparse,hashlib,json,pathlib,struct,zipfile
P=pathlib.Path
root=P(__file__).resolve().parent
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--merged',required=True);p.add_argument('--out',default='~/Downloads/meshbridge-v3-hotspot-pilot.zip');a=p.parse_args()
s=P(a.source).expanduser().resolve();build=s/'.pio/build/heltec_v3_meshbridge_hotspot_pilot'
def stop(x):raise SystemExit('STOP: '+x)
def sha(b):return hashlib.sha256(b).hexdigest()
manifest=json.loads((s/'v3-pilot-patched.json').read_text())
for name,digest in manifest.items():
 if sha((s/name).read_bytes())!=digest:stop('Patched source changed: '+name)
if sha((s/'examples/companion_radio/NetGatewayConfig.local.h').read_bytes())!='6d0d8553a83d3c3cd30bb3e5e41b21dccab0b7e5e8efbca0daa742f7cde7861b':stop('Credential header changed')
for name,digest in json.loads((root/'baseline.json').read_text()).items():
 if name not in manifest and sha((s/name).read_bytes())!=digest:stop('Baseline changed: '+name)
app=(build/'firmware.bin').read_bytes();part=(build/'partitions.bin').read_bytes();merged=P(a.merged).expanduser().read_bytes()
if not (0<len(app)<=0x300000 and app[0]==0xe9):stop('Unexpected application size or header')
expected=[(1,2,0x9000,0x5000,b'nvs'),(1,0,0xe000,0x2000,b'otadata'),(0,0x10,0x10000,0x300000,b'app0'),(0,0x11,0x310000,0x300000,b'app1'),(1,0x82,0x610000,0x1f0000,b'spiffs')]
actual=[]
for i in range(0,len(part),32):
 b=part[i:i+32]
 if len(b)!=32 or b[:2]!=b'\xaa\x50':break
 _,t,st,off,size,label,flags=struct.unpack('<HBBII16sI',b);actual.append((t,st,off,size,label.split(b'\0')[0]))
if actual!=expected:stop('Unexpected partition table')
if len(merged)>0x800000 or not merged or merged[0]!=0xe9 or merged[0x8000:0x8000+len(part)]!=part or merged[0x10000:0x10000+len(app)]!=app:stop('Merged image layout does not match this build')
license=next(((s/name).read_bytes() for name in ('LICENSE','license.txt') if (s/name).is_file() and b'Permission is hereby granted' in (s/name).read_bytes()),b'')
if b'Permission is hereby granted' not in license:stop('Review upstream LICENSE manually')
files={'meshbridge-v3-hotspot-pilot-merged.bin':merged,'QUICKSTART.md':(root/'QUICKSTART.md').read_bytes(),'LICENSE-MeshCore.txt':license,'BUILD-NOTES.md':(root/'BUILD-NOTES.md').read_bytes()}
files['SHA256SUMS.txt']=''.join(sha(v)+'  '+k+'\n' for k,v in files.items()).encode()
out=P(a.out).expanduser();out.parent.mkdir(parents=True,exist_ok=True)
if out.exists():stop('Output exists; choose a new --out path')
with zipfile.ZipFile(out,'x',zipfile.ZIP_DEFLATED) as z:
 for k,v in files.items():z.writestr(k,v)
print('Fresh-install pilot package:',out)
print('Before distribution, review any third-party notices and confirm the build log; this script cannot prove the binary is free of embedded secrets or hardware-tested.')
