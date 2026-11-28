#include "stubs/common.h"
#define MESHBOT_GATEWAY_TEST 1
#include "../firmware/NetGateway.h"
#include <cassert>
static std::string cmd(NetGateway& g,const char* c){char out[150]{};assert(g.command(c,out));return out;}
static bool has(const std::string& s,const char* n){return s.find(n)!=std::string::npos;}
struct NetGatewayTest {
 static NetGateway::Work take(NetGateway& g,NetGateway::Op expected){NetGateway::Work w{};assert(g.work);assert(xQueueReceive(g.work,&w,0)==pdTRUE);assert(w.op==expected);return w;}
 static void result(NetGateway& g,NetGateway::Op expected,bool connected,bool clock=true,int code=0,bool driverFailed=false){auto w=take(g,expected);NetGateway::Result r{};r.op=w.op;r.slot=w.slot;strcpy(r.event,w.rec.event);r.wifi=connected?WL_CONNECTED:0;r.ntp=clock;r.code=code;r.driverFailed=driverFailed;r.phase=connected?NetGateway::NG_OK:NetGateway::NG_WIFI_FAIL;assert(xQueueSend(g.results,&r,0)==pdTRUE);g.tick();}
 static void run(){
   // Upgrade from a v0.5.3 trial; always boot safely into maintenance.
   meshbotSaveMode(true);meshbotModePut("v53",1);meshbotModePut("trial",1);meshbotModeBoot();assert(!meshbotGatewayMode());assert(nvs["trial"][0]==0);
   NetGateway g;assert(has(cmd(g,"bot net autostart"),"OFF"));
   assert(has(cmd(g,"bot net wifi ssid new network"),"staged"));assert(has(cmd(g,"bot net wifi pass secret password"),"staged"));
   assert(has(cmd(g,"bot net autostart on"),"Save valid"));assert(has(cmd(g,"bot net wifi connect"),"WiFi OFF"));assert(has(cmd(g,"bot net autostart on"),"ON"));
   assert(has(cmd(g,"bot net on"),"enabled"));MyMesh m;mesh::Packet pkt;g.receive(m,0,pkt,1,2,"TEST: a",-80);g.tick();assert(stubTaskStarts==0);assert(fs.size()==1);
   assert(has(cmd(g,"bot mode gateway"),"reboot in 15s"));meshbotModeBoot();assert(meshbotGatewayMode());meshbotPrepareGateway();
   NetGateway h;assert(has(cmd(h,"bot net status"),"spool 1/64 block 0"));h.tick();assert(!h.inflight);stubMillis+=4999;h.tick();assert(!h.inflight);stubMillis+=1;h.tick();assert(h.inflight&&stubTaskStarts==1);assert(nvs["trial"][0]==1);
   result(h,NetGateway::NG_CONNECT,true);assert(h.healthy&&h.inflight);uint32_t since=h.healthySince;
   // A successfully acknowledged upload preserves the healthy timer, deletes exactly one queued record.
   stubMillis+=1000;h.tick();assert(h.healthy&&h.healthySince==since);result(h,NetGateway::NG_UPLOAD,true,true,200);assert(fs.empty());assert(h.uploaded==1&&h.healthy);
   // Successful periodic probes no longer reset the 60-second trial timer.
   stubMillis+=29000;h.tick();assert(h.inflight&&h.healthy);result(h,NetGateway::NG_PROBE,true);assert(nvs["trial"][0]==1);
   stubMillis+=30000;h.tick();assert(h.inflight&&h.healthy);result(h,NetGateway::NG_PROBE,true);assert(nvs["trial"][0]==0&&nvs["proven54"][0]==1);assert(has(cmd(h,"bot mode"),"mode saved"));
   // Normal reset restores autonomous operation, with no need for BLE or manual start.
   meshbotModeBoot();assert(meshbotGatewayMode());meshbotPrepareGateway();NetGateway j;j.tick();stubMillis+=5000;j.tick();assert(j.inflight);result(j,NetGateway::NG_CONNECT,false,false);assert(j.connectFailures==1&&!j.inflight&&j.networkArmed);
   j.receive(m,0,pkt,1,2,"TEST: offline",-80);assert(fs.size()==1);stubMillis+=29999;j.tick();assert(!j.inflight);stubMillis+=1;j.tick();assert(j.inflight);result(j,NetGateway::NG_CONNECT,false,false);assert(j.connectFailures==2);stubMillis+=59999;j.tick();assert(!j.inflight);stubMillis+=1;j.tick();assert(j.inflight);result(j,NetGateway::NG_CONNECT,true);assert(j.connectFailures==0);
   // A normal reset during reconnection of a proven gateway does not force maintenance.
   assert(nvs["trial"][0]==1);meshbotModeBoot();assert(meshbotGatewayMode());meshbotPrepareGateway();NetGateway k;assert(has(cmd(k,"bot net status"),"spool 1/64"));k.tick();stubMillis+=5000;k.tick();result(k,NetGateway::NG_CONNECT,false,false,0,true);assert(k.driverFailed&&!k.networkArmed);stubMillis+=300000;k.tick();assert(!k.inflight);
   // A watchdog always returns to maintenance; queue and autostart preference survive.
   stubReset=ESP_RST_TASK_WDT;meshbotModeBoot();assert(!meshbotGatewayMode());NetGateway restored;assert(has(cmd(restored,"bot net status"),"spool 1/64"));assert(has(cmd(restored,"bot net autostart"),"ON"));restored.tick();assert(!restored.inflight);
   // A new unproven trial reset also falls back; physical recovery stays available.
   stubReset=ESP_RST_POWERON;meshbotSaveMode(true);meshbotModeBoot();meshbotPrepareGateway();NetGateway t;t.tick();stubMillis+=5000;t.tick();assert(t.inflight);meshbotModeBoot();assert(!meshbotGatewayMode());
   meshbotSaveMode(true);meshbotModeBoot();Serial.input="meshbot maintenance\n";meshbotEarlyRecovery();assert(!meshbotGatewayMode());
   // Verify work-stall fallback with pending queue, no erase.
   meshbotSaveMode(true);meshbotModeBoot();meshbotPrepareGateway();NetGateway z;z.tick();stubMillis+=5000;z.tick();assert(z.inflight);stubMillis+=90000;z.tick();assert(meshbotModeChanging()&&nvs["mode"][0]==0);assert(fs.size()==1);
   puts("PASS: migration, opt-in autostart, delayed boot, trial/probes, ACK, queue, normal reset, reconnect backoff, driver failure, watchdog, USB, stalled worker (mocks)");
 }
};
int main(){NetGatewayTest::run();}
