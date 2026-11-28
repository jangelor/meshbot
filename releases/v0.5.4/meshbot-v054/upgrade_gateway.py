#!/usr/bin/env python3
"""Install v0.5.4 on the v0.5.3 standalone gateway. Does not flash."""
import argparse, hashlib, os, shutil, subprocess, sys, tempfile
from datetime import datetime
from pathlib import Path
HERE=Path(__file__).resolve().parent
ENV='heltec_v4_companion_radio_ble'
BASE={'GatewayMode.h':'157b13af9bb73322004af6a7f574ceec444457330a6faf1863c25949f0f1f4f0','NetGateway.h':'1cc50e731e34c1ca12d556de1c8568a4ecb21c867de72e0b0fa8f9cb786a6edf','NetSettings.h':'12067c666b67d526de54406b65283687760503e76439cac79b2d3b6806819ee5'}
FORCE=b'#define MESHBOT_FORCE_MAINTENANCE 1\n'
def sha(data):return hashlib.sha256(data).hexdigest()
def once(s,a,b):
    if s.count(a)!=1:raise ValueError('Unexpected source anchor: '+a[:120])
    return s.replace(a,b,1)
def replace(path,data,mode=0o644):
    fd,tmp=tempfile.mkstemp(prefix='.'+path.name+'.',dir=str(path.parent))
    try:
        with os.fdopen(fd,'wb') as f:f.write(data);os.fchmod(f.fileno(),mode)
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
def upgrade(source):
    source=source.resolve();d=source/'examples/companion_radio';main=d/'main.cpp';cpp=d/'MyMesh.cpp';bot=d/'MeshBot.h';local=d/'NetGatewayConfig.local.h'
    if not (source/'.git').is_dir():raise ValueError('Expected local git clone')
    for name,digest in BASE.items():
        data=(d/name).read_bytes()
        if name=='GatewayMode.h' and data.startswith(FORCE):data=data[len(FORCE):]
        if sha(data)!=digest:raise ValueError('Expected v0.5.3 baseline: '+name)
    if not local.is_file():raise ValueError('Private config missing')
    proc=subprocess.run(['git','-C',str(source),'ls-files','--error-unmatch','examples/companion_radio/NetGatewayConfig.local.h'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    if proc.returncode!=1:raise ValueError('Private header tracked or unable to verify')
    s=main.read_text();c=cpp.read_text();b=bot.read_text()
    for a in ('meshbotEarlyRecovery();','\n  meshbotPrepareStorage();','meshbotModeTick(meshbotGatewayUSB);','if(!meshbotGatewayMode()){','wifi_enabled = false; // v0.5.2'):
        if s.count(a)!=1:raise ValueError('Expected v0.5.3 mode hook: '+a)
    if 'MESHBOT_WIFI_EARLY' in s or 'esp_ota_set_boot_partition(loader_partition)' in s:raise ValueError('Expected standalone v0.5.3 main')
    if 'MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT' not in c or 'meshbotInstance().handleRemoteCLI' not in c:raise ValueError('Expected v0.5.3 PSRAM and remote hooks')
    # Add exact safe commands to both existing authenticated dispatcher and access classifier.
    read='!strcmp(cmd,"bot net wifi")'
    write='!strcmp(cmd,"bot net start")'
    r=read+' || !strcmp(cmd,"bot net health") || !strcmp(cmd,"bot net autostart")'
    w=write+' || !strcmp(cmd,"bot net restart") || !strcmp(cmd,"bot net autostart on") || !strcmp(cmd,"bot net autostart off")'
    c=once(once(c,read,r),write,w);b=once(once(b,read,r),write,w)
    a='  if(!strcmp(line,"meshbot net sync"))return netGateway.command("bot net sync",reply);'
    usb=('health','autostart','autostart on','autostart off','restart')
    c=once(c,a,a+'\n'+'\n'.join('  if(!strcmp(line,"meshbot net '+x+'"))return netGateway.command("bot net '+x+'",reply);' for x in usb))
    changes={cpp:c.encode(),bot:b.encode(),d/'GatewayMode.h':(HERE/'firmware/GatewayMode.h').read_bytes(),d/'NetGateway.h':(HERE/'firmware/NetGateway.h').read_bytes()}
    backup=source.parent/('before-net054-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'));backup.mkdir(mode=0o700)
    for p in (*changes,main,local,d/'NetSettings.h'):
        shutil.copy2(p,backup/p.name);(backup/p.name).chmod(0o600)
    for n in ('firmware.bin','firmware-merged.bin','partitions.bin','firmware.elf'):
        p=source/'.pio/build'/ENV/n
        if p.is_file():shutil.copy2(p,backup/n);(backup/n).chmod(0o600)
    try:
        for p,data in changes.items():replace(p,data)
    except Exception:
        for p in changes:replace(p,(backup/p.name).read_bytes())
        raise
    print('Installed v0.5.4; first boot maintenance, autostart opt-in.')
    print('Backup (private):',backup)
    print('Existing credentials, NVS, partitions and spool format retained. No radio flashed.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=Path,default=Path.home()/'meshbot-v01-work/source');a=p.parse_args()
    try:upgrade(a.source.expanduser())
    except (OSError,ValueError,IndexError) as e:sys.exit('STOP: '+str(e))
