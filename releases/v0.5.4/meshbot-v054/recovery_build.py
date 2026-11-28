#!/usr/bin/env python3
"""Toggle forced maintenance in an installed v0.5.4 source; no flash writes."""
import argparse, sys
from pathlib import Path
from upgrade_gateway import HERE, replace
p=argparse.ArgumentParser(description=__doc__);p.add_argument('action',choices=['on','off']);p.add_argument('--source',type=Path,default=Path.home()/'meshbot-v01-work/source');a=p.parse_args()
try:
    path=a.source.expanduser()/'examples/companion_radio/GatewayMode.h';normal=(HERE/'firmware/GatewayMode.h').read_bytes();forced=b'#define MESHBOT_FORCE_MAINTENANCE 1\n'+normal
    if path.read_bytes() not in (normal,forced):raise ValueError('Unexpected GatewayMode.h; no changes made')
    replace(path,forced if a.action=='on' else normal)
    print('Forced maintenance recovery build' if a.action=='on' else 'Normal selectable mode build');print('Recompile and flash application only. No data erase.')
except (OSError,ValueError) as e:sys.exit('STOP: '+str(e))
