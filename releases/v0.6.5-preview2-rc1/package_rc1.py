#!/usr/bin/env python3
"""Validate locally built artifacts and create an invited RC1 distribution ZIP.
Does not flash, upload, or modify the source tree. Standard library only.
"""
import argparse
import hashlib
from pathlib import Path
import zipfile

EXPECTED = '6d0d8553a83d3c3cd30bb3e5e41b21dccab0b7e5e8efbca0daa742f7cde7861b'
BASE = 'meshbot-v065-preview2-rc1-heltec-v4'

def sha(data):
    return hashlib.sha256(data).hexdigest()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, required=True)
    p.add_argument('--output', type=Path, default=Path.home()/'Downloads'/'meshbot-preview2-rc1-invited.zip')
    a = p.parse_args()
    src = a.source.expanduser()
    if sha((src/'examples/companion_radio/NetGatewayConfig.local.h').read_bytes()) != EXPECTED:
        raise SystemExit('STOP: public configuration template mismatch. Do not distribute.')
    build = src/'.pio/build/heltec_v4_companion_radio_ble'
    app = (build/'firmware.bin').read_bytes()
    merged = (build/'firmware-merged.bin').read_bytes()
    boot = (build/'bootloader.bin').read_bytes()
    parts = (build/'partitions.bin').read_bytes()
    for data, offset, name in [(boot,0,'bootloader'),(parts,0x8000,'partitions'),(app,0x10000,'application')]:
        if not data or merged[offset:offset+len(data)] != data:
            raise SystemExit(f'STOP: merged image does not match current {name} at expected offset {offset:#x}.')
    if app[0] != 0xe9 or merged[0] != 0xe9 or len(merged) > 16*1024*1024:
        raise SystemExit('STOP: unexpected ESP32 image format or size.')
    artifacts = {BASE+'-merged.bin':merged,BASE+'-app.bin':app}
    checksums = ''.join(f'{sha(data)}  {name}\n' for name,data in artifacts.items())
    guide = Path(__file__).with_name('QUICKSTART.md').read_bytes()
    out = a.output.expanduser()
    with zipfile.ZipFile(out, 'x', compression=zipfile.ZIP_DEFLATED) as z:
        for name,data in artifacts.items():
            z.writestr(name,data)
        z.writestr('SHA256SUMS.txt',checksums)
        z.writestr('QUICKSTART.md',guide)
    print('PASS: public configuration header matches; merged image contains current bootloader, partitions and app at expected offsets.')
    print(checksums.rstrip())
    print(f'Created: {out}')
    print('Not a complete credential audit or hardware validation. Review before distribution.')

if __name__ == '__main__':
    main()
