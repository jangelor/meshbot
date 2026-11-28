#pragma once
// Optional ESP32-only sidecar. Included after MyMesh.h and MeshBot.h.
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <time.h>
#include "NetGatewayConfig.local.h"
#include "NetSettings.h"
#include "GatewayMode.h"

class NetGateway {
#ifdef MESHBOT_GATEWAY_TEST
  friend struct NetGatewayTest;
#endif
  enum { CAP=64, RESERVE=65536, MAX_JSON=2048 };
  struct Record {
    uint32_t magic, received, sent;
    char scope[65], packet[65], event[65];
    uint8_t hops, width; int16_t rssi, snrQ4;
    char path[2*MAX_PATH_SIZE+1], text[256];
    uint32_t crc;
  };
  enum Op { NG_UPLOAD, NG_CONNECT, NG_DISCONNECT, NG_SCAN, NG_PROBE };
  enum Phase { NG_NEVER, NG_ASSOCIATING, NG_WIFI_FAIL, NG_CLOCK_FAIL, NG_HTTPS_FAIL, NG_ACK_FAIL, NG_HTTP_FAIL, NG_OK, NG_OFFLINE, NG_SCANNED };
  struct AP { char name[33]; int rssi; };
  struct Work { int slot; Record rec; NetSettings cfg; Op op; };
  struct Result { int slot, code; char event[65]; Op op; Phase phase; int wifi,rssi,scanCount; bool ntp,driverFailed; char ip[16],ssid[33]; AP aps[8]; };
  NetSettings active{}, staged{};
  Result diag{}; AP scanList[8]{}; int scanCount=-2;
  bool holdWifi=true, networkArmed=false, dirty=false, configOK=false;
  bool autostart=false, bootEvaluated=false;
  uint32_t nextConnect=0, workSince=0;
  uint8_t connectFailures=0;
  static uint32_t retryDelay(uint8_t failures){return failures<=1?30000UL:failures==2?60000UL:failures==3?120000UL:300000UL;}
  void backoff(){if(connectFailures<4)connectFailures++;nextConnect=millis()+retryDelay(connectFailures);}
  void markWork(){inflight=true;workSince=millis();}
  void arm(){bootEvaluated=true;networkArmed=true;holdWifi=false;connectFailures=0;nextConnect=millis();probed=false;}
  // Driver state is owned by the worker task; driverFailed is published through Result.
  bool wifiDriverReady=false, wifiDriverInitFailed=false, driverFailed=false;
  uint32_t healthySince=0; bool healthy=false;
  uint32_t nextProbe=0; bool probed=false;
  uint32_t diagAt=0, lastSuccess=0; bool haveSuccess=false;
  static const char* phaseName(Phase p){switch(p){case NG_ASSOCIATING:return "joining";case NG_WIFI_FAIL:return "wifi-fail";case NG_CLOCK_FAIL:return "clock-fail";case NG_HTTPS_FAIL:return "https-fail";case NG_ACK_FAIL:return "ack-fail";case NG_HTTP_FAIL:return "http-fail";case NG_OK:return "ok";case NG_OFFLINE:return "offline";case NG_SCANNED:return "scan";default:return "not-tested";}}
  void makeScope(){String c=String(NET_NAME)+"\n"+NET_CHANNEL+"\n"+active.listener+"\n"+active.url;hash((const uint8_t*)c.c_str(),c.length(),scope);}
  bool loadSettings(){active.magic=0x4d4e3531u;bool ok=NetSettings::set(active.ssid,sizeof(active.ssid),NET_SSID)&&NetSettings::set(active.password,sizeof(active.password),NET_PASSWORD)&&NetSettings::set(active.url,sizeof(active.url),NET_URL)&&NetSettings::set(active.token,sizeof(active.token),NET_TOKEN)&&NetSettings::set(active.listener,sizeof(active.listener),NET_LISTENER)&&active.valid();staged=active;size_t n=prefs.getBytesLength("config51");if(n){NetSettings stored{};if(n!=sizeof(stored)||prefs.getBytes("config51",&stored,sizeof(stored))!=sizeof(stored)||!stored.valid())return false;active=stored;ok=true;}staged=active;return ok;}
  bool saveSettings(){if(!staged.valid()||(!active.sameScope(staged)&&(pending||!paused)))return false;if(prefs.putBytes("config51",&staged,sizeof(staged))!=sizeof(staged))return false;active=staged;dirty=false;configOK=true;makeScope();blocked=0;for(int i=0;i<CAP;i++)if(present[i]){Record r{};if(!read(i,r)||strcmp(r.scope,scope))blocked++;}return true;}
  bool configured()const{return configOK&&active.provisioned()&&NET_CA_PEM[0];}
  QueueHandle_t work=nullptr, results=nullptr;
  Preferences prefs;
  bool ready=false, attempted=false, paused=true, inflight=false;
  bool present[CAP]{}; int pending=0, cursor=0, lastHTTP=0, blocked=0;
  uint32_t accepted=0, dropped=0, errors=0, uploaded=0, nextTry=0;
  char scope[65]{};
  static void hex(const uint8_t* b,size_t n,char* out){for(size_t i=0;i<n;i++)snprintf(out+2*i,3,"%02x",b[i]);out[n*2]=0;}
  static void hash(const uint8_t* b,size_t n,char* out){uint8_t d[32];mesh::Utils::sha256(d,32,b,n);hex(d,32,out);}
  static uint32_t crc(const Record& r){const uint8_t* p=(const uint8_t*)&r;uint32_t h=2166136261u;for(size_t i=0;i<offsetof(Record,crc);i++)h=(h^p[i])*16777619u;return h;}
  static void filename(int s,char* p){snprintf(p,24,"/mbnet%02d.dat",s);}
  bool read(int s,Record& r){char p[24];filename(s,p);File f=SPIFFS.open(p,"r");bool ok=f&&f.size()==sizeof(r)&&f.read((uint8_t*)&r,sizeof(r))==sizeof(r);if(f)f.close();return ok&&r.magic==0x4d4e3031&&r.crc==crc(r);}
  bool init(){if(attempted)return ready;if(!SPIFFS.totalBytes())return false;attempted=true;
    if(!prefs.begin("mbnet01",false))return false;configOK=loadSettings();if(configOK)makeScope();uint8_t state=0;
    if(prefs.getBytesLength("enabled")==1)prefs.getBytes("enabled",&state,1);paused=state!=1||!configured();
    uint8_t autoFlag=0;if(prefs.getBytesLength("auto54")==1)prefs.getBytes("auto54",&autoFlag,1);autostart=autoFlag==1;
    for(int i=0;i<CAP;i++){char p[24];filename(i,p);if(SPIFFS.exists(p)){present[i]=true;pending++;Record r{};if(!read(i,r)||strcmp(r.scope,scope))blocked++;}}
    ready=true;return true;
  }
  // ASCII JSON escaping; valid UTF-8 from normal channel messages passes through.
  static void quote(String& s,const char* p){s+='"';for(;*p;p++){unsigned char c=*p;if(c=='"'||c=='\\'){s+='\\';s+=(char)c;}else if(c<32){char b[7];snprintf(b,sizeof(b),"\\u%04x",c);s+=b;}else s+=(char)c;}s+='"';}
  static String json(const Record& r,const NetSettings& c){String s; s.reserve(MAX_JSON);s="{\"version\":1,\"net\":";quote(s,NET_NAME);s+=",\"channel\":";quote(s,NET_CHANNEL);s+=",\"listener\":";quote(s,c.listener);s+=",\"packet_id\":";quote(s,r.packet);s+=",\"event_id\":";quote(s,r.event);s+=",\"received_utc\":";s+=String(r.received);s+=",\"sent_utc\":";s+=String(r.sent);s+=",\"hops\":";s+=String(r.hops);s+=",\"hash_bytes\":";s+=String(r.width);s+=",\"path\":";quote(s,r.path);s+=",\"snr_q4\":";s+=String(r.snrQ4);s+=",\"rssi_dbm\":";s+=String(r.rssi);s+=",\"text\":";quote(s,r.text);s+='}';return s;}
  static void snapshot(Result& r){r.wifi=(int)WiFi.status();r.ntp=time(nullptr)>=1577836800;if(r.wifi==WL_CONNECTED){r.rssi=WiFi.RSSI();String ip=WiFi.localIP().toString();strlcpy(r.ip,ip.c_str(),sizeof(r.ip));String ssid=WiFi.SSID();strlcpy(r.ssid,ssid.c_str(),sizeof(r.ssid));}}
  bool ensureWifiMode(){
    if(wifiDriverInitFailed)return false;
    if(wifiDriverReady)return true;
    WiFi.persistent(false);
    Serial.printf("NET: WiFi init CPU=%u internal=%u largest=%u\n",(unsigned)getCpuFrequencyMhz(),(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    if(!WiFi.mode(WIFI_STA)){
      wifiDriverInitFailed=true;
      Serial.println("NET: WiFi.mode failed; no retry until maintenance reboot");
      return false;
    }
    // The main loop owns the reconnect schedule.
    WiFi.setAutoReconnect(false);
    wifiDriverReady=true;
    Serial.println("NET: WiFi.mode OK; driver initialized once");
    return true;
  }
  bool join(const NetSettings& c,bool force){
    if(!c.ssid[0]||!ensureWifiMode())return false;
    bool change=force||(WiFi.status()==WL_CONNECTED&&WiFi.SSID()!=String(c.ssid));
    if(change){WiFi.disconnect(false,false);for(int i=0;i<10&&WiFi.status()==WL_CONNECTED;i++)vTaskDelay(pdMS_TO_TICKS(100));}
    if(change||WiFi.status()!=WL_CONNECTED){WiFi.begin(c.ssid,c.password);for(int i=0;i<30&&(WiFi.status()!=WL_CONNECTED||WiFi.SSID()!=String(c.ssid));i++)vTaskDelay(pdMS_TO_TICKS(500));}
    return WiFi.status()==WL_CONNECTED&&WiFi.SSID()==String(c.ssid);
  }
  static bool clockReady(){if(time(nullptr)<1577836800){configTime(0,0,"pool.ntp.org","time.google.com");for(int i=0;i<20&&time(nullptr)<1577836800;i++)vTaskDelay(pdMS_TO_TICKS(500));}return time(nullptr)>=1577836800;}
  static void worker(void* ptr){auto& g=*(NetGateway*)ptr;Work w{};for(;;){if(xQueueReceive(g.work,&w,portMAX_DELAY)!=pdTRUE)continue;Result r{};r.slot=w.slot;r.op=w.op;r.code=-1;strcpy(r.event,w.rec.event);
    if(w.op==NG_DISCONNECT){if(g.wifiDriverReady)WiFi.disconnect(false,false);r.phase=NG_OFFLINE;}
    else if(w.op==NG_SCAN){int n=g.ensureWifiMode()?WiFi.scanNetworks(false,false,false,120):-1;r.scanCount=n<0?n:(n>8?8:n);for(int i=0;i<r.scanCount;i++){String name=WiFi.SSID(i);strlcpy(r.aps[i].name,name.c_str(),sizeof(r.aps[i].name));for(char* q=r.aps[i].name;*q;q++)if((unsigned char)*q<32||(unsigned char)*q==127)*q='?';r.aps[i].rssi=WiFi.RSSI(i);}WiFi.scanDelete();r.phase=n<0?NG_WIFI_FAIL:NG_SCANNED;}
    else if(w.op==NG_PROBE){r.phase=WiFi.status()==WL_CONNECTED?NG_OK:NG_OFFLINE;}
    else if(!g.join(w.cfg,w.op==NG_CONNECT)){r.phase=NG_WIFI_FAIL;}
    else if(!clockReady()){r.phase=NG_CLOCK_FAIL;}
    else if(w.op==NG_CONNECT){r.phase=NG_OK;}
    else {r.phase=NG_HTTPS_FAIL;WiFiClientSecure tls;tls.setCACert(NET_CA_PEM);tls.setHandshakeTimeout(8);HTTPClient http;http.setConnectTimeout(5000);http.setTimeout(8000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      if(http.begin(tls,w.cfg.url)){http.addHeader("Content-Type","application/json");http.addHeader("Authorization",String("Bearer ")+w.cfg.token);r.code=http.POST(json(w.rec,w.cfg));r.phase=r.code>0?NG_HTTP_FAIL:NG_HTTPS_FAIL;
        if(r.code==200){int len=http.getSize();if(len<=0||len>256){r.code=-2;r.phase=NG_ACK_FAIL;}else {String reply=http.getString();String accepted=String("{\"status\":\"accepted\",\"event_id\":\"")+w.rec.event+"\"}";String duplicate=String("{\"status\":\"duplicate\",\"event_id\":\"")+w.rec.event+"\"}";if(reply!=accepted&&reply!=duplicate){r.code=-2;r.phase=NG_ACK_FAIL;}else r.phase=NG_OK;}}
        http.end();}}
    r.driverFailed=g.wifiDriverInitFailed;
    snapshot(r);Serial.printf("NET: op=%d phase=%s WiFi=%d HTTP=%d driver=%s internal=%u largest=%u\n",(int)w.op,phaseName(r.phase),r.wifi,r.code,r.driverFailed?"FAILED":g.wifiDriverReady?"READY":"OFF",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));xQueueSend(g.results,&r,portMAX_DELAY);memset(&w,0,sizeof(w));
  }}
  bool start(){if(work&&results)return true;work=xQueueCreate(1,sizeof(Work));results=xQueueCreate(1,sizeof(Result));if(!work||!results){if(work)vQueueDelete(work);if(results)vQueueDelete(results);work=results=nullptr;return false;}if(xTaskCreatePinnedToCore(worker,"mbnet",12288,this,1,nullptr,1)!=pdPASS){vQueueDelete(work);vQueueDelete(results);work=results=nullptr;return false;}return true;}
public:
  // The only data source is the decoded channel callback. No DM or archive scanning.
  void receive(MyMesh& m,int slot,const mesh::Packet& pkt,uint32_t sent,uint32_t received,const char* text,int16_t rssi){
    if(!init()||!configOK||paused||slot<0||slot>=40)return;ChannelDetails d{};if(!m.getChannel(slot,d)||strcmp(d.name,NET_CHANNEL)||NET_CHANNEL[0]!='#')return;
    uint8_t key[32]{};mesh::Utils::sha256(key,16,(const uint8_t*)NET_CHANNEL,strlen(NET_CHANNEL));if(memcmp(key,d.channel.secret,32))return; // reject private or re-keyed channel
    if(pkt.getPathHashSize()<1||pkt.getPathHashSize()>3||pkt.getPathByteLen()>MAX_PATH_SIZE||pkt.payload_len>MAX_PACKET_PAYLOAD||strlen(text)>=sizeof(((Record*)nullptr)->text)){dropped++;return;}
    if(pending>=CAP||SPIFFS.totalBytes()-SPIFFS.usedBytes()<RESERVE+sizeof(Record)){dropped++;return;}
    int i=0;while(i<CAP&&present[i])i++;if(i==CAP){dropped++;return;}
    Record r{};r.magic=0x4d4e3031;strcpy(r.scope,scope);r.received=received;r.sent=sent;r.hops=pkt.getPathHashCount();r.width=pkt.getPathHashSize();r.rssi=rssi;r.snrQ4=(int16_t)(pkt.getSNR()*4);hex(pkt.path,pkt.getPathByteLen(),r.path);strcpy(r.text,text);
    uint8_t b[MAX_PACKET_PAYLOAD+2];b[0]=pkt.getPayloadType();b[1]=pkt.getPayloadVer();memcpy(b+2,pkt.payload,pkt.payload_len);hash(b,pkt.payload_len+2,r.packet);
    uint8_t nonce[16];m.meshbotRandom(nonce,sizeof(nonce));hash(nonce,sizeof(nonce),r.event);r.crc=crc(r);
    char p[24];filename(i,p);File f=SPIFFS.open(p,"w");if(!f){errors++;dropped++;return;}bool ok=f.write((const uint8_t*)&r,sizeof(r))==sizeof(r);f.flush();f.close();if(!ok){errors++;dropped++;SPIFFS.remove(p);return;}present[i]=true;pending++;accepted++;
  }
  bool schedule(Op op){if(!meshbotGatewayMode()||meshbotModeChanging()||inflight||driverFailed)return false;if((op==NG_CONNECT||op==NG_SCAN)&&!meshbotBeginWifiTrial())return false;if(!start())return false;Work w{};w.op=op;w.cfg=active;if(xQueueSend(work,&w,0)!=pdTRUE)return false;markWork();if(op==NG_CONNECT||op==NG_SCAN){healthy=false;}if(op==NG_CONNECT){diag=Result{};diag.phase=NG_ASSOCIATING;diagAt=millis();}return true;}
  void tick(){
    if(!init())return;
    const uint32_t now=millis();
    if(!bootEvaluated){
      bootEvaluated=true;
      if(meshbotGatewayMode()&&autostart&&configured()){
        networkArmed=true;holdWifi=false;nextConnect=now+5000UL;
        Serial.println("NET: automatic WiFi start scheduled after 5s");
      }
    }
    Result r{};
    if(results&&xQueueReceive(results,&r,0)==pdTRUE){
      inflight=false;diag=r;diagAt=now;driverFailed=r.driverFailed;
      // Work in flight is not evidence of a broken link. Only fresh results
      // change the healthy timer; successful probes and uploads count.
      bool linkOK=r.wifi==WL_CONNECTED&&r.ntp&&r.op!=NG_DISCONNECT&&!driverFailed;
      if(linkOK){
        if(!healthy){healthy=true;healthySince=now;}
        if((uint32_t)(now-healthySince)>=60000UL)meshbotFinishWifiTrial();
      }else healthy=false;
      if(r.op==NG_SCAN){scanCount=r.scanCount;memcpy(scanList,r.aps,sizeof(scanList));}
      if(r.op==NG_UPLOAD){
        lastHTTP=r.code;Record saved{};
        if(r.code==200&&read(r.slot,saved)&&!strcmp(saved.event,r.event)){
          char p[24];filename(r.slot,p);
          if(SPIFFS.remove(p)){present[r.slot]=false;pending--;uploaded++;haveSuccess=true;lastSuccess=now;}else errors++;
        }else errors++;
        nextTry=now+(r.code==200?2000UL:30000UL);
        if(!linkOK)backoff();
      }else if(r.op==NG_CONNECT){
        if(r.phase==NG_OK){connectFailures=0;nextConnect=now;nextTry=now;}
        else{backoff();errors++;Serial.println("NET: connection failed; bounded retry scheduled");}
      }else if(r.op==NG_PROBE&&!linkOK){backoff();}
      if(driverFailed){networkArmed=false;holdWifi=true;Serial.println("NET: driver init failed; retries stopped until reboot through maintenance");}
    }
    // Worker does no flash writes. Main loop can recover a stalled network task.
    if(inflight&&(uint32_t)(now-workSince)>=90000UL&&!meshbotModeChanging()){
      char reply[150]{};meshbotRequestMode(false,reply);Serial.printf("NET: stalled worker; %s\n",reply);return;
    }
    if(!meshbotGatewayMode()||meshbotModeChanging()||!networkArmed||holdWifi||inflight||driverFailed||!configured())return;
    if(diag.wifi!=WL_CONNECTED||!diag.ntp){
      if((int32_t)(now-nextConnect)>=0){
        if(schedule(NG_CONNECT)){probed=true;nextProbe=now+30000UL;}
        else{errors++;backoff();}
      }
      return;
    }
    // Probe even when uploads are pending, so outages are detected independently.
    if(!probed||(int32_t)(now-nextProbe)>=0){
      probed=true;nextProbe=now+30000UL;if(schedule(NG_PROBE))return;
    }
    if(paused||!pending||(int32_t)(now-nextTry)<0)return;
    if(!start()){errors++;nextTry=now+30000UL;return;}
    for(int j=0;j<CAP;j++){
      int i=(cursor+j)%CAP;if(!present[i])continue;
      Work w{};w.slot=i;w.op=NG_UPLOAD;w.cfg=active;
      if(!read(i,w.rec)||strcmp(w.rec.scope,scope))continue;
      cursor=(i+1)%CAP;if(xQueueSend(work,&w,0)==pdTRUE)markWork();break;
    }
    if(!inflight)nextTry=now+30000UL;
  }
  bool command(const char* cmd,char* reply){
    if(!strcmp(cmd,"bot mode")){meshbotModeReport(reply);return true;}
    if(!strcmp(cmd,"bot net mem")){meshbotModeMemory(reply);return true;}
    if(!strcmp(cmd,"bot mode maintenance"))return meshbotRequestMode(false,reply);
    if(!strcmp(cmd,"bot mode gateway")){
      if(!init()||!configured()){strcpy(reply,"Save WiFi, URL, listener, token and CA first");return true;}
      if(dirty){strcpy(reply,"Save or cancel staged settings first");return true;}
      return meshbotRequestMode(true,reply);
    }
    if(strncmp(cmd,"bot net",7)||(cmd[7]&&cmd[7]!=' '))return false;if(meshbotModeChanging()&&strcmp(cmd,"bot net status")&&strcmp(cmd,"bot net diag")&&strcmp(cmd,"bot net")){strcpy(reply,"Mode change pending; reboot soon");return true;}if(!init()){strcpy(reply,"Net storage unavailable");return true;}
    if(!strcmp(cmd,"bot net")||!strcmp(cmd,"bot net status")){snprintf(reply,150,"Net %s %.31s; spool %d/%d block %d; saved %lu sent %lu drop %lu err %lu HTTP %d",paused?"OFF":"ON",NET_CHANNEL,pending,CAP,blocked,(unsigned long)accepted,(unsigned long)uploaded,(unsigned long)dropped,(unsigned long)errors,lastHTTP);return true;}
    if(!strcmp(cmd,"bot net autostart")){snprintf(reply,150,"Autostart %s; next gateway boot; current WiFi %s",autostart?"ON":"OFF",networkArmed&&!holdWifi?"armed":"held");return true;}
    if(!strcmp(cmd,"bot net autostart on")||!strcmp(cmd,"bot net autostart off")){
      uint8_t n=!strcmp(cmd,"bot net autostart on");if(n&&(!configured()||dirty)){strcpy(reply,"Save valid WiFi, URL, token and CA first");return true;}
      if(prefs.putBytes("auto54",&n,1)!=1){strcpy(reply,"Autostart save failed; unchanged");return true;}
      autostart=n;strcpy(reply,n?"Autostart ON; applies at next gateway boot":"Autostart OFF; applies at next gateway boot");return true;
    }
    if(!strcmp(cmd,"bot net health")){snprintf(reply,150,"Up %lus; auto %s; WiFi %d; retry %u; spool %d; upload %s; %s",(unsigned long)(millis()/1000),autostart?"ON":"OFF",diag.wifi,(unsigned)connectFailures,pending,haveSuccess?"ACKed":"none",meshbotModeState().trial?"trial":"saved");return true;}
    if(!strcmp(cmd,"bot net start")||!strcmp(cmd,"bot net restart")){if(!meshbotGatewayMode()){strcpy(reply,"Use gateway mode first");return true;}if(!configured()){strcpy(reply,"Save WiFi, HTTPS token and CA first");return true;}if(driverFailed){strcpy(reply,"WiFi driver init failed; reboot through maintenance before retry");return true;}if(schedule(NG_CONNECT)){arm();probed=true;nextProbe=millis()+30000;strcpy(reply,"WiFi start scheduled; use bot net diag");}else strcpy(reply,"WiFi start unavailable/busy; check CPU/NVS/memory");return true;}
    if(!strcmp(cmd,"bot net wifi")||!strcmp(cmd,"bot net wifi status")){if(!meshbotGatewayMode()){snprintf(reply,150,"WiFi OFF in maintenance; SSID %.32s; %s",active.ssid,dirty?"unsaved settings":"saved settings");return true;}if(driverFailed)snprintf(reply,150,"WiFi driver FAILED; reboot through maintenance; SSID %.32s",active.ssid);else if(diag.phase==NG_NEVER)snprintf(reply,150,"WiFi not tested; SSID %.32s; token %s; %s",active.ssid,active.token[0]?"set":"unset",dirty?"unsaved settings":"use bot net start");else snprintf(reply,150,"WiFi %s %.32s IP %s RSSI %d clock %s; %s %lus ago%s",diag.wifi==WL_CONNECTED?"UP":"DOWN",diag.wifi==WL_CONNECTED?diag.ssid:active.ssid,diag.ip[0]?diag.ip:"-",diag.rssi,diag.ntp?"clock-ok":"no",phaseName(diag.phase),(unsigned long)((millis()-diagAt)/1000),inflight?" busy":"");return true;}
    if(!strcmp(cmd,"bot net diag")){if(!meshbotGatewayMode()){strcpy(reply,"Maintenance: WiFi OFF; uploads held; use bot mode gateway");return true;}if(haveSuccess)snprintf(reply,150,"%s; WiFi code %d; HTTP %d; driver %s; last upload %lus ago; %s",phaseName(diag.phase),diag.wifi,lastHTTP,driverFailed?"FAILED":"ok",(unsigned long)((millis()-lastSuccess)/1000),dirty?"unsaved config":"saved config");else snprintf(reply,150,"%s; WiFi code %d; HTTP %d; driver %s; no successful upload; %s",phaseName(diag.phase),diag.wifi,lastHTTP,driverFailed?"FAILED":"not failed",dirty?"unsaved config":"saved config");return true;}
    if(!strcmp(cmd,"bot net wifi scan")){if(!meshbotGatewayMode()){strcpy(reply,"Scan unavailable in maintenance; provision known SSID");return true;}if(driverFailed){strcpy(reply,"WiFi driver init failed; reboot through maintenance before retry");return true;}if(schedule(NG_SCAN)){scanCount=-2;strcpy(reply,"Scan scheduled; use bot net wifi list");}else strcpy(reply,"Net busy; retry");return true;}
    if(!strcmp(cmd,"bot net wifi list")||!strncmp(cmd,"bot net wifi list ",18)){int i=0;char extra;if(cmd[17]&&sscanf(cmd+18,"%d %c",&i,&extra)!=1){strcpy(reply,"Use bot net wifi list [0-7]");return true;}if(scanCount==-2)strcpy(reply,"No scan results yet");else if(scanCount<0)strcpy(reply,"Scan failed; retry");else if(i<0||i>=scanCount)snprintf(reply,150,"No entry; %d results (max 8)",scanCount);else snprintf(reply,150,"%d/%d: %.32s RSSI %d; use list %d",i,scanCount,scanList[i].name,scanList[i].rssi,i+1);return true;}
    if(!strcmp(cmd,"bot net wifi refresh")){if(!meshbotGatewayMode()){strcpy(reply,"WiFi OFF in maintenance");return true;}if(driverFailed){strcpy(reply,"WiFi driver init failed; reboot through maintenance before retry");return true;}strcpy(reply,schedule(NG_PROBE)?"WiFi refresh scheduled":"Net busy; retry");return true;}
    if(!strcmp(cmd,"bot net url")){snprintf(reply,150,"URL %.120s%s",staged.url,dirty?" (staged)":"");return true;}
    if(!strcmp(cmd,"bot net listener")){snprintf(reply,150,"Listener %.48s%s",staged.listener,dirty?" (staged)":"");return true;}
    if(!strcmp(cmd,"bot net token")){strcpy(reply,staged.token[0]?"Token set (hidden)":"Token unset");return true;}
    if(!strcmp(cmd,"bot net cancel")){staged=active;dirty=false;strcpy(reply,"Unsaved settings discarded");return true;}
    const char* val=nullptr;bool valid=false;bool edit=true;NetSettings candidate=staged;
    if(!strncmp(cmd,"bot net wifi ssid ",18)){val=cmd+18;valid=*val&&NetSettings::set(candidate.ssid,sizeof(candidate.ssid),val);}
    else if(!strncmp(cmd,"bot net wifi pass ",18)){val=cmd+18;valid=NetSettings::set(candidate.password,sizeof(candidate.password),val);}
    else if(!strcmp(cmd,"bot net wifi open")){valid=NetSettings::set(candidate.password,sizeof(candidate.password),"");}
    else if(!strncmp(cmd,"bot net token ",14)){val=cmd+14;valid=NetSettings::validToken(val)&&NetSettings::set(candidate.token,sizeof(candidate.token),val);}
    else if(!strncmp(cmd,"bot net url ",12)){val=cmd+12;valid=NetSettings::validURL(val)&&NetSettings::set(candidate.url,sizeof(candidate.url),val);}
    else if(!strncmp(cmd,"bot net listener ",17)){val=cmd+17;valid=NetSettings::name(val)&&NetSettings::set(candidate.listener,sizeof(candidate.listener),val);}
    else edit=false;
    if(edit){if(!valid){strcpy(reply,"Invalid setting; unchanged");return true;}if(!active.sameScope(candidate)&&(pending||!paused)){strcpy(reply,"Pause and drain spool before changing destination/listener");return true;}staged=candidate;dirty=true;strcpy(reply,"Setting staged; use bot net wifi connect to save");return true;}
    if(!strcmp(cmd,"bot net wifi connect")||!strcmp(cmd,"bot net save")){bool connect=!strcmp(cmd,"bot net wifi connect");if(inflight){strcpy(reply,"Net busy; retry");return true;}if(connect&&!staged.ssid[0]){strcpy(reply,"Set WiFi SSID first");return true;}if(!saveSettings()){strcpy(reply,"Settings not saved; check scope and storage");return true;}if(connect){holdWifi=false;if(!meshbotGatewayMode()){strcpy(reply,"Settings saved; WiFi OFF in maintenance; use bot mode gateway");return true;}if(driverFailed){holdWifi=true;strcpy(reply,"Settings saved; WiFi driver failed; reboot through maintenance");}else if(schedule(NG_CONNECT)){arm();probed=true;nextProbe=millis()+30000;strcpy(reply,"Settings saved; WiFi connecting");}else{holdWifi=true;strcpy(reply,"Settings saved; task unavailable; retry");}}else {holdWifi=true;networkArmed=false;bootEvaluated=true;strcpy(reply,"Settings saved; uploads held until bot net start");}return true;}
    if(!strcmp(cmd,"bot net wifi disconnect")||!strcmp(cmd,"bot net wifi clear")){if(inflight){strcpy(reply,"Net busy; retry");return true;}if(!strcmp(cmd,"bot net wifi clear")){staged=active;memset(staged.ssid,0,sizeof(staged.ssid));memset(staged.password,0,sizeof(staged.password));if(!saveSettings()){strcpy(reply,"Could not save cleared WiFi settings");return true;}}holdWifi=true;networkArmed=false;bootEvaluated=true;if(!meshbotGatewayMode()){strcpy(reply,"WiFi OFF; uploads held; settings retained or cleared");return true;}strcpy(reply,schedule(NG_DISCONNECT)?"WiFi disconnect scheduled; uploads held":"Uploads held; disconnect task unavailable");return true;}
    if(!strcmp(cmd,"bot net on")||!strcmp(cmd,"bot net off")){uint8_t n=!strcmp(cmd,"bot net on");if(n&&!configured()){strcpy(reply,"Configure WiFi, HTTPS token and CA locally first");return true;}if(prefs.putBytes("enabled",&n,1)!=1){paused=true;strcpy(reply,"Net setting failed; paused");return true;}paused=!n;if(n){nextTry=millis();}strcpy(reply,paused?"Net paused; in-flight upload may finish":"Net enabled; public channel logging");return true;}
    if(!strcmp(cmd,"bot net sync")){nextTry=millis();strcpy(reply,paused?"Net paused":!meshbotGatewayMode()?"Maintenance: queue retained; uploads held":driverFailed?"WiFi driver failed; reboot through maintenance":(!networkArmed||holdWifi)?"WiFi held; use bot net start":"Sync scheduled");return true;}
    strcpy(reply,"Use bot net status/diag/health/autostart/start/on/off/sync/wifi");return true;
  }
};
