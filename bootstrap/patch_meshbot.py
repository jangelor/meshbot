#!/usr/bin/env python3
"""Patch a disposable standalone Heltec V4 relay-enabled companion source copy."""
from pathlib import Path
import argparse
import re
import shutil

HERE = Path(__file__).resolve().parent

def replace_once(s, old, new):
    if s.count(old) != 1:
        raise RuntimeError(f'Expected one source anchor, found {s.count(old)}: {old!r}')
    return s.replace(old, new, 1)

def after_signature(s, signature, insert):
    # Signatures may be line-wrapped by upstream or previous UI patches.
    pattern = re.compile(r'(' + signature + r'[^{}]*\{)')
    hits = list(pattern.finditer(s))
    if len(hits) != 1:
        raise RuntimeError(f'Unexpected function anchor {signature}: {len(hits)}')
    i = hits[0].end()
    return s[:i] + '\n' + insert + '\n' + s[i:]

def patch(source):
    folder = source / 'examples/companion_radio'
    cpp = folder / 'MyMesh.cpp'
    original = cpp.read_text()
    if 'CUSTOM_MESHBOT_V01' in original:
        raise RuntimeError('Already patched; use a fresh source copy.')
    h = (folder/'MyMesh.h').read_text()
    if '_ad_hoc_relay_enabled' not in h or '_ad_hoc_relay_enabled || _prefs.isRepeatEn()' not in original:
        raise RuntimeError('Expected existing ad hoc relay patch; use build_meshbot.py')
    s = replace_once(original, '#include "MyMesh.h"', '#include "MyMesh.h"\n#include "MeshBot.h"\n// CUSTOM_MESHBOT_V01\nstatic MeshBot meshbot;')
    s = after_signature(s, r'void MyMesh::onDiscoveredContact\(', '  meshbot.heard(*this, contact);')
    s = after_signature(s, r'void MyMesh::onMessageRecv\(', '  if (meshbot.dm(*this, from, text)) return;')
    s = after_signature(s, r'void MyMesh::onChannelMessageRecv\(', '  meshbot.channel(*this, findChannelIdx(channel), timestamp, getRTCClock()->getCurrentTime(), text);')
    s = after_signature(s, r'ContactInfo\*\s+MyMesh::processAck\(', '  if (ContactInfo* bot_recipient = meshbot.ack(*this, data)) return bot_recipient;')
    # Always reject remote administrative bot commands, even when sender_timestamp == 0.
    # Remote user requests are ordinary authenticated DMs, handled separately above.
    s = after_signature(s, r'void MyMesh::onCLICommandRecv\(', '''  const char* mb_remote = text;
  while (*mb_remote == ' ') mb_remote++;
  if (strlen(mb_remote) > 4 && mb_remote[2] == '|') mb_remote += 3;
  while (*mb_remote == ' ') mb_remote++;
  if (!strncmp(mb_remote, "bot", 3) && (!mb_remote[3] || mb_remote[3] == ' ')) {
    // Preserve CLI correlation prefix if supplied; do not reply to unauthorized stations.
    if (from.isRemoteCLIAllowed()) {
      if (strlen(text)>4 && text[2]=='|') { memcpy(reply,text,3); strcpy(reply+3,"Error: local bot CLI only"); }
      else strcpy(reply,"Error: local bot CLI only");
    }
    return;
  }''')
    s = replace_once(s, '  if (_prefs.getRadioPrefs()->handleCommand(', '''  if (!strncmp(command, "bot", 3) && (!command[3] || command[3]==' ')) {
    if (sender_timestamp != 0) { strcpy(reply,"Error: local bot CLI only"); return true; }
    return meshbot.cli(*this, command, reply);
  }
  if (_prefs.getRadioPrefs()->handleCommand(''')
    s = replace_once(s, '  BaseChatMesh::loop();', '''  BaseChatMesh::loop();
  meshbot.loop(*this, [this](){ return getRTCClock()->getCurrentTimeUnique(); },
    _cli_rescue || !_serial || _serial->isConnected() || _mgr->getOutboundTotal() > 0);''')
    shutil.copy2(HERE/'MeshBot.h',folder/'MeshBot.h')
    cpp.write_text(s)
    print('MeshBot hooks installed in', source)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source',type=Path)
    patch(ap.parse_args().source.expanduser().resolve())
