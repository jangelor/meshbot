import tempfile, unittest, sys, shutil
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from upgrade_meshbot import upgrade, HERE, NAMES
from baseline039.upgrade_meshbot import upgrade as upgrade039
from test_upgrade import OLD_REMOTE
class StrictUpgrade(unittest.TestCase):
 def create039(self,root):
    d=root/'examples/companion_radio';d.mkdir(parents=True)
    (d/'MyMesh.h').write_text('  bool allowPacketForward(const mesh::Packet* packet) override;\npublic:\n  void savePrefs() {')
    (d/'MeshBot.h').write_text('meshbot01 0x4d423031');(d/'main.cpp').write_text('')
    (d/'MyMesh.cpp').write_text('''// CUSTOM_MESHBOT_V01
void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {
}
uint8_t extra_type, uint8_t* extra, uint8_t extra_len) {
  if (extra_type == PAYLOAD_TYPE_RESPONSE
'''+OLD_REMOTE+'''
return _ad_hoc_relay_enabled || _prefs.isRepeatEn();
meshbot.heard(*this, contact);
if (meshbot.dm(*this, from, text)) return;
return meshbot.handleBotCLI(*this, command, reply);
meshbot.loop(*this, [this](){ return getRTCClock()->getCurrentTimeUnique(); },
    _cli_rescue || !_serial || _mgr->getOutboundTotal() > 0,
    _serial && _serial->isConnected());''')
    v=root/'variants/heltec_v4';v.mkdir(parents=True);(v/'platformio.ini').write_text('[env:heltec_v4_companion_radio_ble]\nlib_ldf_mode = deep+\n -D MAX_GROUP_CHANNELS=40\n')
    upgrade039(root);return d,v/'platformio.ini'
 def test_exact_and_mixed(self):
  for mixed in (False,True):
   with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)/'source';d,ini=self.create039(root);cpp=d/'MyMesh.cpp';hp=d/'MyMesh.h';before=(cpp.read_bytes(),hp.read_bytes(),ini.read_bytes())
    if mixed:
     backup=root.parent/'before-v04-test';backup.mkdir()
     for p in (cpp,hp,ini,d/'MeshBot.h',d/'DMRecovery.h'):shutil.copy2(p,backup/p.name)
     (d/'MeshBot.h').write_text('MeshBot v0.4 online.');(d/'DMRecovery.h').write_text('wrong');(d/'Conversation.h').write_text('old')
    upgrade(root);self.assertEqual((cpp.read_bytes(),hp.read_bytes(),ini.read_bytes()),before)
    for n in NAMES:self.assertEqual((d/n).read_bytes(),(HERE/n).read_bytes())
    upgrade(root);self.assertEqual(len(list(root.parent.glob('before-v041-*'))),1)
 def test_refuses_unknown_or_inconsistent(self):
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp)/'source';d,ini=self.create039(root)
   original=(d/'MeshBot.h').read_bytes();(d/'MeshBot.h').write_bytes(original+b'// modified')
   with self.assertRaises(RuntimeError):upgrade(root)
   self.assertEqual((d/'MeshBot.h').read_bytes(),original+b'// modified');(d/'MeshBot.h').write_bytes(original)
   cpp=d/'MyMesh.cpp';cpp.write_text(cpp.read_text().replace('meshbot.probeResponse(contact, data, len)','wrongProbe(contact, data, len)'))
   with self.assertRaises(RuntimeError):upgrade(root)
   self.assertFalse(list(root.parent.glob('before-v041-*')))
if __name__=='__main__':unittest.main()
