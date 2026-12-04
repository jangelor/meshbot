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
#include <esp_sntp.h>
#include "NetGatewayConfig.local.h"
#include "NetSettings.h"
#include "GatewayMode.h"
#include "RegionalJob.h"
#include "RegionalStartup.h"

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
  enum Op { NG_UPLOAD, NG_MONITOR, NG_BRIDGE_POLL, NG_CONNECT, NG_DISCONNECT, NG_SCAN, NG_PROBE, NG_HEARTBEAT, NG_REGIONAL };
  enum Phase { NG_NEVER, NG_ASSOCIATING, NG_WIFI_FAIL, NG_CLOCK_FAIL, NG_HTTPS_FAIL, NG_ACK_FAIL, NG_HTTP_FAIL, NG_OK, NG_OFFLINE, NG_SCANNED };
  struct AP { char name[33]; int rssi; };
  struct Work { int slot; Record rec; NetSettings cfg; Op op; char raw[2*(MAX_PACKET_PAYLOAD+2)+1]; char receipt[33]; int outcome; };
  struct Result { int slot, code; char event[65]; Op op; Phase phase; int wifi,rssi,scanCount; bool ntp,driverFailed; char ip[16],ssid[33]; AP aps[8]; char job[33], message[81]; uint32_t expires; RegionalJob regional; };
  NetSettings active{}, staged{};
  uint32_t observed=0, heartbeatNext=0;
  bool netReport=false; int netHTTP=0;
  bool sntpVerified=false,sntpAttempted=false; uint32_t sntpLastSync=0,sntpLastAttempt=0;
  bool regionalOn=false; uint32_t regionalNext=0, regionalAt=0, regionalRxAt=0, regionalOK=0, regionalFail=0, regionalLastTx=0; bool regionalDidTx=false;
  RegionalJob regionalJob{};char regionalRaw[373]{},regionalReceipt[33]{};int regionalOutcome=0;
  // Automatic only for a fully provisioned community profile. Server still authorizes each RF job.
  bool regionalLocalStopped(){
    if(!prefs.isKey("regstop"))return false;
    uint8_t value=1;
    return prefs.getBytesLength("regstop")!=1||prefs.getBytes("regstop",&value,1)!=1||value!=0;
  }
  bool regionalProfileReady(){MBGatewayProfile p{};return mbLoadProfile(p)&&!strcmp(p.setup.gateway,active.listener)&&!strcmp(p.setup.key,active.token);}
  bool regionalCanStart(){return RegionalStartup::allowed(configured(),regionalProfileReady(),meshbotGatewayMode(),meshbotModeChanging(),regionalLocalStopped());}
  bool regionalSaveStop(bool stop){uint8_t value=stop?1:0;return prefs.putBytes("regstop",&value,1)==1;}
  // Local emergency stop survives normal reboot. No legacy pilot TX.

  // Separate volatile queue, single owner (radio loop). No additional TLS task.
  enum { MON_CAP=8 };
  Record monitor[MON_CAP]{}; char monRaw[MON_CAP][2*(MAX_PACKET_PAYLOAD+2)+1]{};
  // Test authorization is volatile, local USB only. No raw packet replay in this pilot.
  bool testEnabled=false, testFlood=false; uint32_t testNext=0, lastTest=0; bool didTest=false;
  char testJob[33]{}, testText[81]{}, receipt[33]{}; int outcome=0; uint32_t testExpiry=0;
  bool bridgeScope()const{return !strcmp(active.url,"https://aprsph.net/api/meshcore/ingest");}
  void cancelTest(){testEnabled=false;testFlood=false;testJob[0]=0;testText[0]=0;testExpiry=0;}
  static int digitHex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
  // Bounded decoded HTTP body; also accepts chunked/close-delimited framing.
  class PollBody : public Stream {
  public:
    char bytes[205]{}; size_t used=0; bool invalid=false;
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    size_t write(uint8_t c) override { return write(&c,1); }
    size_t write(const uint8_t* p,size_t n) override {
      if(invalid||n>204-used||memchr(p,0,n)){invalid=true;return 0;}
      memcpy(bytes+used,p,n);used+=n;bytes[used]=0;return n;
    }
  };
  class RegionalBody : public Stream {
  public:
    char bytes[430]{};size_t used=0;bool invalid=false;
    int available() override{return 0;} int read() override{return -1;} int peek() override{return -1;} void flush() override{}
    size_t write(uint8_t c) override{return write(&c,1);}
    size_t write(const uint8_t* p,size_t n) override{if(invalid||n>429-used||memchr(p,0,n)){invalid=true;return 0;}memcpy(bytes+used,p,n);used+=n;return n;}
  };
  static bool readRegional(HTTPClient& http,Result& r){int n=http.getSize();if(n==0||n>429||n< -1)return false;RegionalBody b;int got=http.writeToStream(&b);return got>0&&!b.invalid&&got==(int)b.used&&(n<0||got==n)&&RegionalJob::parse(b.bytes,b.used,r.regional);}
  static bool readPoll(HTTPClient& http,Result& r){
    int len=http.getSize();if(len==0||len>204||len< -1){Serial.printf("BRIDGE: invalid advertised length=%d\n",len);return false;}
    PollBody body;int got=http.writeToStream(&body);
    if(got<=0||body.invalid||got!=(int)body.used||(len>=0&&got!=len)){
      Serial.printf("BRIDGE: body read fail advertised=%d read=%d buffered=%u invalid=%d\n",len,got,(unsigned)body.used,(int)body.invalid);return false;
    }
    if(!parseTest(String((const char*)body.bytes),r)){Serial.printf("BRIDGE: body format fail advertised=%d read=%d\n",len,got);return false;}
    if(r.job[0])Serial.printf("BRIDGE: job %.8s received; expiry=%lu; UTC=%lu; advertised=%d read=%d\n",r.job,(unsigned long)r.expires,(unsigned long)time(nullptr),len,got);
    return true;
  }
  static bool parseTest(const String& reply,Result& r){
    const char* q=reply.c_str(); if(reply.length()==1&&q[0]=='-')return true;
    size_t n=reply.length(); if(n<46||n>204||q[32]!='|'||q[43]!='|'||(n-44)%2)return false;
    for(int i=0;i<32;i++)if(digitHex(q[i])<0)return false;
    uint64_t ex=0;for(int i=33;i<43;i++){if(q[i]<'0'||q[i]>'9')return false;ex=ex*10+q[i]-'0';}if(ex>0xffffffffULL)return false;
    for(size_t i=44;i<n;i+=2){int a=digitHex(q[i]),b=digitHex(q[i+1]);if(a<0||b<0||a*16+b<32||a*16+b>126)return false;r.message[(i-44)/2]=a*16+b;}
    memcpy(r.job,q,32);r.expires=(uint32_t)ex;return true;
  } int monHead=0,monCount=0;
  bool monEnabled=false; uint32_t monSaved=0,monSent=0,monDrop=0,monErr=0,monNext=0;
  static constexpr const char* monChannel(){return "#philippines";}
  void clearMonitor(){memset(monitor,0,sizeof(monitor));memset(monRaw,0,sizeof(monRaw));monHead=monCount=0;cancelTest();}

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
  bool loadSettings(){
    MBSetupRecord x{};Preferences p;bool ok=false;
    MBGatewayProfile profile{};
    if(mbLoadProfile(profile)){x=profile.setup;ok=true;}
    else if(!mbProfileExists()&&p.begin("mbsetup64",true)){ok=p.getBytesLength("record")==sizeof(x)&&p.getBytes("record",&x,sizeof(x))==sizeof(x)&&x.valid();p.end();}
    if(!ok)return false;
    active.magic=0x4d4e3531u;
    ok=NetSettings::set(active.ssid,sizeof(active.ssid),x.ssid)&&NetSettings::set(active.password,sizeof(active.password),x.password)&&NetSettings::set(active.url,sizeof(active.url),"https://aprsph.net/meshbridge/api/community/heartbeat")&&NetSettings::set(active.token,sizeof(active.token),x.key)&&NetSettings::set(active.listener,sizeof(active.listener),x.gateway)&&active.provisioned();
    staged=active;return ok;
  }
  bool saveSettings(){if(!staged.valid()||(!active.sameScope(staged)&&(pending||!paused)))return false;if(prefs.putBytes("config51",&staged,sizeof(staged))!=sizeof(staged))return false;if(!active.sameScope(staged)||strcmp(active.token,staged.token)){clearMonitor();monEnabled=false;receipt[0]=0;outcome=0;}active=staged;dirty=false;configOK=true;makeScope();blocked=0;for(int i=0;i<CAP;i++)if(present[i]){Record r{};if(!read(i,r)||strcmp(r.scope,scope))blocked++;}return true;}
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
    uint8_t autoFlag=0;if(prefs.getBytesLength("auto54")==1)prefs.getBytes("auto54",&autoFlag,1);autostart=configured();paused=!configured();
    for(int i=0;i<CAP;i++){char p[24];filename(i,p);if(SPIFFS.exists(p)){present[i]=true;pending++;Record r{};if(!read(i,r)||strcmp(r.scope,scope))blocked++;}}
    uint8_t report=0; if(prefs.getBytesLength("netreport") == 1) prefs.getBytes("netreport",&report,1); netReport=report==1;
    ready=true;return true;
  }
  // ASCII JSON escaping; valid UTF-8 from normal channel messages passes through.
  static void quote(String& s,const char* p){s+='"';for(;*p;p++){unsigned char c=*p;if(c=='"'||c=='\\'){s+='\\';s+=(char)c;}else if(c<32){char b[7];snprintf(b,sizeof(b),"\\u%04x",c);s+=b;}else s+=(char)c;}s+='"';}
  static String json(const Record& r,const NetSettings& c,const char* channel=NET_CHANNEL){String s; s.reserve(MAX_JSON);s="{\"version\":1,\"net\":";quote(s,NET_NAME);s+=",\"channel\":";quote(s,channel);s+=",\"listener\":";quote(s,c.listener);s+=",\"packet_id\":";quote(s,r.packet);s+=",\"event_id\":";quote(s,r.event);s+=",\"received_utc\":";s+=String(r.received);s+=",\"sent_utc\":";s+=String(r.sent);s+=",\"hops\":";s+=String(r.hops);s+=",\"hash_bytes\":";s+=String(r.width);s+=",\"path\":";quote(s,r.path);s+=",\"snr_q4\":";s+=String(r.snrQ4);s+=",\"rssi_dbm\":";s+=String(r.rssi);s+=",\"text\":";quote(s,r.text);s+='}';return s;}
  void snapshot(Result& r){r.wifi=(int)WiFi.status();r.ntp=clockVerified();if(r.wifi==WL_CONNECTED){r.rssi=WiFi.RSSI();String ip=WiFi.localIP().toString();strlcpy(r.ip,ip.c_str(),sizeof(r.ip));String ssid=WiFi.SSID();strlcpy(r.ssid,ssid.c_str(),sizeof(r.ssid));}}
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
  // TLS worker owns SNTP state. A plausible wall clock alone is not proof of synchronization.
  bool clockVerified()const{return sntpVerified && time(nullptr)>=1577836800 && (uint32_t)(millis()-sntpLastSync)<1800000UL;}
  void checkSNTP(){if(sntpAttempted&&sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED){sntpVerified=true;sntpLastSync=millis();}}
  bool clockReady(){
    checkSNTP();uint32_t now=millis();
    if(!sntpAttempted||((!clockVerified()||(uint32_t)(now-sntpLastSync)>=900000UL)&&(uint32_t)(now-sntpLastAttempt)>=30000UL)){
      sntpAttempted=true;sntpLastAttempt=now;configTime(0,0,"pool.ntp.org","time.google.com");
      for(int i=0;i<16;i++){checkSNTP();if((uint32_t)(sntpLastSync-now)<8000UL&&sntpVerified)break;vTaskDelay(pdMS_TO_TICKS(500));}
      checkSNTP();
    }
    return clockVerified();
  }
  // Collector sends a compact fixed-format acknowledgement; never delete on HTTP status alone.
  static bool netAck(HTTPClient& http,const char* event){
    PollBody body;int n=http.getSize();if(n==0||n>204||n< -1)return false;
    int got=http.writeToStream(&body);if(got<=0||body.invalid||got!=(int)body.used||(n>=0&&got!=n))return false;
    String tail=String(",\"event_id\":\"")+event+"\"}";
    String a=String("{\"status\":\"accepted\"")+tail, d=String("{\"status\":\"duplicate\"")+tail;
    return a==body.bytes||d==body.bytes;
  }
  static void worker(void* ptr){auto& g=*(NetGateway*)ptr;Work w{};for(;;){if(xQueueReceive(g.work,&w,portMAX_DELAY)!=pdTRUE)continue;Result r{};r.slot=w.slot;r.op=w.op;r.code=-1;strcpy(r.event,w.rec.event);
    if(w.op==NG_DISCONNECT){if(g.wifiDriverReady)WiFi.disconnect(false,false);r.phase=NG_OFFLINE;}
    else if(w.op==NG_SCAN){int n=g.ensureWifiMode()?WiFi.scanNetworks(false,false,false,120):-1;r.scanCount=n<0?n:(n>8?8:n);for(int i=0;i<r.scanCount;i++){String name=WiFi.SSID(i);strlcpy(r.aps[i].name,name.c_str(),sizeof(r.aps[i].name));for(char* q=r.aps[i].name;*q;q++)if((unsigned char)*q<32||(unsigned char)*q==127)*q='?';r.aps[i].rssi=WiFi.RSSI(i);}WiFi.scanDelete();r.phase=n<0?NG_WIFI_FAIL:NG_SCANNED;}
    else if(w.op==NG_PROBE){r.phase=WiFi.status()==WL_CONNECTED?(g.clockReady()?NG_OK:NG_CLOCK_FAIL):NG_OFFLINE;}
    else if(!g.join(w.cfg,w.op==NG_CONNECT)){r.phase=NG_WIFI_FAIL;}
    else if(!g.clockReady()){r.phase=NG_CLOCK_FAIL;}
    else if(w.op==NG_CONNECT){r.phase=NG_OK;}
    else if(w.op==NG_REGIONAL){r.phase=NG_HTTPS_FAIL;WiFiClientSecure tls;tls.setCACert(NET_CA_PEM);tls.setHandshakeTimeout(8);HTTPClient http;http.setConnectTimeout(5000);http.setTimeout(8000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      if(http.begin(tls,"https://aprsph.net/meshbridge/api/community/regional")){http.addHeader("Content-Type","application/json");http.addHeader("Authorization",String("Bearer ")+w.cfg.token);String body="{\"v\":2,\"gateway_id\":";quote(body,w.cfg.listener);body+=",\"raw\":";quote(body,w.raw);body+=",\"receipt\":";quote(body,w.receipt);body+=",\"outcome\":";quote(body,w.outcome==1?"queued":w.outcome?"rejected":"");body+=",\"reason\":";quote(body,w.outcome?RegionalJob::reason(w.outcome):"");body+='}';uint32_t requested=millis();r.code=http.POST(body);r.phase=r.code==200?(readRegional(http,r)?NG_OK:NG_ACK_FAIL):r.code>0?NG_HTTP_FAIL:NG_HTTPS_FAIL;r.regional.requestAt=requested;http.end();}}
    else if(w.op==NG_HEARTBEAT){r.phase=NG_HTTPS_FAIL;WiFiClientSecure tls;tls.setCACert(NET_CA_PEM);tls.setHandshakeTimeout(8);HTTPClient http;http.setConnectTimeout(5000);http.setTimeout(8000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      if(http.begin(tls,"https://aprsph.net/meshbridge/api/community/heartbeat")){http.addHeader("Content-Type","application/json");http.addHeader("Authorization",String("Bearer ")+w.cfg.token);String body="{\"gateway_id\":";quote(body,w.cfg.listener);body+=",\"observations\":";body+=String(w.rec.received);body+='}';r.code=http.POST(body);r.phase=r.code==200?NG_OK:r.code>0?NG_HTTP_FAIL:NG_HTTPS_FAIL;http.end();}}
    else if(w.op==NG_UPLOAD){r.phase=NG_HTTPS_FAIL;WiFiClientSecure tls;tls.setCACert(NET_CA_PEM);tls.setHandshakeTimeout(8);HTTPClient http;http.setConnectTimeout(5000);http.setTimeout(8000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      if(http.begin(tls,"https://aprsph.net/api/meshcore/ingest")){http.addHeader("Content-Type","application/json");http.addHeader("Authorization",String("Bearer ")+w.cfg.token);String body=json(w.rec,w.cfg);if(body.length()<=4096){r.code=http.POST(body);r.phase=r.code==200?(netAck(http,w.rec.event)?NG_OK:NG_ACK_FAIL):r.code>0?NG_HTTP_FAIL:NG_HTTPS_FAIL;}http.end();}}
    else {r.phase=NG_OFFLINE;}
    r.driverFailed=g.wifiDriverInitFailed;
    g.snapshot(r);Serial.printf("NET: op=%d phase=%s WiFi=%d HTTP=%d driver=%s internal=%u largest=%u\n",(int)w.op,phaseName(r.phase),r.wifi,r.code,r.driverFailed?"FAILED":g.wifiDriverReady?"READY":"OFF",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));xQueueSend(g.results,&r,portMAX_DELAY);memset(&w,0,sizeof(w));
  }}
  bool start(){if(work&&results)return true;work=xQueueCreate(1,sizeof(Work));results=xQueueCreate(1,sizeof(Result));if(!work||!results){if(work)vQueueDelete(work);if(results)vQueueDelete(results);work=results=nullptr;return false;}if(xTaskCreatePinnedToCore(worker,"mbnet",12288,this,1,nullptr,1)!=pdPASS){vQueueDelete(work);vQueueDelete(results);work=results=nullptr;return false;}return true;}
  // Radio-loop ownership. Fixed-size records and flash reserve; never evict pending observations.
  void saveNet(const mesh::Packet& pkt,uint32_t sent,const char* text,int16_t rssi){
    if(!netReport)return;
    if(!text||pkt.getPayloadType()!=5||pkt.getPayloadVer()!=0||pkt.payload_len<19||pkt.payload_len>MAX_PACKET_PAYLOAD){dropped++;return;}
    size_t len=strnlen(text,256);unsigned width=pkt.getPathHashSize(),hops=pkt.getPathHashCount(),pathBytes=width*hops;
    if(!len||len>=256||width<1||width>3||pathBytes>MAX_PATH_SIZE||rssi< -200||rssi>0){dropped++;return;}
    if(pending>=CAP||SPIFFS.totalBytes()<SPIFFS.usedBytes()+RESERVE+sizeof(Record)){dropped++;return;}
    Record rec{};rec.magic=0x4d4e3031;rec.sent=sent;
    time_t t=time(nullptr);rec.received=diag.ntp&&(uint32_t)(millis()-diagAt)<=60000UL&&t>=1577836800&&(uint64_t)t<=0xffffffffULL?(uint32_t)t:0;
    strcpy(rec.scope,scope);rec.hops=hops;rec.width=width;rec.rssi=rssi;rec.snrQ4=pkt._snr;hex(pkt.path,pathBytes,rec.path);memcpy(rec.text,text,len);
    uint8_t raw[MAX_PACKET_PAYLOAD+2];raw[0]=5;raw[1]=0;memcpy(raw+2,pkt.payload,pkt.payload_len);hash(raw,pkt.payload_len+2,rec.packet);
    hash((const uint8_t*)&rec,offsetof(Record,crc),rec.event);rec.crc=crc(rec);
    int slot=-1;for(int i=0;i<CAP;i++)if(!present[i]){slot=i;break;}if(slot<0){dropped++;return;}
    const char* temp="/mbnet.tmp";char name[24];filename(slot,name);if(SPIFFS.exists(temp)&&!SPIFFS.remove(temp)){errors++;return;}
    File f=SPIFFS.open(temp,"w");if(!f){errors++;return;}bool ok=f.write((const uint8_t*)&rec,sizeof(rec))==sizeof(rec);f.close();
    if(!ok||SPIFFS.exists(name)||!SPIFFS.rename(temp,name)){SPIFFS.remove(temp);errors++;return;}
    present[slot]=true;pending++;accepted++;
  }
  bool scheduleNet(){
    if(!netReport||!pending||!start())return false;
    for(int i=0;i<CAP;i++){int slot=(cursor+i)%CAP;if(!present[slot])continue;Record r{};if(!read(slot,r)||strcmp(r.scope,scope))continue;
      Work w{};w.op=NG_UPLOAD;w.slot=slot;w.cfg=active;w.rec=r;
      if(xQueueSend(work,&w,0)!=pdTRUE)return false;cursor=(slot+1)%CAP;markWork();return true;
    }return false;
  }
public:
  // The only data source is the decoded channel callback. No DM or archive scanning.
  void receive(MyMesh& m,int slot,const mesh::Packet& pkt,uint32_t sent,uint32_t received,const char* text,int16_t rssi){
    if(!init()||!configured()||paused||!meshbotGatewayMode()||slot<0||slot>=40)return;
    ChannelDetails d{};if(!m.getChannel(slot,d))return;
    if(!strcmp(d.name,NET_CHANNEL)){
      uint8_t netKey[32]{};mesh::Utils::sha256(netKey,16,(const uint8_t*)NET_CHANNEL,strlen(NET_CHANNEL));
      if(!memcmp(netKey,d.channel.secret,32))saveNet(pkt,sent,text,rssi);
      return; // NET is strictly upload-only; never reaches the regional branch.
    }
    if(strcmp(d.name,"#philippines"))return;
    uint8_t key[32]{};mesh::Utils::sha256(key,16,(const uint8_t*)"#philippines",12);if(memcmp(key,d.channel.secret,32))return;
    if(observed<0xffffffffUL)observed++;
    if(!regionalOn||regionalRaw[0]||pkt.getPayloadType()!=5||pkt.getPayloadVer()!=0||pkt.payload_len<19||pkt.payload_len>184)return;
    uint8_t b[186];b[0]=5;b[1]=0;memcpy(b+2,pkt.payload,pkt.payload_len);hex(b,pkt.payload_len+2,regionalRaw);regionalRxAt=millis();
  }
  bool schedule(Op op){if(!meshbotGatewayMode()||meshbotModeChanging()||inflight||driverFailed)return false;if((op==NG_CONNECT||op==NG_SCAN)&&!meshbotBeginWifiTrial())return false;if(!start())return false;Work w{};w.op=op;w.cfg=active;w.rec.received=observed;if(xQueueSend(work,&w,0)!=pdTRUE)return false;markWork();if(op==NG_CONNECT||op==NG_SCAN){healthy=false;}if(op==NG_CONNECT){diag=Result{};diag.phase=NG_ASSOCIATING;diagAt=millis();}return true;}
  void tick(){
    if(!init())return;
    const uint32_t now=millis();
    if(!bootEvaluated){
      bootEvaluated=true;
      if(meshbotGatewayMode()&&autostart&&configured()){
        networkArmed=true;holdWifi=false;nextConnect=now+5000UL;
        regionalOn=regionalCanStart();regionalNext=now;
        Serial.println(regionalOn?"NET: regional exchange automatic; server authorization required":"NET: regional exchange held (profile or local stop)");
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
      if(r.op==NG_REGIONAL){
        regionalNext=now+(r.phase==NG_OK?5000UL:30000UL);regionalJob=RegionalJob{};
        if(r.phase==NG_OK){regionalOK++;regionalReceipt[0]=0;regionalOutcome=0;if(regionalOn&&linkOK){regionalJob=r.regional;regionalAt=now;}}else{regionalFail++;if(!linkOK)backoff();}
      }else if(r.op==NG_HEARTBEAT){lastHTTP=r.code;haveSuccess=r.code==200;if(haveSuccess)lastSuccess=now;heartbeatNext=now+30000UL;if(!linkOK)backoff();}
      else if(r.op==NG_UPLOAD){
        netHTTP=r.code;Record saved{};
        if(r.phase==NG_OK&&read(r.slot,saved)&&!strcmp(saved.event,r.event)){
          char p[24];filename(r.slot,p);
          if(SPIFFS.remove(p)){present[r.slot]=false;pending--;uploaded++;haveSuccess=true;lastSuccess=now;}else errors++;
        }else errors++;
        nextTry=now+(r.phase==NG_OK?2000UL:30000UL);
        if(!linkOK)backoff();
      }else if(r.op==NG_MONITOR){
        if(monCount&&!strcmp(monitor[monHead].event,r.event)){
          if(r.code==200){monSent++;}else{monErr++;monDrop++;}
          memset(&monitor[monHead],0,sizeof(Record));monHead=(monHead+1)%MON_CAP;monCount--;
        }
        monNext=now+(r.code==200?5000UL:30000UL);
        if(!linkOK)backoff();
      }else if(r.op==NG_BRIDGE_POLL){
        if(r.code==200){receipt[0]=0;outcome=0;if(testEnabled&&monEnabled&&!paused&&r.job[0]&&!testJob[0]){strcpy(testJob,r.job);strcpy(testText,r.message);testExpiry=r.expires;}}
        testNext=now+(r.code==200?5000UL:30000UL);if(!linkOK)backoff();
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
    if(!paused&&(int32_t)(now-heartbeatNext)>=0){if(!schedule(NG_HEARTBEAT))heartbeatNext=now+30000UL;return;}
    if(regionalRaw[0]&&(uint32_t)(now-regionalRxAt)>45000UL)regionalRaw[0]=0;
    if(!paused&&regionalOn&&!regionalJob.claim[0]&&(int32_t)(now-regionalNext)>=0&&start()){
      Work w{};w.op=NG_REGIONAL;w.cfg=active;strcpy(w.raw,regionalRaw);strcpy(w.receipt,regionalReceipt);w.outcome=regionalOutcome;
      if(xQueueSend(work,&w,0)==pdTRUE){markWork();regionalRaw[0]=0;regionalNext=now+5000UL;return;}
    }
    // Regional claims and receipts take priority. NET has its own bounded queue.
    if(!paused&&netReport&&!regionalJob.claim[0]&&(int32_t)(now-nextTry)>=0){
      if(!scheduleNet())nextTry=now+2000UL;
    }
  }
  // Main radio loop only. Callback queues a normal group packet; never called from TLS worker.
  template<class Send> void bridgeRadioTick(bool busy,Send send){
    if(!regionalJob.claim[0])return;
    uint32_t now=millis();bool cooling=regionalDidTx&&(uint32_t)(now-regionalLastTx)<30000UL;
    if(!regionalOn||paused||holdWifi||!configured()||!meshbotGatewayMode()||meshbotModeChanging()||diag.wifi!=WL_CONNECTED)regionalOutcome=RegionalJob::STATE;
    else if(!regionalJob.fresh(now))regionalOutcome=busy?RegionalJob::BUSY:cooling?RegionalJob::COOLDOWN:RegionalJob::LEASE;
    else if(busy||cooling)return;
    else{regionalDidTx=true;regionalLastTx=now;regionalOutcome=send(regionalJob);}
    strcpy(regionalReceipt,regionalJob.claim);regionalJob=RegionalJob{};regionalNext=now;
  }
  bool bridgeUSB(const char* cmd,char* reply){
    if(!strcmp(cmd,"meshbot net report status")){
      if(!init()){strcpy(reply,"NET storage unavailable");return true;}
      snprintf(reply,150,"NET report %s; spool %d/%d blocked %d; saved %lu sent %lu drop %lu err %lu HTTP %d",netReport?"ON":"OFF",pending,CAP,blocked,(unsigned long)accepted,(unsigned long)uploaded,(unsigned long)dropped,(unsigned long)errors,netHTTP);return true;
    }
    if(!strcmp(cmd,"meshbot net report on")||!strcmp(cmd,"meshbot net report off")){
      if(!init()||!configured()){strcpy(reply,"Provision gateway first");return true;}
      uint8_t v=!strcmp(cmd,"meshbot net report on");if(prefs.putBytes("netreport",&v,1)!=1){strcpy(reply,"NET preference save failed");return true;}
      netReport=v;nextTry=millis();strcpy(reply,v?"NET upload enabled; server approval required":"NET upload held; queued records retained; in-flight upload may finish");return true;
    }
    if(!strcmp(cmd,"meshbot clock status")){snprintf(reply,150,"NTP verified %s; last worker report %lus ago; UTC %lu",diag.ntp?"YES":"NO",(unsigned long)((millis()-diagAt)/1000),(unsigned long)time(nullptr));return true;}
    if(!strcmp(cmd,"meshbot bridge regional on")){
      if(!init()||!configured()||!meshbotGatewayMode()||meshbotModeChanging()||!regionalProfileReady()){strcpy(reply,"Provision gateway first");return true;}
      if(!regionalSaveStop(false)){strcpy(reply,"Regional start not saved; remains held");return true;}
      regionalOn=true;regionalNext=millis();strcpy(reply,"Regional exchange enabled; server authorization required");return true;
    }
    if(!strcmp(cmd,"meshbot bridge regional off")){
      regionalOn=false;regionalJob=RegionalJob{};regionalRaw[0]=0;regionalReceipt[0]=0;regionalOutcome=0;
      bool saved=init()&&regionalSaveStop(true);
      strcpy(reply,saved?"Regional stopped; saved across reboot":"Regional stopped now; save failed, reboot may resume");return true;
    }
    if(!strcmp(cmd,"meshbot bridge regional status")){snprintf(reply,150,"Regional %s; exchanges OK %lu failed %lu",regionalOn?"ON":"OFF",(unsigned long)regionalOK,(unsigned long)regionalFail);return true;}
    if(!strcmp(cmd,"meshbot bridge status")){snprintf(reply,150,"Regional automatic; use regional status; observations %lu; HTTP %d",(unsigned long)observed,lastHTTP);return true;}
    if(!strncmp(cmd,"meshbot bridge",14)){strcpy(reply,"Bridge RF TX disabled in community preview");return true;}
    if(!strcmp(cmd,"meshbot bridge test")||!strcmp(cmd,"meshbot bridge flood")){strcpy(reply,"Bridge TX disabled in provisioning-only build");return true;}
    if(!strcmp(cmd,"meshbot bridge status")){snprintf(reply,150,"Bridge RX %s; test %s; route %s; queued %d; uploaded %lu drop %lu",monEnabled?"ON":"OFF",testEnabled?"ON":"OFF",testFlood?"FLOOD":"ZERO",testJob[0]?1:0,(unsigned long)monSent,(unsigned long)monDrop);return true;}
    if(!strcmp(cmd,"meshbot bridge off")){monEnabled=false;monDrop+=monCount;clearMonitor();strcpy(reply,"Bridge OFF; in-flight HTTPS may finish");return true;}
    if(!strcmp(cmd,"meshbot bridge rx")||!strcmp(cmd,"meshbot bridge test")||!strcmp(cmd,"meshbot bridge flood")){
      if(!init()||!configured()||!bridgeScope()||!meshbotGatewayMode()||meshbotModeChanging()||paused){strcpy(reply,"Require APRSPH NET configured and ON in gateway mode");return true;}
      if(strcmp(cmd,"meshbot bridge rx")&&(inflight||testJob[0])){strcpy(reply,"Bridge busy; retry after current work");return true;}
      monEnabled=true;monNext=millis();if(!strcmp(cmd,"meshbot bridge rx")){cancelTest();strcpy(reply,"Bridge RX only until reboot");return true;}
      testEnabled=true;testFlood=!strcmp(cmd,"meshbot bridge flood");testNext=millis();strcpy(reply,testFlood?"Admin test FLOOD enabled until reboot":"Admin test ZERO-HOP enabled until reboot");return true;
    }return false;
  }
  bool command(const char* cmd,char* reply){
    if(!strncmp(cmd,"bot net",7)&&strcmp(cmd,"bot net")&&strcmp(cmd,"bot net status")&&strcmp(cmd,"bot net diag")&&strcmp(cmd,"bot net health")&&strcmp(cmd,"bot net wifi")&&strcmp(cmd,"bot net wifi status")&&strcmp(cmd,"bot net mem")){strcpy(reply,"Community preview: use USB provisioning; legacy network controls disabled");return true;}
    if(!strcmp(cmd,"bot mode")){meshbotModeReport(reply);return true;}
    if(!strcmp(cmd,"bot net mem")){meshbotModeMemory(reply);return true;}
    if(!strcmp(cmd,"bot mode maintenance"))return meshbotRequestMode(false,reply);
    if(!strcmp(cmd,"bot mode gateway")){
      if(!init()||!configured()){strcpy(reply,"Save WiFi, URL, listener, token and CA first");return true;}
      if(dirty){strcpy(reply,"Save or cancel staged settings first");return true;}
      return meshbotRequestMode(true,reply);
    }
    if(strncmp(cmd,"bot net",7)||(cmd[7]&&cmd[7]!=' '))return false;if(meshbotModeChanging()&&strcmp(cmd,"bot net status")&&strcmp(cmd,"bot net diag")&&strcmp(cmd,"bot net")){strcpy(reply,"Mode change pending; reboot soon");return true;}if(!init()){strcpy(reply,"Net storage unavailable");return true;}
    if(!strcmp(cmd,"bot net monitor status")){snprintf(reply,150,"#philippines %s monitor; queue %d/%d saved %lu sent %lu drop %lu err %lu",monEnabled?"ON":"OFF",monCount,MON_CAP,(unsigned long)monSaved,(unsigned long)monSent,(unsigned long)monDrop,(unsigned long)monErr);return true;}
    if(!strcmp(cmd,"bot net monitor on")){if(!configured()||!bridgeScope()||!meshbotGatewayMode()||paused){strcpy(reply,"Require configured gateway and NET ON");return true;}monEnabled=true;monNext=millis();strcpy(reply,testEnabled?"Monitor ON; existing local TX arm remains":"#philippines RX monitor ON until reboot; no RF TX");return true;}
    if(!strcmp(cmd,"bot net monitor off")){monEnabled=false;monDrop+=monCount;clearMonitor();strcpy(reply,"Monitor OFF; in-flight HTTPS may finish");return true;}
    if(!strcmp(cmd,"bot net")||!strcmp(cmd,"bot net status")){snprintf(reply,150,"Net %s %.31s; spool %d/%d block %d; saved %lu sent %lu drop %lu err %lu HTTP %d",netReport&&!paused?"ON":"OFF",NET_CHANNEL,pending,CAP,blocked,(unsigned long)accepted,(unsigned long)uploaded,(unsigned long)dropped,(unsigned long)errors,netHTTP);return true;}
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
    if(!strcmp(cmd,"bot net on")||!strcmp(cmd,"bot net off")){uint8_t n=!strcmp(cmd,"bot net on");if(n&&!configured()){strcpy(reply,"Configure WiFi, HTTPS token and CA locally first");return true;}if(prefs.putBytes("enabled",&n,1)!=1){paused=true;strcpy(reply,"Net setting failed; paused");return true;}paused=!n;if(!n){monEnabled=false;monDrop+=monCount;clearMonitor();}if(n){nextTry=millis();}strcpy(reply,paused?"Net paused; in-flight upload may finish":"Net enabled; public channel logging");return true;}
    if(!strcmp(cmd,"bot net sync")){nextTry=millis();strcpy(reply,paused?"Net paused":!meshbotGatewayMode()?"Maintenance: queue retained; uploads held":driverFailed?"WiFi driver failed; reboot through maintenance":(!networkArmed||holdWifi)?"WiFi held; use bot net start":"Sync scheduled");return true;}
    strcpy(reply,"Use bot net status/diag/health/autostart/start/on/off/sync/wifi");return true;
  }
};
