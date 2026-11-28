import tempfile, unittest, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from baseline039.upgrade_meshbot import upgrade
OLD_REMOTE = '  const char* mb_remote = text;\n  while (*mb_remote == \' \') mb_remote++;\n  if (strlen(mb_remote) > 4 && mb_remote[2] == \'|\') mb_remote += 3;\n  while (*mb_remote == \' \') mb_remote++;\n  if (!strncmp(mb_remote, "bot", 3) && (!mb_remote[3] || mb_remote[3] == \' \')) {\n    // Preserve CLI correlation prefix if supplied; do not reply to unauthorized stations.\n    if (from.isRemoteCLIAllowed()) {\n      if (strlen(text)>4 && text[2]==\'|\') { memcpy(reply,text,3); strcpy(reply+3,"Error: local bot CLI only"); }\n      else strcpy(reply,"Error: local bot CLI only");\n    }\n    return;\n  }'
NEW_REMOTE = '  if (meshbot.handleRemoteCLI(*this, from, text, sender_timestamp, getRTCClock()->getCurrentTime(), reply)) return;'
class UpgradeTest(unittest.TestCase):
 def test_both_versions(self):
  for old in (True,False):
   with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)/'source';d=root/'examples/companion_radio';d.mkdir(parents=True)
    (d/'MyMesh.h').write_text('  bool allowPacketForward(const mesh::Packet* packet) override;\npublic:\n  void savePrefs() {')
    (d/'MeshBot.h').write_text('meshbot01 0x4d423031')
    (d/'main.cpp').write_text('')
    (d/'MyMesh.cpp').write_text('''// CUSTOM_MESHBOT_V01
void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {
}
uint8_t extra_type, uint8_t* extra, uint8_t extra_len) {
  if (extra_type == PAYLOAD_TYPE_RESPONSE
'''+OLD_REMOTE+'''
return _ad_hoc_relay_enabled || _prefs.isRepeatEn();
meshbot.heard(*this, contact);
if (meshbot.dm(*this, from, text)) return;
return meshbot.'''+('cli' if old else 'handleBotCLI')+'''(*this, command, reply);
meshbot.loop(*this, [this](){ return getRTCClock()->getCurrentTimeUnique(); },
    '''+('_cli_rescue || !_serial || _serial->isConnected() || _mgr->getOutboundTotal() > 0);' if old else '_cli_rescue || !_serial || _mgr->getOutboundTotal() > 0,\n    _serial && _serial->isConnected());'))
    v=root/'variants/heltec_v4';v.mkdir(parents=True);(v/'platformio.ini').write_text('[env:heltec_v4_companion_radio_ble]\n'+('' if old else 'lib_ldf_mode = deep+\n')+' -D MAX_GROUP_CHANNELS=40\n')
    upgrade(root);s=(d/'MyMesh.cpp').read_text();self.assertIn('meshbot.replayTick',s);self.assertIn('BaseChatMesh::onRecvPacket(pkt)',s);self.assertIn('meshbot.handleBotCLI',s);self.assertEqual(s.count(NEW_REMOTE),1);self.assertNotIn(OLD_REMOTE,s);self.assertTrue((d/'DMRecovery.h').exists());self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),1)
    with self.assertRaises(RuntimeError):upgrade(root)
    def oldcpp(s):
     return s.replace('\n  if (meshbot.probeResponse(contact, data, len)) return;','').replace('  if (extra_type == PAYLOAD_TYPE_RESPONSE && meshbot.probeResponse(contact, extra, extra_len)) return false;\n','')
    def oldheader(s):
     a=s.index('  void meshbotSaveContacts()');b=s.index('  void savePrefs()',a);return s[:a]+s[b:]
    # Simulate existing v0.3 patched source and check only headers are replaced.
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.2'))
    (d/'MyMesh.cpp').write_text(oldcpp(s).replace(NEW_REMOTE,OLD_REMOTE))
    (d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()).replace('  uint32_t meshbotUTC() { return getRTCClock()->getCurrentTime(); }\n  void meshbotSaveChannels() { saveChannels(); }\n  void meshbotSetUTC(uint32_t t) { getRTCClock()->setCurrentTime(t); }\n  void meshbotRandom(uint8_t* data, size_t n) { getRNG()->random(data,n); }\n',''))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),2)
    with self.assertRaises(RuntimeError):upgrade(root)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.3'))
    (d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()).replace('  uint32_t meshbotUTC() { return getRTCClock()->getCurrentTime(); }\n  void meshbotSaveChannels() { saveChannels(); }\n  void meshbotSetUTC(uint32_t t) { getRTCClock()->setCurrentTime(t); }\n  void meshbotRandom(uint8_t* data, size_t n) { getRNG()->random(data,n); }\n',''))
    (d/'MyMesh.cpp').write_text(oldcpp(s))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),3)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.4'))
    (d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()).replace('  uint32_t meshbotUTC() { return getRTCClock()->getCurrentTime(); }\n  void meshbotSaveChannels() { saveChannels(); }\n  void meshbotSetUTC(uint32_t t) { getRTCClock()->setCurrentTime(t); }\n  void meshbotRandom(uint8_t* data, size_t n) { getRNG()->random(data,n); }\n',''))
    (d/'MyMesh.cpp').write_text(oldcpp(s))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),4)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.5'))
    (d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()).replace('  void meshbotSetUTC(uint32_t t) { getRTCClock()->setCurrentTime(t); }\n  void meshbotRandom(uint8_t* data, size_t n) { getRNG()->random(data,n); }\n',''))
    (d/'MyMesh.cpp').write_text(oldcpp(s))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),5)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.6'))
    (d/'MyMesh.cpp').write_text(oldcpp(s));(d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),6)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.7'))
    (d/'MyMesh.cpp').write_text(oldcpp(s));(d/'MyMesh.h').write_text(oldheader((d/'MyMesh.h').read_text()))
    upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),7)
    (d/'MeshBot.h').write_text((d/'MeshBot.h').read_text().replace('MeshBot v0.3.9','MeshBot v0.3.8'))
    before=(d/'MyMesh.h').read_text();upgrade(root);self.assertEqual((d/'MyMesh.cpp').read_text(),s);self.assertEqual((d/'MyMesh.h').read_text(),before);self.assertEqual(len(list(Path(tmp).glob('before-v039-*'))),8)
if __name__=='__main__':unittest.main()
