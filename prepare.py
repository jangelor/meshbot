#!/usr/bin/env python3
"""Prepare a fresh pinned upstream checkout, then apply the cumulative MeshBot patch. Never flashes."""
import argparse, subprocess, sys
from pathlib import Path
from upgrade_meshbot import upgrade
PIN='81dbae592ffad40b4212bc0b37e82b38da08f4bc'
ROOT=Path(__file__).resolve().parent

def run(*args):
    subprocess.run([str(a) for a in args],check=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--work',type=Path,default=Path.home()/'meshbot-build-v041')
    args=p.parse_args(); work=args.work.expanduser().resolve(); source=work/'source'
    if work.exists(): raise RuntimeError(f'Work directory already exists: {work}; choose a new --work.')
    if ROOT==work or ROOT in work.parents: raise RuntimeError('Keep build directory outside the release repository.')
    work.mkdir(parents=True)
    run('git','clone','https://github.com/meshcore-dev/MeshCore.git',source)
    run('git','-C',source,'checkout','--detach',PIN)
    for script in ('relay_cli_patch.py','patch_meshbot.py'):
        run(sys.executable,ROOT/'bootstrap'/script,source)
    run(sys.executable,ROOT/'baseline039'/'upgrade_meshbot.py','--source',source)
    upgrade(source)
    print('Prepared source:',source)
    print('Next: python -m platformio run -d',source,'-e heltec_v4_companion_radio_ble')
    print('No device flashed.')
if __name__=='__main__':
    try:main()
    except (OSError,RuntimeError,subprocess.CalledProcessError) as e:sys.exit('STOP: '+str(e))
