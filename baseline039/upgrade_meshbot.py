#!/usr/bin/env python3
"""Upgrade v0.1, v0.2, v0.3, v0.3.1, v0.3.2, v0.3.3, v0.3.4 v0.3.5 or v0.3.6 or v0.3.7 or v0.3.8 in place; never flashes. Preserve existing channel schema."""
from pathlib import Path
import argparse, re, shutil, sys
from datetime import datetime
HERE=Path(__file__).resolve().parent
ENV='heltec_v4_companion_radio_ble'
def once(s,a,b):
    if s.count(a)!=1: raise RuntimeError('Unexpected source anchor: '+a)
    return s.replace(a,b,1)
def upgrade(source):
    d=source/'examples/companion_radio'; cpp=d/'MyMesh.cpp'; hp=d/'MyMesh.h'; bot=d/'MeshBot.h'; ini=source/'variants/heltec_v4/platformio.ini'
    c,h,b,v=[p.read_text() for p in (cpp,hp,bot,ini)]
    if 'CUSTOM_MESHBOT_V01' not in c or 'meshbot01' not in b or '0x4d423031' not in b: raise RuntimeError('Expected MeshBot source')
    if 'MeshBot v0.3.9' in b: raise RuntimeError('v0.3.9 already installed')
    prior38='MeshBot v0.3.8 online.' in b
    prior_remote=any(x in b for x in ('MeshBot v0.3.3 online.','MeshBot v0.3.4 online.','MeshBot v0.3.5 online.','MeshBot v0.3.6 online.','MeshBot v0.3.7 online.','MeshBot v0.3.8 online.'))
    prior03='DMRecovery.h' in b
    if prior03 and (not any(x in b for x in ('MeshBot v0.3 online.','MeshBot v0.3.1 online.','MeshBot v0.3.2 online.','MeshBot v0.3.3 online.','MeshBot v0.3.4 online.','MeshBot v0.3.5 online.','MeshBot v0.3.6 online.','MeshBot v0.3.7 online.','MeshBot v0.3.8 online.')) or not (d/'DMRecovery.h').is_file() or c.count('meshbot.replayTick(')!=1 or c.count('meshbot.capture(')!=1):raise RuntimeError('Unexpected v0.3 source')
    if '_ad_hoc_relay_enabled || _prefs.isRepeatEn()' not in c or (not prior_remote and 'Error: local bot CLI only' not in c) or 'esp_ota_set_boot_partition(loader_partition)' in (d/'main.cpp').read_text(): raise RuntimeError('Unexpected relay/standalone configuration')
    anchor='[env:'+ENV+']\n'; seg=v.split(anchor,1)[1].split('\n[',1)[0]
    if 'MAX_GROUP_CHANNELS=40' not in seg or 'board_build.partitions' in seg: raise RuntimeError('Unexpected board config')
    if not re.search(r'^lib_ldf_mode\s*=',seg,re.M):v=once(v,anchor,anchor+'lib_ldf_mode = deep+\n')
    elif not re.search(r'^lib_ldf_mode\s*=\s*deep\+\s*$',seg,re.M):raise RuntimeError('Expected deep+ dependency mode')
    if '#include <Preferences.h>' not in c:c='#include <Preferences.h>\n'+c
    c=c.replace('meshbot.cli(', 'meshbot.handleBotCLI(')
    if c.count('meshbot.handleBotCLI(')!=1:raise RuntimeError('Missing CLI hook')
    old='_cli_rescue || !_serial || _serial->isConnected() || _mgr->getOutboundTotal() > 0);'
    new='_cli_rescue || !_serial || _mgr->getOutboundTotal() > 0,\n    _serial && _serial->isConnected());'
    if old in c:c=once(c,old,new)
    if not prior03:
        c=once(c,'meshbot.heard(*this, contact);','meshbot.heard(*this, contact, (path_len & 63) == 0);')
        c=once(c,'meshbot.dm(*this, from, text)','meshbot.dm(*this, from, text, pkt->isRouteFlood() && pkt->getPathHashCount() == 0 && !pkt->hasTransportCodes())')
        c=once(c,new,new+'''\n  meshbot.replayTick(_cli_rescue || !_serial || _mgr->getOutboundTotal() > 0,
        _serial && _serial->isConnected(), [this](uint8_t header,const uint8_t* data,uint16_t len) {
          mesh::Packet* pkt = obtainNewPacket();
          if (!pkt) return false;
          pkt->header = header; pkt->payload_len = len; pkt->path_len = 0;
          memcpy(pkt->payload, data, len);
          sendZeroHop(pkt);
          return true;
        });''')
        h=once(h,'  bool allowPacketForward(const mesh::Packet* packet) override;','  bool allowPacketForward(const mesh::Packet* packet) override;\n  mesh::DispatcherAction onRecvPacket(mesh::Packet* pkt) override;')
        c+='''\n// MeshBot v0.3: passive pre-routing tap; never changes normal RX processing.
    mesh::DispatcherAction MyMesh::onRecvPacket(mesh::Packet* pkt) {
      meshbot.capture(*pkt, self_id.pub_key[0], getRTCClock()->getCurrentTime());
      return BaseChatMesh::onRecvPacket(pkt);
    }
    '''
    # Replace the actual v0.1 guard, not the local handleCommand timestamp check.
    old_remote = """  const char* mb_remote = text;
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
  }"""
    new_remote="  if (meshbot.handleRemoteCLI(*this, from, text, sender_timestamp, getRTCClock()->getCurrentTime(), reply)) return;"
    if prior_remote:
        if c.count(new_remote)!=1 or old_remote in c:raise RuntimeError("Unexpected v0.3.3 remote hook")
    else:c=once(c,old_remote,new_remote)
    utc_helper='  uint32_t meshbotUTC() { return getRTCClock()->getCurrentTime(); }\n  void meshbotSaveChannels() { saveChannels(); }\n'
    clock_helpers=utc_helper+'  void meshbotSetUTC(uint32_t t) { getRTCClock()->setCurrentTime(t); }\n  void meshbotRandom(uint8_t* data, size_t n) { getRNG()->random(data,n); }\n'
    if any(x in b for x in ('MeshBot v0.3.6 online.','MeshBot v0.3.7 online.','MeshBot v0.3.8 online.')):
        if h.count(clock_helpers)!=1:raise RuntimeError('Unexpected v0.3.6 clock helpers')
    else:
        if 'MeshBot v0.3.5 online.' in b:
            if h.count(utc_helper)!=1:raise RuntimeError('Unexpected v0.3.5 clock helper')
        else:h=once(h,'public:\n  void savePrefs() {','public:\n'+utc_helper+'  void savePrefs() {')
        h=once(h,utc_helper,clock_helpers)
    if prior38:
        if c.count('meshbot.probeResponse(contact, data, len)')!=1 or c.count('meshbot.probeResponse(contact, extra, extra_len)')!=1 or h.count('bool meshbotProbe(')!=1 or h.count('void meshbotSaveContacts()')!=1:
            raise RuntimeError('Unexpected v0.3.8 probe hooks')
    else:
        # Hook only authenticated responses to our own tagged telemetry request.
        c=once(c,'void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {', 'void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {\n  if (meshbot.probeResponse(contact, data, len)) return;')
        c=once(c,'uint8_t extra_type, uint8_t* extra, uint8_t extra_len) {\n  if (extra_type == PAYLOAD_TYPE_RESPONSE', 'uint8_t extra_type, uint8_t* extra, uint8_t extra_len) {\n  if (extra_type == PAYLOAD_TYPE_RESPONSE && meshbot.probeResponse(contact, extra, extra_len)) return false;\n  if (extra_type == PAYLOAD_TYPE_RESPONSE')
        h=once(h,clock_helpers,clock_helpers+"""  void meshbotSaveContacts() { saveContacts(); }
  bool meshbotProbe(ContactInfo& recipient, uint32_t& tag, uint32_t& timeout) {
    // Match stock path-discovery: request base telemetry only, force flood, restore path.
    uint8_t data[9] = {REQ_TYPE_GET_TELEMETRY_DATA, 0xFE, 0, 0, 0, 0, 0, 0, 0};
    getRNG()->random(&data[5],4);
    uint8_t old=recipient.out_path_len; recipient.out_path_len=OUT_PATH_UNKNOWN;
    int rc=sendRequest(recipient,data,sizeof(data),tag,timeout); recipient.out_path_len=old;
    return rc!=MSG_SEND_FAILED;
  }
""")
    backup=source.parent/('before-v039-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'));backup.mkdir()
    paths=[cpp,hp,bot,ini]+([d/'DMRecovery.h'] if prior03 else [])
    for p in paths:shutil.copy2(p,backup/p.name)
    for name in ('firmware.bin','firmware-merged.bin','partitions.bin'):
        p=source/'.pio/build'/ENV/name
        if p.is_file():shutil.copy2(p,backup/name)
    try:
        for p,t in zip((cpp,hp,ini),(c,h,v)):p.write_text(t)
        for name in ('MeshBot.h','DMRecovery.h'):shutil.copy2(HERE/name,d/name)
    except Exception:
        for p in paths:shutil.copy2(backup/p.name,p)
        if not prior03 and (d/'DMRecovery.h').exists():(d/'DMRecovery.h').unlink()
        raise
    print('SUCCESS: v0.3.9 source installed. Backup:',backup)
    print('No radio flashed. Existing archive and channel ACL schema preserved.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=Path,default=Path.home()/'meshbot-v01-work/source')
    try:upgrade(p.parse_args().source.expanduser().resolve())
    except (OSError,RuntimeError,IndexError) as e:sys.exit('STOP: '+str(e))
