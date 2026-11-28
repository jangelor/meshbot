import unittest,tempfile,subprocess,sys
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import upgrade_gateway as u
MAIN='''#include "GatewayMode.h"
extern bool meshbotGatewayUSB(const char*,char*);
extern void meshbotPrepareStorage();
void setup(){
  meshbotEarlyRecovery();
  if(meshbotGatewayMode()){board.setInhibitSleep(true);meshbotPrepareGateway();}
  meshbotPrepareStorage();
  if(!meshbotGatewayMode()){
  bluetooth_interface.begin(BLE_NAME_PREFIX, the_mesh.getNodePrefs()->node_name, the_mesh.getBLEPin());
  }
  wifi_enabled = false; // v0.5.2: only NetGateway owns WiFi
}
void loop(){meshbotModeTick(meshbotGatewayUSB);the_mesh.loop();}
'''
CPP='''static void fake(){heap_caps_malloc(1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);meshbotInstance().handleRemoteCLI();}
static bool meshbotGatewayRemote(const char* cmd,char* reply){if(!strcmp(cmd,"bot net wifi") || !strcmp(cmd,"bot net sync") || !strcmp(cmd,"bot net start")){return netGateway.command(cmd,reply);}return false;}
bool meshbotGatewayUSB(const char* line,char* reply){
  if(!strcmp(line,"meshbot net sync"))return netGateway.command("bot net sync",reply);
  return false;
}
'''
BOT='''class MeshBot {
  static int remoteAccess(const char* cmd){if(!strcmp(cmd,"bot net wifi"))return 1;if(!strcmp(cmd,"bot net sync") || !strcmp(cmd,"bot net start"))return 2;return 0;}
};'''
class Upgrade(unittest.TestCase):
 def setUp(self):
  self.t=tempfile.TemporaryDirectory();self.src=Path(self.t.name)/'source';self.d=self.src/'examples/companion_radio';self.d.mkdir(parents=True);subprocess.run(['git','init','-q',str(self.src)],check=True)
  for name,data in {'GatewayMode.h':'mode53','NetGateway.h':'gateway53','NetSettings.h':'settings51','main.cpp':MAIN,'MyMesh.cpp':CPP,'MeshBot.h':BOT,'NetGatewayConfig.local.h':'private'}.items():(self.d/name).write_text(data)
  self.patch=patch.object(u,'BASE',{n:u.sha((self.d/n).read_bytes()) for n in u.BASE});self.patch.start()
 def tearDown(self):self.patch.stop();self.t.cleanup()
 def test_upgrade(self):
  u.upgrade(self.src);self.assertEqual((self.d/'main.cpp').read_text(),MAIN);c=(self.d/'MyMesh.cpp').read_text();b=(self.d/'MeshBot.h').read_text();self.assertIn('meshbot net autostart on',c);self.assertIn('bot net autostart on',b);self.assertIn('bot net health',b);self.assertNotIn('bot net token',b);self.assertEqual((self.d/'NetGatewayConfig.local.h').read_text(),'private');self.assertEqual((self.d/'NetSettings.h').read_text(),'settings51');backup=list(self.src.parent.glob('before-net054-*'))[0];self.assertEqual(backup.stat().st_mode&0o777,0o700);self.assertEqual((backup/'MyMesh.cpp').read_text(),CPP)
  with self.assertRaises(ValueError):u.upgrade(self.src)
 def test_forced_input(self):
  p=self.d/'GatewayMode.h';p.write_bytes(u.FORCE+p.read_bytes());u.upgrade(self.src);self.assertFalse(p.read_bytes().startswith(u.FORCE))
 def test_missing_storage_call(self):
  p=self.d/'main.cpp';p.write_text(MAIN.replace("\n  meshbotPrepareStorage();", ""))
  with self.assertRaisesRegex(ValueError,"meshbotPrepareStorage"):
   u.upgrade(self.src)
  self.assertEqual((self.d/'GatewayMode.h').read_text(),'mode53')
 def test_bad_source(self):
  (self.d/'MyMesh.cpp').write_text('unexpected')
  with self.assertRaises(ValueError):u.upgrade(self.src)
  self.assertEqual((self.d/'GatewayMode.h').read_text(),'mode53')
 def test_secrets_tracked(self):
  subprocess.run(['git','-C',str(self.src),'add','examples/companion_radio/NetGatewayConfig.local.h'],check=True)
  with self.assertRaises(ValueError):u.upgrade(self.src)
if __name__=='__main__':unittest.main()
